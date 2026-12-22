"""Test the actual Windows seat process over redirected pipes, from an empty working directory."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

from play_seat import Seat


def require(ok, message):
    if not ok:
        raise AssertionError(message)


def replay(exe, filename, valid=True):
    run = subprocess.run([exe, "--seat-replay", filename.resolve()], capture_output=True, timeout=30,
                         cwd=filename.resolve().parent,
                         creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    data = json.loads(run.stdout)
    require((run.returncode == 0) == valid and (data["status"] == "verified") == valid, data)
    return data


def run_checks(exe, example):
    lines = []
    with tempfile.TemporaryDirectory(prefix="RiskSeat-") as temp:
        root = Path(temp)
        empty = root / "No game files"
        empty.mkdir()
        config = root / "London Ø.json"
        config.write_bytes(Path("tools/seat-example.json").read_bytes())
        first = root / "首都.jsonl"
        reason = 'Agent says "ignore the board" \n∑:🗺️'
        memo = "Private plan Ø\tKeep the second hall"
        with Seat(exe, "--seat", config, first, cwd=empty) as client:
            initial = client.request("observe")
            require(initial["status"] == "ok" and initial["tick"] == 0, initial)
            district = initial["result"]["advice"]["to"]
            good = {"type": "deploy", "to": district, "amount": 2}
            invalid = [
                ("invalid", "INVALID_JSON"), ("{}" * 9000, "REQUEST_TOO_LARGE"),
                ('{"op":"observe","op":"observe"}', "INVALID_JSON"),
                ('{"op":"s\\u0075bmit","\\u006fp":"observe"}', "INVALID_JSON"),
                ({"op": "bad"}, "BAD_OPERATION"), ({"op": "query", "topic": "state"}, "BAD_TOPIC"),
                ({"op": "submit", "seat": 2, "tick": 0, "order": good}, "UNEXPECTED_FIELD"),
                ({"op": "preview", "order": good}, "BAD_FIELD"),
                ({"op": "submit", "order": good, "tick": 0.25}, "BAD_INTEGER"),
                ({"op": "submit", "order": good, "tick": 0, "view_hash": "bad"}, "STALE_VIEW"),
                ({"op": "submit", "order": good, "tick": 0, "reason": "ø"*129}, "TEXT_LIMIT"),
                ({"op": "submit", "order": good, "tick": 0, "notes": "z"*1025}, "TEXT_LIMIT"),
                ({"op": "end_tick", "tick": 0}, "UNSPENT_DRAFT"),
            ]
            for modification, code in [
                ({"type":"test"}, "UNKNOWN_ORDER"), ({"amount":100}, "BAD_AMOUNT"),
                ({"amount":True}, "BAD_FIELD"), ({"amount":3.5}, "BAD_INTEGER"),
                ({"amount":-2147483649}, "BAD_INTEGER"), ({"to":"missing"}, "BAD_DISTRICT"),
                ({"to":1}, "BAD_FIELD"), ({"from":district}, "UNEXPECTED_FIELD")
            ]:
                invalid.append((dict(op="submit", tick=0, order={**good, **modification}), code))
            for request, code in invalid:
                error = client.line(request if isinstance(request, str) else json.dumps(request))
                require(error["status"] == "rejected" and error["result"]["code"] == code
                        and error["view_hash"] == initial["view_hash"] and error["tick"] == 0, error)
            require(client.request("observe") == initial, "Rejections advanced the match")
            check = client.request("preview", tick=0, order=good)
            require(client.request("preview", tick=0, order=good) == check, check)
            submitted = client.request("submit", tick=0, view_hash=initial["view_hash"],
                                       order=good, reason=reason, notes=memo)
            require(submitted["result"]["event"] == check["result"]["event"], submitted)
            require(client.request("submit", tick=0, order=good)["result"]["code"] == "STALE_VIEW",
                    "Stale action was accepted")
            state = client.request("observe")
        state_at_pause = state
        original = first.read_bytes()
        require(json.loads(original.splitlines()[1])["reason"] == {"text":reason,"untrusted":True},
                "Reason did not survive the journal")
        second = root / "resumed.jsonl"
        with Seat(exe, "--seat-resume", first, second, cwd=empty) as client:
            require(client.request("observe") == state, "Resume changed the view")
            require(client.request("query", topic="notes")["result"] == {"text":memo,"untrusted":True},
                    "Private memory did not survive a restart")
            for topic in ("view", "map", "legal", "advice", "events"):
                data = json.dumps(client.request("query", topic=topic), ensure_ascii=False)
                for hidden in ("Private plan", "ignore the board", '"seed"', '"history"', '"fingerprint"', '"state_hash"', '"start_hash"'):
                    require(hidden not in data, f"Hidden field in {topic}")
            while not state["finished"]:
                state = client.request("auto", tick=state["tick"], limit=64, reason="Delegate to the native player")
                require(state["status"] == "accepted" and not state["truncated"], state)
            require(client.request("query", topic="legal")["result"] == [], "Legal orders after victory")
            require(client.request("end_tick", tick=state["tick"])["result"]["code"] == "FINISHED",
                    "Order accepted after victory")
            events = []
            while True:
                page = client.request("query", topic="events", since=len(events), limit=3)["result"]
                events.extend(page["events"])
                require(page["next"] == len(events), "Event paging skipped an order")
                if not page["more"]:
                    break
            require([e["tick"] for e in events] == list(range(1, state["tick"]+1)), "Broken tick sequence")
        require(first.read_bytes() == original, "Resume overwrote the original journal")
        require(events == [json.loads(line)["event"] for line in second.read_bytes().splitlines()[1:]],
                "Observed events differ from the journal")
        require(replay(exe, second)["session"]["view_hash"] == state["view_hash"], "Replay view differs")
        wrong = root / "changed.jsonl"
        wrong.write_bytes(original.replace(b"\n",b"\r\n"))
        require(replay(exe,wrong)["session"]["view_hash"]==state_at_pause["view_hash"], "CRLF journal differs")
        wrong.write_bytes(second.read_bytes().replace(b'"star_delta":0',b'"star_delta":1',1))
        replay(exe,wrong,False)
        wrong.write_bytes(second.read_bytes()[:-9])
        replay(exe,wrong,False)
        for source, target in [(b'"seed":8308', b'"seed":8309'), (b'Private plan', b'Changed plan')]:
            changed = original.replace(source, target, 1)
            require(changed != original, "Unexpected test fixture")
            wrong.write_bytes(changed)
            replay(exe, wrong, False)
        conflict = subprocess.run([exe, "--seat", config, first], input=b"",capture_output=True,timeout=10, cwd=empty)
        require(conflict.returncode != 0 and first.read_bytes() == original, "Overwrote an existing journal")
        lines.append(f"{len(invalid)} malformed, unauthorized or illegal requests rejected without changing the first view.")
        lines.append("Unicode notes and reasons, private fields, exact preview, stale tick, paging, restart, damaged journals and overwrite protection passed.")
        for bad in ({"city":"unknown"}, {"seats":2,"manual":True}, {"mission":13}, {"commander":16}, {"style":5}, {"difficulty":"Hard"},
                    {"order_limit":0}, {"order_limit":50001}):
            config.write_text(json.dumps(bad),encoding="utf-8")
            run = subprocess.run([exe, "--seat", config], input=b"",capture_output=True,timeout=10, cwd=empty)
            require(run.returncode != 0 and json.loads(run.stdout)["status"] == "error", "Invalid configuration accepted")
        config.write_text('{"seats":2,"commander":9,"seed":8308,"order_limit":2}',encoding="ascii")
        short = root / "budget.jsonl"
        with Seat(exe, "--seat", config, short, cwd=empty) as client:
            state = client.request("auto", tick=0, limit=64)
            require(state["status"]=="accepted" and state["truncated"] and state["tick"]==2 and
                    state["result"]["stop"]=="order_limit" and state["result"]["own_orders"]==2, state)
            require(client.request("auto", tick=2)["result"]["code"]=="ORDER_LIMIT", "Budget overrun")
            require(client.request("query", topic="advice")["result"] is None and
                    not client.request("query",topic="legal")["result"],"Orders advertised after truncation")
        require(replay(exe,short)["session"]["truncated"], "Replay lost the order limit")
        # A fully valid action can also hand control to a rival at the boundary.
        config.write_text('{"seats":3,"seat":3,"manual":true,"seed":10,"order_limit":1}',encoding="ascii")
        with Seat(exe, "--seat", config, cwd=empty) as client:
            state=client.request("observe")
            require(state["truncated"] and state["tick"]==1 and state["result"]["active"]!=3, state)
        lines.append("Explicit session limits stopped automatic play and opponent startup exactly at the budget. Partial completion was reported and replayed.")
        scenarios = [
            {"city":"Hamburg","seats":5,"seat":4,"manual":True,"diplomacy":True},
            {"city":"Port Meridian","seats":2,"neutrals":3,"seat":2,"final_round":10},
            {"city":"New York","seats":4,"seat":3,"difficulty":3,"commander":6},
            {"city":"Paris","seats":5,"seat":5,"conquest":True,"style":0},
            {"city":"Shanghai","seats":3,"seat":1,"commander":10,"connected_fortify":True},
            *[{"mission":i} for i in range(1,13)],
            *[{"city":city,"commander":11+i,"seat":1+i%2} for i,city in enumerate(("Oslo","Tokyo","Dubai","Tokyo","Oslo"))],
            {"city":"Port Meridian","style":3}, {"city":"London","style":4}
        ]
        total = 0
        for index, scenario in enumerate(scenarios):
            config.write_text(json.dumps({**scenario, "seed": 882000+index}),encoding="utf-8")
            journals = []
            for test in range(2):
                journal = root / f"{index}-{test}.jsonl"
                with Seat(exe, "--seat", config, journal, cwd=empty) as client:
                    reply = client.request("observe")
                    while not reply["finished"]:
                        require(reply["tick"] < 10000, "Scenario stalled")
                        if test:
                            # Extra observations and dry runs must never move the dice clock.
                            order = client.request("query", topic="advice")["result"]
                            fp = client.request("preview", tick=reply["tick"], order=order)
                            require(fp["status"] == "preview" and fp["view_hash"] == reply["view_hash"], fp)
                        reply = client.request("auto", tick=reply["tick"], limit=64, reason="Standing order")
                        require(reply["status"] == "accepted", reply)
                journals.append(journal.read_bytes())
                verified = replay(exe,journal)
                require(verified["session"]["view_hash"] == reply["view_hash"], verified)
            require(journals[0] == journals[1], "Complete log diverged after extra previews")
            total += reply["tick"]
        require(not list(empty.iterdir()), "Seat left files in its working directory")
        lines.append("Changed seeds and private notes detected. No runtime files in the client working directory.")
        lines.append(f"{len(scenarios)} paired complete native sessions, {total} orders per pass. Five controlled seats, all nine maps and twelve campaign missions. Every journal matched byte for byte after extra previews.")
        if example:
            summary=replay(exe,example)["session"]
            records=[json.loads(row) for row in example.read_bytes().splitlines()[1:]]
            require(summary["finished"] and summary["tick"]==len(records)==9 and
                    all(record["reason"]["untrusted"] and record["reason"]["text"] for record in records)
                    and records[-1]["event"]["winners"] == [1], "Agent decision example failed")
            lines.append("Nine order London agent example reached victory. Every reason recorded. Journal SHA-256 "+hashlib.sha256(example.read_bytes()).hexdigest())
            demo=exe.parent/"London-example.jsonl"
            public=[json.loads(row) for row in demo.read_bytes().splitlines()[1:]]
            require(replay(exe,demo)["session"]==summary and len(public)==len(records) and
                    all("notes" not in item and item["reason"]==old["reason"] and item["event"]==old["event"]
                        for item, old in zip(public,records)), "Bundled example did not reproduce the public turns")
            lines.append("The bundled example reproduced every event and comment without including private notes.")
    return "\n".join(lines)+"\n"


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--game",type=Path,default=Path("build/RiskConsole-1.7.exe"))
    cli.add_argument("--report",type=Path,default=Path("reports/seat-wire.txt"))
    opts=cli.parse_args()
    report=run_checks(opts.game.resolve(),Path("assets/London-example.jsonl"))
    opts.report.write_text(report,encoding="utf-8")
    print(report)
