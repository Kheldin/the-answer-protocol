*This project has been created as part of the 42 curriculum by kacherch, anrogard.*

# The Answer Protocol (TAP)

## Description

**The Answer Protocol (TAP)** is a multiplayer retro text adventure (MUD) set in
a gym, built in C++23 over a line-based TCP protocol specified in
[`protocol-rfc.html`](protocol-rfc.html) (RFC 42TAP). Its goal is to let
multiple players connect simultaneously to a shared virtual world, explore
interconnected rooms, exchange real-time chat messages, form groups, manage
unique world items, complete quests, and fight enemies from either a terminal
client or a graphical client — while keeping both clients interchangeable with
other RFC 42TAP implementations.

The repository delivers three programs and static world data (`data/world.json`):

| Program | Role |
|---|---|
| `server.out` | Single-threaded TCP server holding the world and every player's state |
| `cli.out` | Terminal client sending raw RFC 42TAP commands with real-time event display |
| `gui.out` | Graphical client built with raylib, driven entirely by server replies and events |

## Instructions

### Prerequisites

- `clang++` with `libc++` and C++23 support
- [nlohmann/json](https://github.com/nlohmann/json) (server JSON serialization/parsing)
- [raylib](https://www.raylib.com/) (GUI client only)
- `clang-format` and `clang-tidy` from LLVM (for `make lint` and `make format`)

### Installing Dependencies

On machines with Homebrew (default setup at 42):

```sh
make install   # installs nlohmann-json, raylib, and llvm via Homebrew
```

If dependencies are installed in custom prefixes rather than system paths or
`$HOME/.brew`, pass them to `make`:

```sh
make NLOHMANN_DIR=/path/to/nlohmann-json RAYLIB_DIR=/path/to/raylib LLVM_BIN=/path/to/llvm/bin
```

When `libraylib.a` is present in `RAYLIB_DIR/lib`, the GUI links it statically
(avoiding glibc version mismatches with Homebrew's shared library); otherwise it
falls back to `-lraylib`.

## Building and Running

Run every command **from the repository root** so `server.out` and `gui.out` can
read `data/world.json` and `src/gui/assets/`.

### Makefile Targets

| Target | Action |
|---|---|
| `make install` | Installs `nlohmann-json`, `raylib`, and `llvm` via Homebrew |
| `make` / `make all` | Builds `server.out`, `cli.out`, and `gui.out` |
| `make server.out` / `cli.out` / `gui.out` | Builds a single binary |
| `make run-server` | Builds and runs `./server.out` (listens on TCP port `8080`) |
| `make run-server-valgrind` | Runs `./server.out` under Valgrind (`--leak-check=full --track-fds=yes`) |
| `make run-client` | Builds and runs `./cli.out` (`127.0.0.1:8080`) |
| `make run-client-gui` | Builds and runs `./gui.out` (`127.0.0.1:8080`, username `Antoine`) |
| `make lint` | Runs `clang-format --dry-run --Werror` and parallel `clang-tidy` on all sources and headers |
| `make format` | Reformats all sources and headers in place (`.clang-format`, LLVM style) |
| `make clean` | Removes object and dependency files (`obj/`) |
| `make fclean` | Removes `obj/` and all compiled binaries |
| `make re` | Full rebuild (`fclean` + `all`) |

### Running Each Component

```sh
# 1. Start the server (writes structured JSON logs to ./logfile)
make run-server

# 2. Connect with the CLI client (defaults: 127.0.0.1 8080)
./cli.out [IP PORT]

# 3. Connect with the GUI client (defaults: 127.0.0.1 8080 Antoine)
./gui.out [IP [PORT [USERNAME]]]

# Or connect with any raw TCP tool
nc 127.0.0.1 8080
```

**CLI command interface choice (Subject V.3).** We chose approach (1): `cli.out`
sends every input line directly to the server using RFC 42TAP syntax (in any
case) and prints server replies and asynchronous events as they arrive. Two
local helper commands are not sent to the server: `help` prints the command
reference, and `exit` disconnects immediately. Both `cli.out` and `gui.out`
validate IP addresses and ports (`parse_port`) and exit cleanly on disconnect or
`QUIT`.

**GUI client.** `gui.out` authenticates with `CONNECT <username>` before opening
its window (exiting with the server's error if the name is rejected). Every
action sends a protocol command (`MOVE <direction>`, `TALK`, `QUEST`, `TAKE`,
`DROP`, `USE`, `BUY`, `TRAIN`, `REST`, `ATTACK`, `DEFEND`, `FLEE`, `CHAT`,
`GROUP`, `LOOK`, `WHO`, `STATUS`, `QUESTS`, `QUIT`), and the room view,
inventory, HUD, player counters, chat tabs, and quest log redraw exclusively
from server replies and events. Clicking `GROUP` opens the chat input prefilled
with `/GROUP `; any raw protocol command can be sent from chat by prefixing it
with `/`.

## Architecture

### Server Concurrency Model and Command Dispatcher

The server is **single-threaded** and uses POSIX `poll()` (`src/network/server.cpp`)
to multiplex the listening socket and all connected clients in one event loop:

- **Why `poll()` over `epoll()`:** `poll()` is portable POSIX (works identically
  on Linux and macOS), and for a MUD server handling tens of concurrent players
  the linear scan of `pollfd` entries has negligible overhead compared to I/O.
- **No shared-state locks required:** A single thread owns `clients`, `groups`,
  `room_items`, `npc_stock`, and `item_home`, eliminating data races on item
  uniqueness, combat state, and group transitions.
- **Command dispatcher vs inline handling:** Incoming bytes are appended to each
  `Client`'s per-connection receive buffer (`Client::buffer`). `Server::process_msg()`
  splits complete `\n`-terminated lines, validates length (max 1023 payload
  bytes + `\n`), UTF-8 encoding, and abuse limits, parses `Command{type, payload}`,
  and delegates to a central **dispatcher** (`Server::dispatch_command()` in
  `src/network/server_commands.cpp`). Each command handler is a dedicated method
  wrapped in a `try/catch` inside `process_msg()`, so an unexpected error returns
  `ERR 902 INTERNAL_ERROR` and logs `command_failed` without disrupting any other
  client.

### Client Architecture

- **Shared networking (`src/cli/cli_client.cpp`):** `Cli` manages the TCP socket
  and spawns a dedicated background `listenerThread` that reads `\n`-delimited
  lines asynchronously while the main thread handles keyboard input (`poll()` on
  `STDIN_FILENO` in `cli.out`) or renders frames (`gui.out`).
- **GUI synchronization (`src/gui/game_app.cpp`):** Because the server answers
  commands strictly in FIFO order, `GameApp` tracks sent commands in `_pending`
  and matches each incoming `OK`/`ERR` reply to the oldest pending command, while
  routing `EVT` lines immediately to `handleEvent()`. All graphics render onto a
  1920×1080 `RenderTexture2D` scaled proportionally to the host display so
  hitboxes and UI coordinates match every monitor resolution.

### Repository Layout

| Path | Responsibility |
|---|---|
| `src/network/server.cpp` | Socket setup, `poll()` loop, framing, UTF-8/flood checks, disconnect cleanup |
| `src/network/server_commands.cpp` | `dispatch_command()` and all world, combat, quest, item, and gym handlers |
| `src/network/group_commands.cpp` | `GROUP CREATE/INVITE/JOIN/LEAVE` and `send_msg()` logging |
| `src/network/world_check.cpp` | Startup validation of `data/world.json` |
| `src/utils/logger.cpp`, `src/utils/utils.cpp` | Structured JSON logger, UTF-8 validator, string helpers |
| `src/player.cpp`, `include/player.hpp` | Shared player stats (HP/energy, XP, level, bonus damage, room, inventory) |
| `src/cli/cli_client.cpp`, `src/cli/cli_main.cpp` | TCP client library and interactive CLI entry point |
| `src/gui/*.cpp`, `include/gui/*.hpp` | Raylib GUI (`GameApp`, `WorldController`, `MiniGames`, `HudRenderer`, `ChatBox`, `Inventory`, `QuestLog`, `AssetManager`) |
| `data/world.json` | Static world definition (rooms, exits, NPCs, items, quests, GUI hitboxes/assets) |

## Protocol Implementation

All commands of RFC 42TAP are implemented: `CONNECT`, `LOOK`, `MOVE`, `QUIT`,
`CHAT`, `WHO`, `GROUP CREATE`, `GROUP INVITE`, `GROUP JOIN`, `GROUP LEAVE`,
`TAKE`, `DROP`, `INVENTORY`, `TALK`, `ATTACK`, `STATUS`, `QUEST`, and `QUESTS`,
along with every event of RFC section 6.2 (`EVT ROOM PRESENCE ENTER/LEAVE`,
`EVT ROOM CHAT`, `EVT GLOBAL CHAT`, `EVT GROUP INVITE/JOIN/LEAVE/CHAT`, and
`EVT STATS players=<count>`).

### RFC 42TAP vs Subject V.5 Examples (`WHO` and `TALK`)

The subject mandates strict adherence to RFC 42TAP and cross-group client
interchangeability, yet its illustrative examples in Section V.5 contradict the
RFC for two commands:

| Command | RFC 42TAP (server output) | Subject V.5 example |
|---|---|---|
| `WHO` | `OK players=<count>` | `OK { "room": ["alice", "bob"], "server": 5 }` |
| `TALK` | `OK <dialogue>` | `OK { "npc": "guard", "dialogue": "..." }` |

**Choice and justification:** Our server strictly implements the **RFC 42TAP**
formats (`OK players=<count>` and `OK <dialogue>`) so any RFC-compliant client
from another group works without modification. On the client side, our GUI reads
RFC replies by default (obtaining the in-room player count from `LOOK`'s
`players` array and `EVT ROOM PRESENCE`) and also accepts the subject's JSON
format as a fallback for maximum interoperability.

### Deviations and Documented Extensions

- **Case-insensitive matching:** Command names, `GROUP` subcommands, `CHAT`
  scopes, player names, NPCs, items, rooms, and directions match
  case-insensitively (`look`, `talk RECEPTIONIST`). `CONNECT Bob` is refused
  with `ERR 201 NAME_IN_USE` if `bob` is already connected.
- **Canonical IDs and display names (RFC 8.3):** NPCs, items, and machines can
  be referenced by ID (`sparring_partner`, `whey`, `bench`) or by display name
  (`Iron Challenger`, `Whey Protein`, `Bench Press`), including multi-word names.
- **`MOVE` accepts direction or adjacent room ID:** `MOVE east` follows RFC
  5.1.3; `MOVE muscu` is also accepted as a convenience when `muscu` is a direct
  exit of the current room.
- **Unique items (RFC 8):** `TAKE` moves an item from the room to inventory and
  `DROP` moves it back; items are never duplicated. Disconnecting drops all
  carried items into the player's current room before broadcasting leave events.
- **Events are not echoed to the sender:** Unlike Subject V.5's chat example,
  `CHAT` returns `OK` to the sender and broadcasts `EVT <SCOPE> CHAT` to the
  other recipients in that scope (avoiding duplicate messages in the GUI).
  Unauthenticated sockets receive no events.
- **Input safety (RFC 9.2 & 9.4):** Fragmented and coalesced TCP messages are
  buffered and processed line by line; `\r\n` is tolerated. Lines longer than
  1023 payload bytes (1024 bytes including `\n`), invalid UTF-8 sequences, and
  control characters in usernames or chat messages are rejected with `ERR 500`
  or `ERR 207`. `TALK` replaces line breaks in dialogue with spaces so every
  server message remains single-line.
- **Combat extensions (RFC 6.1.1):** Added `DEFEND`, `FLEE`, `EVT ROOM COMBAT`,
  extra combat reply fields (`damage_taken`, `respawn`, `respawn_hp`), and extra
  `STATUS` fields (`level`, `xp`, `xp_next`, plus `target` and `target_hp`
  during combat).
- **Gym gameplay extensions:** Added `USE <item>` (restores HP for `CONSUMABLE`
  or sets `bonus_damage` for `BOOSTER`, returning the unique item to its home
  room or vendor stock), `BUY <item>` (moves an item from a vendor's `stock` to
  inventory), `TRAIN <machine>` (spends HP/energy for XP), and `REST` (recovers
  HP in rooms with `rest`, such as the locker room shower). Replies are
  `OK used=<id>`, `OK bought=<id>`, `OK trained=<id>`, and `OK hp=<hp>`.

### Error Codes

RFC 42TAP standard codes implemented: `201 NAME_IN_USE`, `301 NO_EXIT`,
`401 NOT_IN_GROUP`, `402 ALREADY_IN_GROUP`, `404 ITEM_NOT_FOUND`,
`404 ITEM_NOT_IN_INVENTORY`, `404 NPC_NOT_FOUND`, `405 NPC_NOT_HOSTILE`,
`406 NO_QUEST_AVAILABLE`.

Additional implementation error codes:

| Code | Message | When |
|---|---|---|
| 202 | `WHITESPACE_IN_NAME` | `CONNECT` with whitespace in the username |
| 203 | `ALREADY_CONNECTED` | `CONNECT` sent after authentication |
| 204 | `EMPTY_NAME` | `CONNECT` without a username |
| 205 | `NOT_AUTHENTICATED` | Command other than `CONNECT`/`QUIT` before `CONNECT` |
| 206 | `PLAYER_NOT_CONNECTED` | `GROUP INVITE` for an offline/unknown player |
| 207 | `INVALID_NAME` | `CONNECT` containing ASCII control characters |
| 208 | `GROUP_DO_NOT_EXIST` | `GROUP JOIN` for a player who does not lead a group |
| 302 | `ALREADY_IN_ROOM` | `MOVE` targeting the current room |
| 403 | `NOT_INVITED` | `GROUP JOIN` without a pending invitation |
| 404 | `MACHINE_NOT_FOUND` | `TRAIN` with a machine absent from the current room |
| 407 | `NOT_IN_COMBAT` | `DEFEND` or `FLEE` outside an active fight |
| 408 | `ITEM_NOT_USABLE` | `USE` on an item without `CONSUMABLE` or `BOOSTER` type |
| 409 | `NOT_ENOUGH_ENERGY` | `TRAIN` with less HP than the machine's energy cost |
| 410 | `CANNOT_REST_HERE` | `REST` in a room without `rest` |
| 411 | `IN_COMBAT` | `TRAIN` or `REST` while in combat |
| 500 | `UNKNOWN_COMMAND` | Unknown command, bad arity, >1024-byte line, invalid UTF-8, or control chars in chat |
| 902 | `INTERNAL_ERROR` | Uncaught server exception while handling a command (9xx system error, RFC 7.3); server keeps running |

### Group Management

- `GROUP CREATE` takes no argument, generates a unique ID (`group1`, `group2`,
  …), and makes the creator leader.
- Any member may `GROUP INVITE <username>`; the target receives
  `EVT GROUP INVITE <leader>` with the leader's name for `GROUP JOIN <leader>`.
- Invitations are consumed on join; players belong to at most one group.
- If the leader leaves or disconnects, leadership transfers to another member;
  empty groups are deleted.

## Combat System

Implemented per RFC 6.1.1 and Subject V.1, with identical base numbers between
the server and the GUI fight mini-game.

### Commands

| Command | Effect |
|---|---|
| `ATTACK <npc>` | Starts a fight (or plays a round): player strikes first, then the enemy counter-attacks if still alive |
| `DEFEND` | Player takes **half** counter-attack damage and primes a **riposte** (`×1.5` damage on the next `ATTACK`) |
| `FLEE` | Ends the fight, taking one parting counter-attack at **half** damage |

`DEFEND` and `FLEE` take no argument and return `ERR 407 NOT_IN_COMBAT` outside
a fight. Moving to another room (`MOVE`) also ends an active fight.

### Turn-Based Mechanics and Initiative Order

Each command resolves one full turn. The **player always has initiative**: the
player's strike is resolved before the enemy's counter-attack, so a lethal hit
never triggers a counter-attack. There is no turn timer, which fits a
line-based TCP protocol and makes `DEFEND` a deliberate tactical choice.

### Damage Formulas

| Action | Formula |
|---|---|
| Player `ATTACK` | `35 + bonus_damage` (`× 3 / 2` integer division after `DEFEND`) |
| Enemy counter-attack (after `ATTACK`) | `stats.damage` |
| Enemy counter-attack (after `DEFEND` or `FLEE`) | `stats.damage / 2` (integer division) |

`bonus_damage` starts at `0` and is raised by using a `BOOSTER` item via
`USE <item>` (for example `Testo` sets `bonus_damage` to `25`; boosters do not
stack). There are no random critical hits so combat outcomes remain deterministic
and easy to verify.

### Health, Enemies, and Respawn

Players start at **100 HP** (HP doubles as gym energy). Enemy NPCs scale in HP,
damage, and XP reward (equal to their max HP):

| Enemy (`id`) | Room | Max HP | Damage | XP Reward |
|---|---|---|---|---|
| Cardio Queen (`cardio_queen`) | `cardio` | 60 | 10 | 60 XP |
| Iron Challenger (`sparring_partner`) | `muscu` | 100 | 15 | 100 XP |
| Pool Shark (`pool_shark`) | `pool` | 140 | 20 | 140 XP |

Attacking a non-enemy NPC returns `ERR 405 NPC_NOT_HOSTILE`. Each player fights
an independent instance of the enemy (`Client::fight`) so another player cannot
steal a kill.

**Replies and status values.** `ATTACK`, `DEFEND`, and `FLEE` reply:

```text
OK {"attacker_hp":63,"target_hp":13,"damage":52,"damage_taken":15,"status":"combat"}
```

- `combat`: both combatants remain standing.
- `victory`: enemy HP reached 0; player receives `stats.hp` XP and matching `ATTACK` quests advance.
- `fled`: player fled the fight.
- `defeat`: player HP reached 0; player immediately **respawns in `reception`**
  (a safe room with no enemies) at **half max HP**. The reply adds
  `"respawn":"reception","respawn_hp":<hp>` and broadcasts `EVT ROOM PRESENCE LEAVE/ENTER`
  to both rooms.

**Status, leveling, and broadcasts.** `STATUS` returns
`{"hp":85,"max_hp":100,"status":"combat","level":1,"xp":0,"xp_next":100,"target":"sparring_partner","target_hp":65}`
during a fight (or `"status":"healthy"` outside combat). Reaching
`level × 100` XP increases `level` by 1 and raises `max_hp` by 10 (XP resets to
0 for the new level). Every combat round is logged (`combat_round`) and
broadcast to other players in the room as:

```text
EVT ROOM COMBAT <username> <npc-id> <status> damage=<damage> target_hp=<hp>
```

**Status effects:** `DEFEND` applies a one-round `riposte` buff (`×1.5` next
`ATTACK`), and `USE <booster>` sets a persistent `bonus_damage` buff for the
session.

## Quest System

Implemented per RFC 6.1.2 and Subject V.1. All seven quests are defined in
`data/world.json`:

| Quest ID | Giver (Room) | Objective | Reward |
|---|---|---|---|
| `register_gym` | Receptionist (`reception`) | `TALK` to `receptionist` | 25 XP |
| `protein_up` | Receptionist (`reception`) | `BUY` from `coach_shop` | 30 XP |
| `use_bench` | Receptionist (`reception`) | `TRAIN` on `bench` (`muscu`) | 10 XP |
| `use_press` | Receptionist (`reception`) | `TRAIN` on `press` (`muscu`) | 10 XP |
| `use_treadmill` | Receptionist (`reception`) | `TRAIN` on `treadmill` (`cardio`) | 10 XP |
| `take_shower` | Receptionist (`reception`) | `REST` in `locker_room` | 40 XP |
| `heavy_weight` | Marco partner (`parking`) | Defeat (`ATTACK`) `sparring_partner` (`muscu`) | 100 XP |

- **Dependencies and acceptance:** An NPC's quests form an ordered chain.
  `QUEST <npc>` shows the player's current unfinished quest from that NPC
  (`"status":"active"`), or accepts and returns the next quest in the chain
  (`"status":"available"`, or `"completed"` if already satisfied by held items).
  When no quests remain, it returns `ERR 406 NO_QUEST_AVAILABLE`.
- **Progression and validation:** Matching successful actions (`TALK`, `TAKE`,
  `ATTACK` victory, `BUY`, `TRAIN`, `REST`) increment `progress` toward `count`
  (default `1`). Actions generally count only after accepting the quest, with
  one safeguard: when a `TAKE` or `BUY` quest starts, matching items already in
  the player's inventory count immediately so early purchases cannot soft-lock a
  quest. `QUESTS` lists all accepted quests with `"progress":"a/b"` for active
  ones.
- **Automatic completion and rewards:** Reaching the goal automatically marks
  the quest completed, awards `reward_xp` (XP-only rewards avoid breaking item
  uniqueness), logs `quest_completed`, and automatically starts the giver's next
  quest in the chain. No `COMPLETE_QUEST` or `ABANDON_QUEST` commands are needed
  because quests cannot fail.

## World Design

The gym world (`data/world.json`) contains **9 interconnected rooms** forming a
7-room full circuit plus **2 optional branches** (`massage` and `parking`),
**6 NPCs** across **3 distinct roles**, **8 unique item instances** (4 placed in
rooms + 4 in vendor stock), and **7 quests**. Players spawn and respawn in
`reception`.

### World Map

```text
[massage] <--west/east--> [sauna] <--east/west--> [climbing] <--east/west--> [pool]
                             ^                                                  ^
                         south/north                                        west/east
                             v                                                  v
                          [cardio] <--west/east--> [muscu] <--west/east--> [locker_room]
                                                      ^                         ^
                                                  west/east                 east/west
                                                      v                         v
                                                 [reception] -------------------+
                                                      ^
                                                 south/north
                                                      v
                                                  [parking]
```

*(Full loop: `reception` → `locker_room` → `pool` → `climbing` → `sauna` → `cardio` → `muscu` → `reception`; optional branches: `massage` off `sauna`, `parking` off `reception`.)*

### Rooms, NPCs, and Item Distribution

| Room ID | Exits | NPCs | Starting Items | Machines / Rest |
|---|---|---|---|---|
| `reception` | `west: locker_room`, `east: muscu`, `south: parking` | `receptionist` (`quest_giver`), `coach_shop` (`merchant`) | — *(vendor stock: `shop_whey`, `shop_creatine`, `shop_testo`, `shop_supplements`)* | — |
| `locker_room` | `east: reception`, `west: pool` | — | `whey` | `rest: 30` |
| `pool` | `east: locker_room`, `west: climbing` | `pool_shark` (`enemy`, 140 HP) | — | — |
| `climbing` | `east: pool`, `west: sauna` | — | `supplements` | — |
| `sauna` | `east: climbing`, `south: cardio`, `west: massage` | — | — | — |
| `massage` | `east: sauna` *(optional branch)* | — | — | — |
| `cardio` | `north: sauna`, `west: muscu` | `cardio_queen` (`enemy`, 60 HP) | `creatine` | `treadmill` (25 HP → 50 XP) |
| `muscu` | `west: reception`, `east: cardio` | `sparring_partner` (`enemy`, 100 HP) | `testo` | `bench`, `press` (25 HP → 50 XP) |
| `parking` | `north: reception` *(optional branch)* | `partner` (`quest_giver`) | — | — |

| Item Kind | Room Instance | Vendor Stock Instance | Display Name | Type & Effect (`USE`) |
|---|---|---|---|---|
| Whey | `whey` (`locker_room`) | `shop_whey` (`coach_shop`) | `Whey Protein` | `CONSUMABLE` (+25 HP) |
| Creatine | `creatine` (`cardio`) | `shop_creatine` (`coach_shop`) | `Creatine` | `CONSUMABLE` (+15 HP) |
| Supplements | `supplements` (`climbing`) | `shop_supplements` (`coach_shop`) | `Supplements` | `CONSUMABLE` (+20 HP) |
| Testo | `testo` (`muscu`) | `shop_testo` (`coach_shop`) | `Testo` | `BOOSTER` (+25 damage) |

### Startup Validation (`src/network/world_check.cpp`)

Before opening its listening socket, the server validates all of `data/world.json`
and exits with status `1` if any error is found (logging every issue as
`world_invalid` with its JSON path, e.g. `rooms.pool.exits.west`):

- Valid JSON and expected types for all fields used by the server
- Presence of the `reception` start/respawn room
- All room exits point to existing rooms
- All room NPCs, room items, and vendor `stock` items exist, and every item
  appears in at most one location (uniqueness)
- Every `enemy` NPC defines `stats.hp >= 1` and `stats.damage >= 0`
- Valid `machines`, `rest`, item `type`/`value`, and quest references (unique
  IDs, valid types, placed givers, reachable targets, `reward_xp >= 0`, `count >= 1`)

## Server Logging

The server logs simultaneously to:

- **`logfile`** (appended in the working directory): one compact JSON object per
  line for machine parsing (`jq`, `grep`).
- **Terminal**: human-readable entries (colored on TTY); `DEBUG` and `INFO` go
  to **`stdout`**, while `WARNING`, `ERROR`, and `CRITICAL` go to **`stderr`**.

### Format

Every JSON log line starts with `ts` (local ISO 8601 with milliseconds and UTC
offset), `level` (`DEBUG`, `INFO`, `WARNING`, `ERROR`, `CRITICAL`), and `event`:

```json
{"ts":"2026-12-10T14:15:02.418+01:00","level":"INFO","event":"item_taken","item":"testo","player":"alice","room":"muscu"}
```

Player-supplied text is JSON-escaped (preventing log injection), and invalid
UTF-8 lines are never written verbatim (only their byte count is logged).

### Event Types

**Connections and protocol traffic:**

| `event` | Level | Key Fields | When |
|---|---|---|---|
| `world_loaded` | INFO | `file`, `rooms`, `npcs`, `items`, `quests` | Startup validation succeeded |
| `world_invalid` | ERROR | `file`, `where`, `problem` | Startup validation error (server exits) |
| `server_started` | INFO | `port` | Server starts listening |
| `client_connected` | INFO | `fd`, `ip` | TCP connection accepted |
| `client_disconnected` | INFO | `fd`, `ip`, `player`, `room`, `items_dropped` | Connection closed (QUIT or drop) |
| `command` | INFO | `fd`, `ip`, `player`, `command`, `args` | Every valid command received |
| `command_rejected` | WARNING | `fd`, `ip`, `player`, `reason`, `command` or `bytes` | Rejected with `ERR 500` (`unknown_command`, `invalid_utf8`, `line_too_long`) |
| `command_failed` | ERROR | `fd`, `ip`, `player`, `command`, `args`, `error` | Command threw; answered `ERR 902` |
| `response` | INFO (`ERROR` for 9xx) | `fd`, `ip`, `player`, `reply`, `error_code` | Every server reply sent |
| `event_sent` | INFO | `text`, `recipients` | Every broadcast `EVT` line |

**World state changes** (all include `player` and current `room`):

| `event` | Fields |
|---|---|
| `player_moved` | `from` |
| `item_taken`, `item_dropped` | `item` |
| `item_used` | `item`, `hp`, `bonus_damage` |
| `item_bought` | `item`, `npc` |
| `machine_used` | `machine`, `hp` |
| `player_rested` | `hp` |
| `npc_talk` | `npc` |
| `combat_round` | `npc`, `status`, `damage`, `damage_taken`, `player_hp`, `npc_hp` (+ `respawn`, `respawn_hp` on defeat) |
| `quest_accepted` | `quest`, `npc` |
| `quest_progress` | `quest`, `progress`, `goal` |
| `quest_completed` | `quest`, `reward_xp` |
| `group_created`, `group_joined`, `group_left` | `group` |

### Abuse Detection and Monitoring

Two abuse patterns are monitored and logged at `WARNING` (once per window so a
flood cannot spam the log; commands are logged, not dropped):

| `event` | Threshold | Fields |
|---|---|---|
| `abuse_command_flood` | > 20 lines from one client in 1 second | `fd`, `ip`, `player`, `limit`, `window_s` |
| `abuse_rapid_connections` | > 10 connections from one IP in 60 seconds | `ip`, `limit`, `window_s` |

Normal gameplay stays well below these limits (even a single GUI action sends at
most 6 commands including refreshes). Useful monitoring commands:

```sh
tail -f logfile | jq -c 'select(.level != "INFO")'
jq -c 'select(.event | startswith("abuse_"))' logfile
jq -r 'select(.event == "command") | .player // "(before CONNECT)"' logfile | sort | uniq -c
jq -c 'select(.event == "combat_round" or (.event | startswith("quest_")))' logfile
```

Each entry is a single small flushed write (~150–300 bytes), keeping logging
overhead negligible at MUD traffic rates while making `tail -f` live.

## Group Contributions

| Member (42 login) | Responsibilities & Contributions |
|---|---|
| **Kheldin Acherchour (`kacherch`)** | TCP server core (`poll()` loop, framing, UTF-8/control-char safety), all RFC 42TAP commands and events, group system, server combat & quest engines, structured JSON logging & abuse detection, startup world validator (`world_check.cpp`), CLI client polish, GUI-to-server integration & canvas scaling, `Makefile` build/lint/format pipeline, protocol documentation |
| **Antoine Rogard (`anrogard`)** | Raylib GUI client architecture (`GameApp`, `WorldController`, `MiniGames`, `HudRenderer`, `ChatBox`, `Inventory`, `QuestLog`, `AssetManager`, custom JSON parser), pixel-art gym assets and room hitboxes, `Player` stats class, initial CLI extraction, gym world design (`data/world.json`) |

## Testing

All tests use `cli.out`, `gui.out`, `nc`, and standard POSIX shell tools (no
Python). Start the server in Terminal 1:

```sh
make run-server
```

### 1. Multiplayer Presence, Movement, Chat, and Groups

Open **Terminal 2** (`./cli.out`) and **Terminal 3** (`./cli.out`):

```text
# Terminal 2 (alice)                     # Terminal 3 (bob)
CONNECT alice                            CONNECT alice
# -> OK connected                        # -> ERR 201 NAME_IN_USE
                                         CONNECT bob
# <- EVT ROOM PRESENCE ENTER bob         # -> OK connected
# <- EVT STATS players=2                 # <- EVT STATS players=2
WHO                                      LOOK
# -> OK players=2                        # -> OK {"room":{"id":"reception",...},"players":["alice","bob"],...}
CHAT GLOBAL Hello everyone               # <- EVT GLOBAL CHAT alice Hello everyone
GROUP CREATE                             # -> OK group=group1
GROUP INVITE bob                         # <- EVT GROUP INVITE alice
                                         GROUP JOIN alice
# <- EVT GROUP JOIN bob                  # -> OK group=group1
CHAT GROUP Ready to train?               # <- EVT GROUP CHAT alice Ready to train?
MOVE east                                # <- EVT ROOM PRESENCE LEAVE alice
# -> OK room=muscu
GROUP LEAVE                              # <- EVT GROUP LEAVE alice
```

### 2. Dynamic Unique Items and Disconnect Cleanup

```text
# Terminal 2 (alice, in muscu)           # Terminal 3 (bob, moves east to muscu)
TAKE Testo                               MOVE east
# -> OK taken=testo                      LOOK        # items: [] (no duplication)
INVENTORY                                TAKE testo  # -> ERR 404 ITEM_NOT_FOUND
# -> OK ["testo"]
DROP testo                               LOOK        # items: ["testo"]
# -> OK dropped=testo
TAKE testo
QUIT                                     # <- EVT ROOM PRESENCE LEAVE alice
                                         LOOK        # items: ["testo"] (returned on disconnect)
```

### 3. Combat System (`ATTACK`, `DEFEND`, `FLEE`, Defeat & Respawn)

```text
# In muscu:
ATTACK Iron Challenger    # -> OK {"attacker_hp":85,"target_hp":65,"damage":35,"damage_taken":15,"status":"combat"}
STATUS                    # -> OK {"hp":85,"max_hp":100,"status":"combat","level":1,"xp":0,"xp_next":100,"target":"sparring_partner","target_hp":65}
DEFEND                    # -> OK {"attacker_hp":78,"target_hp":65,"damage":0,"damage_taken":7,"status":"combat"}
ATTACK sparring_partner   # -> riposte x1.5: damage=52, target_hp=13
FLEE                      # -> OK {"attacker_hp":56,"target_hp":13,"damage":0,"damage_taken":7,"status":"fled"}
DEFEND                    # -> ERR 407 NOT_IN_COMBAT
# Another player in muscu observes: EVT ROOM COMBAT <user> sparring_partner ...
# To test defeat & respawn: keep using DEFEND against pool_shark in pool until attacker_hp hits 0
# -> status:"defeat", respawn:"reception", respawn_hp:50
```

### 4. Quest Chain

```text
# In reception:
QUEST receptionist        # -> OK {"quest_id":"register_gym",...,"status":"available"}
TALK receptionist         # completes register_gym (+25 XP) and starts protein_up
BUY Whey Protein          # completes protein_up (+30 XP) and starts use_bench
MOVE east                 # -> muscu
TRAIN bench               # completes use_bench (+10 XP) and starts use_press
TRAIN press               # completes use_press (+10 XP) and starts use_treadmill
USE Whey Protein          # restores 25 HP
MOVE east                 # -> cardio
TRAIN treadmill           # completes use_treadmill (+10 XP) and starts take_shower
MOVE north                # -> sauna -> climbing -> pool -> locker_room
REST                      # completes take_shower (+40 XP)
QUESTS                    # verifies completed quests and progress
```

### 5. Protocol Safety, Memory, and Lint Checks

```sh
# Fragmented & coalesced commands via nc:
printf 'CONNECT carol\nLOOK\nWHO\nQUIT\n' | nc 127.0.0.1 8080

# Invalid UTF-8 (rejected with ERR 500, logged as command_rejected):
printf 'CONNECT \377\nQUIT\n' | nc 127.0.0.1 8080

# Static analysis & formatting:
make lint

# Leak and file-descriptor check (stop with Ctrl+C after running clients):
make run-server-valgrind
```

### 6. GUI Verification

Run `./gui.out 127.0.0.1 8080 alice` alongside a second `./cli.out` or
`./gui.out 127.0.0.1 8080 bob` session and verify real-time player sprites,
room/server counters, chat tabs (`Global`/`Room`/`Group`/`Logs`), full circuit
walk (`reception` → `locker_room` → `pool` → `climbing` → `sauna` → `cardio` →
`muscu` → `reception`, plus `massage` and `parking`), inventory `TAKE`/`DROP`/`USE`,
NPC `TALK`/`QUEST`, and combat `ATTACK`/`DEFEND`/`FLEE`.

## Resources

### Technical References

- **RFC 42TAP (`protocol-rfc.html`)** — The Answer Protocol specification
- **RFC 2119** — Key words for use in RFCs to Indicate Requirement Levels
- **RFC 3629** — UTF-8, a transformation format of ISO 10646
- **POSIX `poll(2)`, `socket(2)`, `recv(2)`, `send(2)`** — Linux `man-pages` and
  [Beej's Guide to Network Programming](https://beej.us/guide/bgnet/)
- **[nlohmann/json](https://github.com/nlohmann/json)** — JSON for Modern C++
- **[raylib](https://www.raylib.com/cheatsheet/cheatsheet.html)** — C graphics library used for the GUI
- **LLVM `clang-format` & `clang-tidy`** — Code formatting and static analysis

### AI Usage

AI coding assistants were used as a productivity and review tool alongside team
implementation and manual testing, in accordance with Chapter I of the subject:

- **Compliance auditing & debugging:** Checking protocol edge cases (UTF-8
  validation, TCP framing/fragmentation, error codes, RFC vs Subject V.5
  discrepancies), identifying GUI/server mismatches (door transitions,
  foreign-server room/item handling, chat tab sync), and verifying Valgrind/lint
  cleanliness.
- **Refactoring & integration support:** Assisting with `world_check.cpp` startup
  validation, structured JSON logging (`logger.cpp`), combat extensions
  (`DEFEND`/`FLEE`/respawn), wiring the existing raylib GUI (`game_app.cpp`,
  `mini_games.cpp`, `world_controller.cpp`) to the server protocol, and
  configuring `.clang-tidy` / `Makefile` lint targets.
- **Documentation:** Structuring and updating sections of `README.md` to match
  the codebase and Chapter VI requirements.
- **Assets:** Initial generation/iteration of pixel-art gym backgrounds and
  sprites for the GUI.

All AI-assisted code was reviewed, tested live across server, CLI, and GUI
sessions, linted with `make lint`, and understood by the team before merging.

## Limitations

- World state is kept in memory only: restarting the server resets the world,
  and disconnecting resets a player's XP, level, quests, and active combat state
  (carried items are dropped in the player's room).
- The server listens on TCP port `8080` (not configurable via CLI flags yet).
- Broadcast writes use `MSG_DONTWAIT | MSG_NOSIGNAL` without a per-client
  `POLLOUT` output queue, so an extremely slow client whose kernel send buffer
  fills could miss part of a broadcast.
