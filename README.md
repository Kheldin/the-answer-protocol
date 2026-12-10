# The Answer Protocol (TAP)

A multi-user dungeon (MUD) set in a gym, built on **The Answer Protocol**, a
line-based TCP protocol (see [`protocol-rfc.html`](protocol-rfc.html)).

The project has three programs:

| Program | Role |
|---|---|
| `server.out` | The TAP server: holds the world and every player's state |
| `cli.out` | A terminal client that sends TAP commands |
| `gui.out` | A graphical client (raylib) |

> The GUI does not send its game actions to the server yet: its fights,
> quests and inventory run locally for now. Wiring it to the server is the
> last step of the project.

## Build and run

Requirements: `clang++` with `libc++` and C++23,
[nlohmann/json](https://github.com/nlohmann/json), and
[raylib](https://www.raylib.com/) for the GUI only.

```sh
make install             # installs nlohmann-json, raylib and llvm with Homebrew
make server.out          # or: make (builds all three)
make run-server          # ./server.out, listens on port 8080
make run-server-valgrind # the same under valgrind (leaks, fds)
./cli.out [IP PORT]      # defaults: 127.0.0.1 8080
./gui.out [IP [PORT [USERNAME]]]
make lint                # clang-format check + clang-tidy, fails on any problem
make format              # rewrites the sources in the .clang-format style
```

The CLI sends each line exactly as typed (RFC syntax, any case) and prints
every server line as it arrives, events included. `help` lists the commands
and `exit` leaves; neither is sent. The GUI uses the same connection class.
An invalid port is refused with a message by both clients.

The GUI shows only what the server says and acts only through commands: a
refused name stops it at startup with the server's error, every action sends
its command (walking through a door sends `MOVE <direction>`, the buttons send
`TALK`, `QUEST`, `TAKE`, `DROP`, `USE`, `BUY`, `TRAIN`, `REST`, `ATTACK`,
`DEFEND`, `FLEE`...), and the room, inventory, HP, XP and quests are redrawn
from the replies (`LOOK`, `INVENTORY`, `STATUS`, `QUESTS`) and the events. The
server answers commands in order, so the GUI reads each reply as the answer
to its oldest command still waiting. `GROUP` opens the chat input with
`/GROUP ` typed; any command can be typed there after `/`.

If a dependency is not installed system-wide, point the Makefile at it:
`make NLOHMANN_DIR=/path/to/nlohmann-json RAYLIB_DIR=/path/to/raylib`. By
default it looks in `$HOME/.brew/opt/nlohmann-json` and
`$HOME/.brew/opt/raylib`. When `libraylib.a` is there, the GUI links it
statically: Homebrew's `libraylib.so` needs a newer glibc than Ubuntu 22.04
has.

Run the server **from the repository root**: it reads `data/world.json`
relative to the current directory. It writes its log to `logfile` (see
[Server logging](#server-logging)).

Any TCP tool can talk to the server:

```sh
nc 127.0.0.1 8080
CONNECT alice
LOOK
```

## The world: `data/world.json`

The server loads the world once, at startup. The file is never modified:
everything that changes during a game (items in rooms, inventories, fights,
quests) is kept in memory.

| Key | Used by the server for |
|---|---|
| `rooms.<id>` | `name`, `description`, `exits` (direction → room id), `npcs`, starting `items`, `machines` (`TRAIN`: id → `name`, `energy` cost, `xp` gain), `rest` (`REST`: HP restored) |
| `npcs.<id>` | `name`, `role` (`enemy`, `quest_giver`, `merchant`), `dialogue` (lines joined into one reply), `stats.hp`, `stats.damage`, `stock` (items a vendor hands out with `BUY`) |
| `items.<id>` | `name` (players can use it instead of the id), `type` and `value` (`USE`: a `CONSUMABLE` restores `value` HP, a `BOOSTER` raises the damage bonus to `value`) |
| `quests[]` | `id`, `description`, `type`, `target`, `giver`, `reward_xp`, optional `count` |

Players start in `reception`.

**Checked at startup.** The server checks the whole file before it opens its
port, and refuses to start if anything is wrong. Each problem is logged as a
`world_invalid` entry (see [Server logging](#server-logging)) with its place
in the file, so all of them can be fixed in one go:

```json
{"ts":"…","level":"ERROR","event":"world_invalid","file":"data/world.json","problem":"unknown room \"gym\"","where":"rooms.pool.exits.west"}
```

The checks:

- the file is valid JSON, and every field the server reads has the right type;
- the `reception` room exists;
- every exit leads to an existing room;
- every NPC and item listed in a room or a vendor's `stock` exists, and an
  item is in at most one place (items are unique);
- `machines`, `rest`, item `type` and `value` have the right types;
- an NPC with the role `enemy` has `stats.hp` (at least 1) and
  `stats.damage` (at least 0);
- quests have a unique `id`, a `type` of `TALK`, `TAKE`, `ATTACK`, `BUY`,
  `TRAIN` or `REST`, a giver NPC found in a room, and a target that can be
  reached: an NPC in a room (an enemy for `ATTACK`, a vendor with a `stock`
  for `BUY`), an item in a room for `TAKE`, a machine for `TRAIN`, a room
  with `rest` for `REST`; `reward_xp` is at
  least 0 and `count` at least 1.

The server then exits with status 1. Because of this check, commands never
meet a broken world while the server runs.

## Protocol implementation notes

All commands of the RFC are implemented: `CONNECT`, `LOOK`, `MOVE`, `QUIT`,
`CHAT`, `WHO`, `GROUP CREATE/INVITE/JOIN/LEAVE`, `TAKE`, `DROP`, `INVENTORY`,
`TALK`, `ATTACK`, `STATUS`, `QUEST`, `QUESTS`, and every event of section 6.2.

Choices made where the RFC leaves room:

- **Case-insensitive input.** Command names, `GROUP` subcommands, `CHAT`
  scopes, player names, NPCs, items, rooms and directions can be typed in any
  case (`look`, `talk RECEPTIONIST`). Because player names are matched this
  way, `CONNECT Bob` is refused if `bob` is already connected.
- **Ids or display names.** NPCs and items can be named by id
  (`sparring_partner`, `whey`) or by display name (`Iron Challenger`,
  `Whey Protein`), as RFC section 8.3 allows.
- **`MOVE`** accepts a direction (`MOVE east`, as in the RFC) or the id of a
  neighbouring room (`MOVE muscu`). Only rooms listed in the current room's
  `exits` can be reached.
- **Unique items** (RFC section 8). `TAKE` moves an item from the room to the
  inventory and `DROP` moves it back, so an item is never duplicated. When a
  player disconnects, what they carried is dropped in their room.
- **Events** go to the other players concerned, not to the player who caused
  them: the sender of `CHAT` gets `OK` (the GUI already shows its own
  messages). Players who have not sent `CONNECT` receive no events.
- **Input safety** (RFC section 9.2). Each line is one command; commands
  split across packets or sent together in one packet are both handled. A line
  ending in `\r\n` is accepted. A line longer than 1023 bytes is rejected
  with a single `ERR 500` and the rest of it is ignored. A line that is not
  valid UTF-8 is rejected with `ERR 500`, so invalid bytes are never sent to
  other players. Chat messages and player names containing control
  characters are rejected too, since they would be sent to other players'
  terminals.
- **Text replies stay on one line.** `TALK` replaces line breaks found in
  `dialogue` with spaces. JSON replies are always single-line.
- **Combat extensions** (see [Combat system](#combat-system-rfc-611)): the
  commands `DEFEND` and `FLEE`, the event `EVT ROOM COMBAT`, the
  `damage_taken`, `respawn` and `respawn_hp` fields of combat replies, and the
  `level`, `xp` and `xp_next` fields of `STATUS`, and its `target` and
  `target_hp` fields during a fight. The RFC leaves
  combat to implementers (section 6.1.1) and suggests such commands.
- **Gym extensions**, so that every action of the GUI goes through the
  server: `USE <item>` (an item of the inventory, by id or name; it goes back
  to its place in `world.json`, so the world never runs out), `BUY <item>`
  (from the `stock` of a vendor in the room; there is no currency), `TRAIN
  <machine>` (a machine of the room: costs its `energy`, gives its `xp`) and
  `REST` (in a room with `rest`, the shower). They reply `OK used=<id>`,
  `OK bought=<id>`, `OK trained=<id>` and `OK hp=<hp>`.

### Error codes

Codes from the RFC: `201`, `301`, `401`, `402`, `404`, `405`, `406`.
Codes added by this implementation:

| Code | Message | When |
|---|---|---|
| 202 | `WHITESPACE_IN_NAME` | `CONNECT` with whitespace in the name |
| 203 | `ALREADY_CONNECTED` | `CONNECT` sent twice |
| 204 | `EMPTY_NAME` | `CONNECT` without a name |
| 205 | `NOT_AUTHENTICATED` | Any command other than `CONNECT`/`QUIT` before `CONNECT` |
| 206 | `PLAYER_NOT_CONNECTED` | `GROUP INVITE` of an unknown player |
| 207 | `INVALID_NAME` | `CONNECT` with a control character in the name |
| 208 | `GROUP_DO_NOT_EXIST` | `GROUP JOIN` with a name that leads no group |
| 302 | `ALREADY_IN_ROOM` | `MOVE` to the current room |
| 403 | `NOT_INVITED` | `GROUP JOIN` without an invitation |
| 407 | `NOT_IN_COMBAT` | `DEFEND` or `FLEE` outside a fight |
| 404 | `MACHINE_NOT_FOUND` | `TRAIN` with a machine that is not in the room |
| 408 | `ITEM_NOT_USABLE` | `USE` of an item with no `CONSUMABLE` or `BOOSTER` type |
| 409 | `NOT_ENOUGH_ENERGY` | `TRAIN` with less HP than the machine costs |
| 410 | `CANNOT_REST_HERE` | `REST` in a room without `rest` |
| 411 | `IN_COMBAT` | `TRAIN` or `REST` during a fight |
| 500 | `UNKNOWN_COMMAND` | Unknown command, missing or extra argument, line too long, or not valid UTF-8 |
| 902 | `INTERNAL_ERROR` | A command failed on a server error (9xx: system errors, RFC 7.3). Logged as `command_failed`; the server goes on serving everyone, and the next commands are handled as usual |

## Groups

- `GROUP CREATE` takes no argument: the server picks the id (`group1`,
  `group2`, …) and the creator becomes the leader.
- Any member can invite. The invited player receives
  `EVT GROUP INVITE <leader>`, the name to give to `GROUP JOIN`.
- `GROUP JOIN <leader>` requires an invitation to that group; the invitation
  is used up on joining. A player belongs to at most one group.
- When the leader leaves, another member becomes leader. An empty group is
  deleted.

## Combat system (RFC 6.1.1)

The base numbers are the same as in the GUI fight mini-game, so both behave
alike once the GUI uses the server.

**Commands.** `ATTACK <npc>` from the RFC, plus two commands of our own:

| Command | Effect |
|---|---|
| `ATTACK <npc>` | Starts a fight or plays a round: the player hits, then the enemy hits back if still standing |
| `DEFEND` | The player does not hit; the enemy's counter-attack deals **half** damage, and the player's next `ATTACK` deals **50% more** (a riposte) |
| `FLEE` | Ends the fight; turning your back costs one last hit at **half** damage |

`DEFEND` and `FLEE` take no argument (they act on the current fight) and reply
`ERR 407 NOT_IN_COMBAT` outside a fight. `MOVE` to another room also ends a
fight, without the parting hit, since the player has to walk away first.

**Turn-based mechanics and initiative.** Each command is one round, and the
**player always acts first**: their hit lands before the enemy's
counter-attack, so a killing blow is never answered. There is no timer: the
player plays each round at their own pace, which fits a text protocol where
every command gets one reply. Giving the player the initiative keeps fights
predictable and makes `DEFEND` a real choice rather than a gamble.

**Damage formulas.**

| Who | Damage |
|---|---|
| Player, `ATTACK` | `35 + bonus_damage`, × 1.5 (rounded down) right after a `DEFEND` |
| Enemy, after an `ATTACK` | its `stats.damage` |
| Enemy, after a `DEFEND` or `FLEE` | `stats.damage / 2` (rounded down) |

`bonus_damage` is meant for boosters (such as Testo). It stays at 0 on the
server for now, since no command uses items yet. There are no critical hits:
the result of a round is predictable, and the reply says exactly what
happened.

**Health.** Players start with 100 HP. A player's HP is their energy: the
items already describe themselves as restoring "HP / Energy", so a separate
value would only duplicate it.

**Enemies.** Their HP and damage depend on their difficulty:

| Enemy | Room | HP | Damage | XP reward |
|---|---|---|---|---|
| Cardio Queen (`cardio_queen`) | cardio | 60 | 10 | 60 |
| Iron Challenger (`sparring_partner`) | muscu | 100 | 15 | 100 |
| Pool Shark (`pool_shark`) | pool | 140 | 20 | 140 |

The XP reward equals the enemy's max HP, so a harder enemy is worth more.
Only NPCs with the role `enemy` can be attacked; others reply
`ERR 405 NPC_NOT_HOSTILE`.

**Replies.** `ATTACK`, `DEFEND` and `FLEE` reply with the RFC's fields plus
`damage_taken`:

```
OK {"attacker_hp":63,"target_hp":13,"damage":52,"damage_taken":15,"status":"combat"}
```

| `status` | Meaning |
|---|---|
| `combat` | Both are still standing; the fight goes on |
| `victory` | The enemy reached 0 HP: the player gains the XP reward |
| `fled` | The player fled; the fight is over |
| `defeat` | The player reached 0 HP and respawns (see below) |

**Respawn.** A defeated player respawns in the reception, a room without
enemies, with **half their max HP**. The reply adds
`"respawn":"reception","respawn_hp":55`, and the players of both rooms get the
usual `EVT ROOM PRESENCE LEAVE/ENTER` events. Half HP makes a defeat cost
something without leaving the player unable to play.

**Fight state.**

- A fight starts with the first `ATTACK` on an enemy, which then has its full
  `stats.hp`. Attacking another enemy starts a new fight.
- Each player fights their own copy of an enemy: two players attacking the
  Iron Challenger do not share its HP. This avoids one player stealing
  another's victory.
- `STATUS` reports `"status":"combat"` during a fight, with the enemy and its
  HP: `{"hp":85,"max_hp":100,"status":"combat","level":1,"xp":0,"xp_next":100,"target":"sparring_partner","target_hp":65}`.
  Otherwise it reports `healthy` (`ko` is reserved for 0 HP, which respawning
  prevents).

**Results are shared and logged.** After each round, the other players in the
room receive an event (our extension: the RFC defines no combat event):

```
EVT ROOM COMBAT <username> <npc-id> <status> damage=<damage> target_hp=<hp>
```

The server log records every round: player, enemy, result, damage dealt and
taken, and both HP.

**Experience.** Reaching `level × 100` XP gives a level, which raises the
maximum HP by 10 (current HP is not refilled). XP restarts from 0 at each
level. `STATUS` shows the progression: `level`, `xp` (earned in the current
level) and `xp_next` (the XP that gives the next level, `level × 100`).

**Status effects.** None besides the riposte of `DEFEND`, which lasts one
round. Boosters (`bonus_damage`) are the planned lasting effect, once items
can be used.

## Quest system (RFC 6.1.2)

**Givers.** Each quest names its giver NPC (`giver` in `world.json`):

| Quest | Giver | Objective | Reward |
|---|---|---|---|
| `register_gym` | Receptionist (reception) | `TALK` to the receptionist | 25 XP |
| `protein_up` | Receptionist (reception) | `BUY` an item from the vendor | 30 XP |
| `use_bench` | Receptionist (reception) | `TRAIN` on the bench press (muscu) | 10 XP |
| `use_press` | Receptionist (reception) | `TRAIN` on the leg press (muscu) | 10 XP |
| `use_treadmill` | Receptionist (reception) | `TRAIN` on the treadmill (cardio) | 10 XP |
| `take_shower` | Receptionist (reception) | `REST` in the locker room | 40 XP |
| `heavy_weight` | Marco (parking) | Win an `ATTACK` against the sparring partner | 100 XP |

**Dependencies.** An NPC's quests form a chain, in the order of
`world.json`. `QUEST <npc>` behaves as follows:

- If the player has an unfinished quest from that NPC, the reply shows it
  again with `"status":"active"`.
- Otherwise the NPC gives its next quest (`"status":"available"`), which is
  accepted at once.
- If the NPC has nothing left to give, the reply is
  `ERR 406 NO_QUEST_AVAILABLE`.

Accepting by asking keeps the protocol to the RFC's two commands, with no
separate "accept" step.

**Progression.** A quest has a `type` and a `target`. Each successful
matching action advances it by one:

- `TALK` to the target NPC;
- `TAKE` of the target item;
- a `victory` against the target NPC;
- `BUY` from the target vendor;
- `TRAIN` on the target machine;
- `REST` in the target room.

The goal is 1 unless the quest sets `count`. Only actions done **after**
accepting the quest count, so a quest always comes from its giver first.
One exception: a `TAKE` or `BUY` quest counts the matching items the player
already holds when it is given (an item taken or bought too early is not
lost for the quest, and the vendor may have none left).
Progress is shown by `QUESTS` as `"progress":"0/1"`.

**Completion.** Automatic: once the goal is reached, the quest is marked
completed and its reward is given. The giver's next quest then starts at
once, as if `QUEST <giver>` had been sent. There is no command to turn a quest in,
which avoids a trip back to the giver for every objective.

**Rewards.** Experience only (`reward_xp`), so rewards do not interfere with
unique items. The `reward` field of the `QUEST` reply reads `"25 XP"`.

**Additional commands.** None: no `ABANDON_QUEST` is needed while quests
cannot fail.

## Server logging

The server logs to two places:

- **`logfile`** (in the directory the server runs from): one JSON object per
  line, for tools (`jq`, `grep`). The file is appended to, never truncated.
- **The terminal**: the same entries in a readable form, coloured when the
  output is a terminal. DEBUG and INFO go to **stdout**, WARNING and above to
  **stderr**, so problems can be watched on their own:
  `./server.out 2>errors.txt` or `./server.out >/dev/null`.

**Format.** Every entry starts with the same three fields, followed by the
entry's own fields:

```json
{"ts":"2026-12-08T14:44:44.917+01:00","level":"INFO","event":"item_taken","item":"testo","player":"alice","room":"muscu"}
```

| Field | Content |
|---|---|
| `ts` | Local time, ISO 8601, to the millisecond, with the UTC offset |
| `level` | `DEBUG`, `INFO`, `WARNING`, `ERROR` or `CRITICAL` |
| `event` | The entry type (tables below) |

Player-controlled text is escaped by the JSON encoding, so a chat message
cannot forge a log line. Lines that are not valid UTF-8 are never written to
the log: only their size is.

**Connections and traffic.**

| `event` | Level | Fields | When |
|---|---|---|---|
| `world_loaded` | INFO | `file`, `rooms`, `npcs`, `items`, `quests` | `data/world.json` passed the startup check |
| `world_invalid` | ERROR | `file`, `where` (path in the file, absent for the whole file), `problem` | One problem of `data/world.json`; the server then exits without listening |
| `server_started` | INFO | `port` | The server listens |
| `client_connected` | INFO | `fd`, `ip` | A connection is accepted |
| `client_disconnected` | INFO | `fd`, `ip`, `player`, `room`, `items_dropped` | A connection ends (QUIT, closed socket, error) |
| `command` | INFO | `fd`, `ip`, `player`, `command`, `args` | Every command received, before it runs |
| `command_rejected` | WARNING | `fd`, `ip`, `player`, `reason` (`unknown_command`, `invalid_utf8`, `line_too_long`), `command` or `bytes` | A line answered with `ERR 500` before reaching a command |
| `command_failed` | ERROR | `fd`, `ip`, `player`, `command`, `args`, `error` | A command threw: the client gets `ERR 902 INTERNAL_ERROR`, the other players are not affected |
| `response` | INFO (ERROR for 9xx) | `fd`, `ip`, `player`, `reply`, `error_code` for an `ERR` | Every reply sent to a client |
| `event_sent` | INFO | `text`, `recipients` | Every `EVT` line, with the number of players who received it |

**World state.** All have `player` and `room` (the room after the change).

| `event` | Fields |
|---|---|
| `player_moved` | `from` |
| `item_taken`, `item_dropped` | `item` |
| `npc_talk` | `npc` |
| `combat_round` | `npc`, `status`, `damage`, `damage_taken`, `player_hp`, `npc_hp`, plus `respawn` and `respawn_hp` on a defeat |
| `quest_accepted` | `quest`, `npc` |
| `quest_progress` | `quest`, `progress`, `goal` |
| `quest_completed` | `quest`, `reward_xp` |
| `group_created`, `group_joined`, `group_left` | `group` |

Other entries have the type `message` and a free-text `msg` (for example a
`poll()` failure, at CRITICAL).

**Abuse detection.** Two patterns are detected and logged as WARNING:

| `event` | Rule | Fields |
|---|---|---|
| `abuse_command_flood` | More than 20 lines from one connection in 1 second | `fd`, `ip`, `player`, `limit`, `window_s` |
| `abuse_rapid_connections` | More than 10 connections from one IP in 60 seconds | `ip`, `limit`, `window_s` |

Each is logged once per time window, not once per extra line, so a flood
cannot fill the log. Normal play stays far below the limits: the GUI sends at
most three commands for one action. Abuse is only logged, not blocked: the
commands are still answered.

**Monitoring.** Some useful commands:

```sh
tail -f logfile | jq -c 'select(.level != "INFO")'          # problems only
jq -c 'select(.event | startswith("abuse_"))' logfile        # abuse patterns
jq -r 'select(.event == "command") | .player // "(before CONNECT)"' logfile | sort | uniq -c
jq -c 'select(.event == "combat_round" or (.event | startswith("quest_")))' logfile
```

**Performance.** One entry is a few hundred bytes. The file is flushed after
each entry, so `tail -f` shows it at once. At this server's scale (a few
commands per second) the cost is negligible next to the network I/O; a
higher-traffic server would buffer writes or log from a separate thread.

## Networking

The server is single-threaded and uses `poll()` to wait on the listening
socket and every client at once.

We chose `poll()` over `epoll()` for two reasons:

- `poll()` is POSIX, while `epoll()` exists only on Linux.
- With a few dozen players, going through every socket on each wake-up costs
  nothing noticeable. `epoll()` only pays off with thousands of connections.

Each client has a receive buffer. Complete lines are handled one by one, and
an incomplete line waits for the rest. `QUIT` replies `OK bye`, and the
connection is then closed.

## Limitations

- Everything is kept in memory: restarting the server resets the world, and a
  player who disconnects loses their quests, XP and fight state.
- The server listens on port 8080, which is not configurable yet.
