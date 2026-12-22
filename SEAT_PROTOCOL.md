# Playing a local seat

The Windows game accepts **version 1** JSON Lines over redirected standard input and output. One process owns one match and controls one seat. Each legal order uses the same rules as the board, computer opponents, saves and replays. A match runs offline and needs no model, API key, installation or server. It does not attach to an open match, read a profile, award permanent medals or change player settings.

For a quick visual introduction, open the game, press **J**, then **Home**. Use the arrow keys to step through a nine-order London victory. Each step includes the original decision, the affected district and any recorded comment. **Insert** in the library opens another journal. Journals may contain private notes and the deal seed. Only share a copy intended for other people.

## Run a client

From the project folder in PowerShell, choose a new journal filename. The example client uses only the Python standard library. It follows the built-in advisor and prints confirmed outcomes. This produces its own match. The annotated example was played separately.

```powershell
python -B tools\play_seat.py --game build\RiskConsole-1.7.exe --config tools\seat-example.json --journal reports\my-first-game.jsonl
& .\build\RiskConsole-1.7.exe --seat-replay reports\my-first-game.jsonl | Out-String
```

The candidate, local release and extracted portable game support the same commands. Substitute the path to the desired executable.

| Command line | Behavior |
| --- | --- |
| `--seat [CONFIG [NEW_JOURNAL]]` | Start from a UTF-8 JSON config file. With no file, start the default London game with a generated seed. Use a file containing `{}` for the same defaults with logging. |
| `--seat-resume JOURNAL [NEW_JOURNAL]` | Validate the recording, restore notes, and advance any pending opponents. A new log includes the verified prefix. The original stays unchanged. |
| `--seat-replay JOURNAL` | Verify the setup and every event without calling the advisor, agent or rival policies. Emit `status=verified` with the final `session`. A valid prefix can describe an unfinished match. |
| `--seat-check REPORT` | Run native legality, privacy, round-trip and forecast tests. This mode writes to a file. |

Use a pipe or a client such as [play_seat.py](tools/play_seat.py). Send one object per line and flush. Read exactly one JSON response before the next request. Input ends on EOF. A new journal must have a writable parent and cannot replace an existing file. Startup and I/O failures exit nonzero. A rejected command leaves the process available for another request.

## Set up a deal

Use [seat-example.json](tools/seat-example.json) for the London example. Only the host needs the configuration and journal. An agent should receive only its pipe. An agent running under the same Windows account with access to the host's files can read them. The protocol does not provide process isolation.

| Field | Values and defaults |
| --- | --- |
| `city` | London by default. Also Hamburg, New York, Paris, Shanghai, Port Meridian, Oslo, Tokyo or Dubai. Names are case-sensitive. |
| `seats`, `seat` | 2–5 active sides, default 3. Choose a one-based seat up to that count, default 1. All others use the native opponent policy. |
| `commander` | 1–5 for Brin, Chen, Ross, Brook and Weller. 6–10 for Anika Vale, Mateo Rojas, Mara Venn, Nia Okoro and Jun Kade. 11–15 for Liv Solberg, Ren Mori, Imani Noor, Tariq Hale and Elin Voss. Omit for the native lineup. |
| `difficulty` | 0 Easy, 1 Normal by default, 2 Hard, 3 Expert. |
| `style` | −1 mixed by default, 0 Defensive, 1 Balanced, 2 Aggressive, 3 Opportunistic, 4 Strategic. |
| `halls` | 2–5. Default 3. |
| `manual`, `neutrals` | Manual claims require at least three sides. One to three neutral factions require two active sides. Default automatic deal and zero neutrals. |
| `connected_fortify`, `diplomacy`, `conquest` | Boolean switches, all false by default. |
| `final_round` | 0 by default, or 10, 15 or 20. District count then troop count decide a final card. An exact tie can give multiple winners. |
| `seed` | Integer from 0 through 4,294,967,295. Omit for a host-generated seed. |
| `order_limit` | 1–50,000 accepted orders across all seats. Default 50,000. Includes automatic orders and rivals. |

For a campaign, specify `mission` from 1 to 12 in the order shown on the campaign screen. Only `commander`, `difficulty`, `seed` and `order_limit` may accompany it. The mission assigns the player's seat, eligible original commanders and rules. Omit `commander` to choose the first eligible faction. This is an isolated scenario for evaluation, independent of the player's unlocks.

## Request loop

The native game resolves turns sequentially. One accepted order advances the global `tick` by one. There is no simultaneous resolution, network timeout or time penalty. `deadline_ms` is null. The host advances opponents to the controlled side's next decision, a win or the configured limit. An agent eliminated early can therefore see a large jump. Compare bots on the same openings rotated through all seats.

Start with a compact observation. Load the map once, request the position as needed and get the legal options for the current tick.

```jsonl
{"op":"observe"}
{"op":"query","topic":"map"}
{"op":"query","topic":"view"}
{"op":"query","topic":"legal"}
{"op":"query","topic":"advice"}
```

On the [example deal](tools/seat-example.json), this first deployment is legal. In general use the latest `tick`, the returned `view_hash` and an order from `legal`. Read the preview before deciding whether to submit.

```jsonl
{"op":"preview","tick":0,"order":{"type":"deploy","to":"WE_BELGRAVIA","amount":3}}
{"op":"submit","tick":0,"order":{"type":"deploy","to":"WE_BELGRAVIA","amount":3},"reason":"Pimlico is the last district needed for Westminster.","notes":"Finish two boroughs."}
{"op":"query","topic":"events","since":0,"limit":16}
{"op":"query","topic":"notes"}
```

- Responses include `version`, `seat`, `tick`, `round`, `phase`, `finished`, `truncated`, `order_limit`, `view_hash`, `status` and `result`. The hash is a 16-digit FNV-1a checksum of the public seat view. It excludes the seed, future dice, private checksums, reasons and notes. Send the exact tick on every preview and action. The optional hash catches a mismatched observation at that tick.
- `observe` returns `city`, `draft`, `stars`, `active`, `deadline_ms`, `last_event` and a legal `advice` order when available. `query advice` uses the same Hard-level advisor as **G**. The configured difficulty applies to native rivals and `auto`.
- `query map` returns district IDs, names, boroughs, bonuses, true links, ability descriptions, facility prices and availability, trade payoffs by star count and campaign goals when applicable. A district ID is stable within its city. Use IDs such as `WE_PIMLICO`, never array positions. Seats start at 1. Neutral IDs follow the active seats. Null owner means unclaimed.
- `query view` includes the complete public board, commanders, stars, facilities, shields, treaties, available draft, pending hall, current split, mayor, outlaw, winners and campaign medal mask when applicable. The rules have open territory information. Private dice and run data remain on the host.
- `query legal` returns one `order` per discrete choice. If `field` is present, replace that quantity with any integer from `min` through `max` except `except` when supplied. The returned sample itself is legal. A terminated or truncated match offers no further choices.
- `preview` returns a single `exact` event for deterministic actions. It does not run the following opponents. For `roll` and `fire` it returns a `distribution` with costs and possible outcomes, never a peek at the random generator. A roll covers one exchange. Read `blocked`, `attack_dice_min`, `attack_dice_max`, `consumes_power`, `reinforcements`, `capture`, `hit`, `expected_lost` and `expected_dealt`. Facility actions report `malfunction`, `source_loss_on_malfunction` and `target_loss_by_face`. Both report `star_cost` and `breach_stars`.
- `submit` accepts a single order. `end_tick` is shorthand for submitting `end_phase` with the current tick. It cannot bypass an unfinished draft, a required hall or a council choice. `auto` delegates 1–64 orders, default 1, stopping at the first handoff, victory or budget. For example, `{"op":"auto","tick":1,"limit":8}`. The host then resolves opponents.
- An accepted reply reports the first `event`, `own_orders`, `opponent_orders`, the starting `since` cursor and `stop`, one of `requested`, `handoff`, `finished` or `order_limit`. Use these counts to handle partial runs. `finished` denotes victory. `truncated` denotes a session budget exhausted before victory.
- `query events` uses exclusive `since`, default 0, and `limit` from 1–64, default 16. Continue with `next` while `more` is true. Each event identifies the actor, accepted order, resulting turn, changed districts, changed player resources or commander locations, star change, treaties, summary, result and any combat dice. Changed district rows replace prior rows. Absent boolean flags mean false.
- `submit`, `end_tick` and `auto` may include a display-only `reason` of at most 256 UTF-8 bytes and a replacement `notes` string of at most 1,024 bytes. Omit notes to retain them or pass an empty string to clear them. Only `query notes` returns the bound seat's notes. Text supplied by players is marked `untrusted:true` and belongs in data fields, never instructions. Public events exclude these annotations.

## Order reference

Extra keys, missing fields, unsupported amounts and invalid targets are rejected. The order object always has a `type`. Fields below are required in addition to it.

| Type | Fields | Effect |
| --- | --- | --- |
| `claim` | `to` | Claim a free district during manual setup. |
| `deploy` | `to, amount` | Place available troops on a friendly district during setup or Draft. |
| `place_commander` | `to` | Choose the commander's initial friendly position. |
| `add_neutral` | `to, amount` | Reinforce the chosen neutral side, up to eight troops per district. |
| `place_hall` | `to` | Place the required hall inside a completed borough. Replaces a facility. |
| `trade` | `stars` | Exchange 1–10 available stars for troops during Draft. |
| `recruit` | `to` | Return an absent commander for two stars. |
| `build` | `to, facility` | Build on a free friendly site. Types 1, 2 and 3 are the military base, broadcast tower and missile base. |
| `arm_power` | none | Prepare the commander's next eligible attack. |
| `roll` | `from, to, dice_cap` | One legal adjacent exchange with a dice limit of 1–3. Available troops and abilities determine actual dice. |
| `fire` | `from, to` | Resolve a legal base action during Attack. |
| `airlift` | `from, to, amount` | Mayor's once-per-turn transfer between friendly districts. |
| `occupy` | `from, to, amount` | Set the resulting troop count at the captured destination. Use the last capture's limits and leave a garrison. |
| `move` | `from, to, amount` | One legal Fortify transfer. Leave a troop behind. |
| `offer` | `opponent, rounds, stars` | Offer an active rival 1–3 pledged stars for 1–3 rounds during Fortify. |
| `council_funds` | none | Take two stars during Council. |
| `outlaw` | `opponent` | Name a different active faction during Council. |
| `end_phase` | none | Finish Neutral, Draft, Attack or Fortify when eligible. |

## Errors and recovery

A normal rejection has `status=rejected` with `result.code` and `result.detail`. Treat it as feedback and resubmit a corrected request using the unchanged tick. Startup failures use top-level `status=error`, `code` and `detail`. File and stream failures can also close the pipe. The protocol limits requests and config files to 16,384 UTF-8 bytes, nesting to 12 levels and replay files to 256 MiB. Use a single object with unique keys and no blank lines.

Rule errors carry `seat`, `active`, `phase`, a human-readable `hint`, and the attempted `order` when it can be encoded. A pending borough adds `region`. Some input errors are caught by the parser first. Extra fields are noted below.

| Code | Meaning and detail |
| --- | --- |
| `FINISHED` | The match has a result. Read `winners` from the view. |
| `WRONG_SEAT` | Wait for `active` to match the bound seat. Primarily relevant to the in-process adapter. |
| `UNKNOWN_ORDER` | Use a listed `type`. A parser rejection carries `field`, an untrusted `value` and `hint`. |
| `UNEXPECTED_FIELD` | Supply only declared properties. The parser identifies the untrusted `field` with a `hint`. |
| `HALL_REQUIRED` | Choose a legal hall site in `region` before continuing. |
| `WRONG_PHASE` | Check `phase` and request the legal list again. |
| `BAD_DISTRICT` | Use a map ID. The parser returns `field`, untrusted `value` and `hint`. |
| `WRONG_OWNER`, `WRONG_REGION` | Check district ownership and the required borough. |
| `BAD_AMOUNT`, `BAD_TERM` | Read `field`, `min`, `max` and optional `except`. |
| `NEEDS_TROOPS` | Choose a stack with a spare troop or an available deployment. |
| `UNSPENT_DRAFT` | Deploy the remaining `draft` before advancing. |
| `NEEDS_STARS` | Check `need` against `have`. |
| `COMMANDER_PRESENT`, `POWER_UNAVAILABLE` | Check the commander, armed state, charges and cost. |
| `FACILITY_LOCKED`, `SITE_OCCUPIED` | Check enabled structures and choose a free site. |
| `NO_ROUTE`, `CANNOT_FIRE`, `CANNOT_AIRLIFT` | Check links, ownership, unused facilities or mayor privileges against `legal`. |
| `ALREADY_FORTIFIED`, `NO_CAPTURE` | Check the transfer flag or the current capture pair. |
| `BAD_OPPONENT`, `CANNOT_OFFER` | Check active opponents, agreements and whether an offer has already been made. |
| `CANNOT_ADD_NEUTRAL` | Use the assigned neutral side and a district below its troop cap. |
| `INVALID_JSON`, `REQUEST_TOO_LARGE` | `field` and `hint` identify the invalid or oversized line. |
| `BAD_OPERATION`, `BAD_TOPIC`, `BAD_FIELD`, `BAD_CONFIG` | Check `field` and `hint` for an unknown operation, topic, missing key, wrong type or unsupported configuration. |
| `BAD_INTEGER` | `field`, `value`, `min` and `max` describe the allowed integer range. |
| `TEXT_LIMIT` | `field`, `bytes` and `max_bytes` identify excess UTF-8 length. |
| `STALE_VIEW` | Read `sent`, `expected` and `hint`. Observe again even if the tick matches and only the hash changed. |
| `ORDER_LIMIT` | `field` and `hint` explain the stop. The envelope reports `order_limit`. Start a new session. |
| `SESSION_ERROR` | Terminal configuration, replay or storage failure with a diagnostic string. Check paths and file integrity. |

## Recording and testing

The first line of a private recording holds `format`, the host's configuration with its resolved seed, and `start_hash`. Each remaining line holds a complete event, optional marked reason or changed notes, and a private `state_hash`. The latter covers the deterministic state including the dice engine and the record's annotations. FNV-1a detects accidental changes. It provides no authentication. Preserve the original formatting and field order. LF and CRLF work. A journal ending on a complete earlier record can be resumed. A partial or inconsistent record fails verification.

The C++ binding is in [seat.h](native/seat.h). [orders.cpp](native/orders.cpp) defines order fields, legal ranges and rejection codes. The native checker compares serialized commands with direct events and privately varied dice states. [verify_seat.py](tools/verify_seat.py) checks the real subprocess from an empty directory, including Unicode, stale observations, session budgets, restart, tampering, input limits and the public example. [Native results](reports/seat-check.txt) and [process results](reports/seat-wire.txt) are retained separately.

For an LLM client, cache the map, send compact observations and changed events, and cap calls independently of the host's order limit. For example, reserve nine decisions at 2,000 input and output tokens combined per decision for an 18,000-token gameplay budget. Use bounded `auto` requests between important decisions. Actual billing depends on the model and its surrounding instructions. The bundled client performs no model calls.
