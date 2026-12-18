"""Small offline example client. Only the JSON returned by the seat is used."""
import argparse
import json
from pathlib import Path
import subprocess
import sys


class Seat:
    def __init__(self, executable, *arguments, cwd=None):
        self.process = subprocess.Popen(
            [executable, *arguments], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            encoding="utf-8", cwd=cwd, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))

    def line(self, line):
        try:
            self.process.stdin.write(line + "\n")
            self.process.stdin.flush()
        except BrokenPipeError:
            # A rejected configuration can close the pipe before the first
            # request. The host still returns a structured startup error.
            pass
        reply = self.process.stdout.readline()
        if not reply:
            raise RuntimeError(f"Seat stopped with exit code {self.process.wait(timeout=10)}")
        return json.loads(reply)

    def request(self, op, **fields):
        return self.line(json.dumps(dict(op=op, **fields), ensure_ascii=False))

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, trace):
        try:
            try:
                self.process.stdin.close()
            except BrokenPipeError:
                pass
            code = self.process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
            raise
        finally:
            self.process.stdout.close()
        if code and not exc_type:
            raise RuntimeError(f"Seat exited with code {code}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, default=Path("build/RiskConsole-1.6-rc1.exe"))
    parser.add_argument("--config", type=Path)
    parser.add_argument("--journal", type=Path, help="New file for the private replay. Requires --config.")
    args = parser.parse_args()
    if args.journal and not args.config:
        parser.error("Use --config with --journal")
    arguments = [p for p in (args.config, args.journal) if p]
    with Seat(args.game.resolve(), "--seat", *arguments) as game:
        while True:
            state = game.request("observe")
            if state["status"] != "ok":
                raise RuntimeError(state)
            if state["truncated"]:
                raise RuntimeError(f"The match reached its {state['order_limit']} order limit.")
            if state["finished"]:
                view = game.request("query", topic="view")["result"]
                print(f"Round {view['round']}, winners {view['winners']}, {state['tick']} total orders.")
                return
            move = state["result"]["advice"]
            request = dict(order=move, tick=state["tick"], view_hash=state["view_hash"])
            forecast = game.request("preview", **request)
            if forecast["status"] != "preview":
                raise RuntimeError(forecast)
            reply = game.request("submit", reason="Follow the tactical advisor", **request)
            if reply["status"] != "accepted":
                raise RuntimeError(reply)
            print(reply["result"]["event"]["summary"])


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")
    main()
