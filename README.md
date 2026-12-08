*This project has been created as part of the 42 curriculum by kacherch, arogard.*

# The Answer Protocol (TAP)

## Description

TAP is a small multiplayer text adventure (a MUD) set in a gym. Players walk
from room to room, pick up items, talk to NPCs, take quests, fight sparring
partners and chat, all at the same time in one shared world.

Everything goes through **The Answer Protocol**, a line-based TCP protocol
described in [`protocol-rfc.html`](protocol-rfc.html) (RFC 42TAP). The
project has three programs:

| Program | Role |
|---|---|
| `server.out` | The TAP server: holds the world and every player's state |
| `cli.out` | A terminal client: sends what you type, prints what arrives |
| `gui.out` | A graphical client (raylib): the same game, with a map and buttons |

Both clients only send RFC commands and only read RFC replies and events, so
they can be used with another group's server, and any TCP tool (`nc`) can
play too.

## Instructions

Requirements: `clang++` with `libc++` and C++23,
[nlohmann/json](https://github.com/nlohmann/json) for the server, and
[raylib](https://www.raylib.com/) for the GUI.

```sh
make install         # nlohmann-json and raylib, with Homebrew
make                 # builds server.out, cli.out and gui.out
make run-server      # terminal 1: the server, on port 8080
make run-client      # terminal 2: the CLI client
make run-client-gui  # terminal 3: the GUI client
```

Run every program **from the repository root**: the server and the GUI read
`data/world.json` and the GUI its images from there. See
[Building and Running](#building-and-running) for every target and option.

## Resources

- [RFC 42TAP](protocol-rfc.html): the protocol, given with the subject.
- `poll(2)`, `socket(7)`, `tcp(7)`, `send(2)`, `recv(2)`: Linux manual pages.
- Beej's Guide to Network Programming: <https://beej.us/guide/bgnet/>.
- RFC 3629, UTF-8: <https://www.rfc-editor.org/rfc/rfc3629> (input
  validation).
- RFC 5234, ABNF: <https://www.rfc-editor.org/rfc/rfc5234> (to read the
  RFC's grammar).
- nlohmann/json documentation: <https://json.nlohmann.me/>.
- raylib cheatsheet: <https://www.raylib.com/cheatsheet/cheatsheet.html>.
- cppreference: <https://en.cppreference.com/> (`std::format`, `<chrono>`,
  ranges).
- clang-format and clang-tidy documentation: <https://clang.llvm.org/docs/>.

### Use of AI

We used Claude (Anthropic) as a coding assistant, mostly in the last part of
the project. It was asked to:

- write the server's combat system (`ATTACK`, `DEFEND`, `FLEE`, respawn), its
  structured logging and abuse detection, and the world check at startup;
- rewrite the CLI client and connect the GUI to the server (the GUI's game
  logic, which ran locally, now goes through RFC commands);
- fix the GUI's collisions on large screens (drawing at a fixed 1920x1080
  size and scaling the image);
- add the `install`, `lint` and `format` Makefile targets;
- write a report of what was missing to comply with the subject, and parts of
  this README.

We reviewed and tested what it produced (with `nc`, the CLI and the GUI), and
changed it where it did not fit. The design choices described below are ours
to defend.

## Architecture

**Single thread, `poll()`.** The server runs one thread and one loop
(`Server::run`): `poll()` waits on the listening socket and on every client
socket at once, then the server handles whichever is ready. With one thread
there is no lock and no race: commands run one after the other, in the order
they arrive.

We chose `poll()` over `epoll()` because `poll()` is POSIX (`epoll()` exists
only on Linux) and because looping over a few dozen sockets on each wake-up
costs nothing noticeable. `epoll()` only pays off with thousands of
connections. A thread per client would need locks around the whole world
state, for no gain at this scale.

**Reading commands.** Each client has a receive buffer. Complete lines are
handled one by one; an incomplete line waits for the rest, so commands split
across packets, or several sent in one packet, both work. Before a line
reaches a command, `process_msg` checks its length, that it is valid UTF-8,
and that the command exists.

**Dispatcher.** One function, `dispatch_command`, routes each command to its
handler (`look`, `move`, `attack`...). It also refuses every command but
`CONNECT` and `QUIT` before login. Handlers only contain game logic; parsing,
checks and errors common to all commands stay in one place. The dispatch is
wrapped in a `try`/`catch`: a bug in one command answers that command with
`ERR 902 INTERNAL_ERROR` and is logged, instead of stopping the server for
every player.

**Replies and events.** Each command gets exactly one reply line, sent to its
client (`send_msg`). Events go to the other players concerned through
`broadcast(event, filter)`, where the filter picks the recipients (same room,
same group, everyone).

**State.** `data/world.json` is loaded and checked once, at startup. It is
never modified: what changes during a game (items in rooms, inventories,
fights, quests, groups) is kept in memory, in `Server` (rooms, groups) and in
each `Client` (player, fight, quests).

**Disconnections.** When a client leaves (`QUIT`, closed socket, error), the
server drops what the player carried in their room, removes them from their
group, deletes their state, and only then tells the others
(`EVT ROOM PRESENCE LEAVE`, `EVT STATS`), as the subject requires.

**Files.**

| File | Content |
|---|---|
| `src/network/server.cpp` | The `poll()` loop, connections, reading lines, `broadcast` |
| `src/network/server_commands.cpp` | The dispatcher, the world check and the game commands |
| `src/network/group_commands.cpp` | `GROUP` commands and `send_msg` |
| `src/player.cpp` | A player's HP, XP and level |
| `src/utils/logger.cpp` | Structured logging |
| `src/cli/` | The CLI client; `Cli` is also the GUI's connection |
| `src/gui/` | The GUI client (see [GUI client](#gui-client)) |

**Clients.** Both clients have a listener thread that reads the socket while
the main thread reads the keyboard (CLI) or draws the game (GUI), so events
show up at once even while the player types or does nothing.

## Protocol Implementation

All commands of the RFC are implemented: `CONNECT`, `LOOK`, `MOVE`, `QUIT`,
`CHAT`, `WHO`, `GROUP CREATE/INVITE/JOIN/LEAVE`, `TAKE`, `DROP`, `INVENTORY`,
`TALK`, `ATTACK`, `STATUS`, `QUEST`, `QUESTS`, and every event of section 6.2.

**RFC formats over the subject's examples.** The subject's example
interactions (V.5) show JSON replies for two commands, but the subject also
asks for strict RFC compliance. We follow the RFC:

| Command | Our reply (RFC) | Subject example (not used) |
|---|---|---|
| `WHO` | `OK players=3` | `OK {"room": [...], "server": 3}` |
| `TALK` | `OK <dialogue>` | `OK {"npc": "...", "dialogue": "..."}` |

Following the RFC keeps our clients compatible with other groups' servers.
The GUI gets the players of the room from `LOOK` and from the presence
events, and the NPC's name from the command it sent.

**Choices where the RFC leaves room:**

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
  them: the sender of `CHAT` gets `OK` (clients show their own messages).
  Players who have not sent `CONNECT` receive no events.
- **Input safety** (RFC section 9.2). A line ending in `\r\n` is accepted. A
  line longer than 1023 bytes is rejected with a single `ERR 500` and the rest
  of it is ignored. A line that is not valid UTF-8 is rejected with `ERR 500`,
  so invalid bytes are never sent to other players. Chat messages and player
  names containing control characters are rejected too, since they would be
  sent to other players' terminals.
- **Text replies stay on one line.** `TALK` replaces line breaks found in
  `dialogue` with spaces. JSON replies are always single-line.
- **Extensions.** The RFC leaves combat to implementers (section 6.1.1) and
  suggests extra commands; we added:
  - the commands `DEFEND` and `FLEE` and the event `EVT ROOM COMBAT` (see
    [Combat System](#combat-system));
  - the fields `damage_taken`, `respawn` and `respawn_hp` in combat replies;
  - in `STATUS`: `target` and `target_hp` during a fight, and `level`, `xp`
    and `xp_next` (XP needed for the next level), which the GUI shows.

  Clients that do not know these extra fields can ignore them: all RFC fields
  are still there.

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
| 500 | `UNKNOWN_COMMAND` | Unknown command, missing or extra argument, line too long, or not valid UTF-8 |
| 902 | `INTERNAL_ERROR` | A command failed because of a bug in the server (9xx: system errors, RFC 7.3) |

### Groups

- `GROUP CREATE` takes no argument: the server picks the id (`group1`,
  `group2`, …) and the creator becomes the leader.
- Any member can invite. The invited player receives
  `EVT GROUP INVITE <leader>`, the name to give to `GROUP JOIN`.
- `GROUP JOIN <leader>` requires an invitation to that group; the invitation
  is used up on joining. A player belongs to at most one group.
- When the leader leaves, another member becomes leader. An empty group is
  deleted.

### CLI client

**Interface choice: raw RFC commands** (subject V.3, choice 1). The CLI sends
each line exactly as typed and prints every line it receives, as soon as it
arrives (a listener thread reads the socket while the main thread waits for
input). It does not translate or check commands: the server accepts them in
any case and answers errors itself, so the CLI stays small and new commands
need no change in it. Its only local words are `help` (the list of commands)
and `exit` (same as `QUIT`); Ctrl+D quits too.

```
$ ./cli.out
Connected to 127.0.0.1:8080. Type help for the commands.
OK hello proto=1
> connect alice
OK connected
> move west
OK room=locker_room
```

### GUI client

The GUI is a client like the CLI: **the server owns the game**. The GUI only
sends RFC commands and only shows what the replies and events say, so it can
be used with another group's server too.

- **Matching replies.** The server answers each command with one line, in
  order. The GUI keeps the commands it sent in a queue: each `OK`/`ERR` line
  answers the oldest one, which tells how to read it. `EVT` lines are
  handled as they come.
- **Moving.** Walking into a door sends `MOVE <direction>`; the room changes
  when the server answers `OK room=<id>`, then `LOOK` refreshes it. Each
  room's left door leads west and its right door east, as in `world.json`
  (the reception also has a door south, to the parking).
  The walls of each room come from `world.json` (`hitboxes`).
- **What is shown:** the room from `LOOK` (name, description, exits, NPCs,
  items on the floor, the other players), the inventory from `INVENTORY`,
  the quest log from `QUESTS` (and `QUEST` for descriptions), HP, level and XP
  from `STATUS`, and the players in the room and on the server (`LOOK`,
  `EVT ROOM PRESENCE`, `WHO`, `EVT STATS`).
- **After an action,** the GUI asks again for what it may have changed:
  `LOOK` and `INVENTORY` after `TAKE` and `DROP`, `QUESTS` and `STATUS` after
  what can complete a quest.
- **Fights** are played by the server: the fight screen sends `ATTACK`,
  `DEFEND` or `FLEE` and animates the reply. After a defeat, the server moves
  the player to the reception and the GUI follows.
- **Only cosmetic:** the machines (bench, leg press, treadmill) and the
  shower play an animation. The RFC has no command for them, so they change
  nothing on the server.
- **Display names:** the GUI shows the names from `world.json` (`Whey
  Protein`, `Iron Challenger`) and sends ids.

| Control | Action |
|---|---|
| Arrows | Walk; walking into a door moves to the next room (`MOVE`) |
| E | Near someone or something: talk (`TALK`), fight (`ATTACK`), pick up (`TAKE`), use a machine |
| F | While an NPC talks: ask for a quest (`QUEST <npc>`) |
| 1 / 2 / 3 | In a fight: `ATTACK` / `DEFEND` / `FLEE` |
| I | Inventory: select an item, then `DROP` |
| Q | Quest log |
| Enter | Chat: type a message for the current channel; a line starting with `/` is sent as a raw command (`/GROUP INVITE bob`) |
| Tab | Chat channel: Global, Room, Group |
| J | Join the group you were just invited to (`GROUP JOIN`) |
| L | Server log view (commands sent, lines received) and the room's walls |
| Esc | Close / quit |

The room panel (left) has a button for each exit (`MOVE`), item (`TAKE`) and
NPC (`TALK`, `QUEST`, `ATTACK`), and the bar at the top has `LOOK`,
`STATUS`, `QUESTS`, `WHO`, `GROUP` (create or leave) and `QUIT`. The chat
(tabs Global, Room, Group, and Logs for system messages) is separate from
the server log view.

The GUI draws at 1920x1080 and scales the image to the screen, so the room
coordinates and walls are the same on every monitor.

## Combat System

The RFC defines `ATTACK <npc>` and leaves the rules to implementers (section
6.1.1).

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

`bonus_damage` is meant for boosters (such as Testo). It stays at 0 for now,
since the RFC has no command to use an item. There are no critical hits: the
result of a round is predictable, and the reply says exactly what happened.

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
  HP: `{"hp":85,"max_hp":100,"status":"combat","target":"sparring_partner","target_hp":65,...}`.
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
maximum HP by 10 (current HP is not refilled).

**Status effects.** None besides the riposte of `DEFEND`, which lasts one
round.

## Quest System

The RFC defines `QUEST <npc>` and `QUESTS` and leaves the rules to
implementers (section 6.1.2).

**Givers.** Each quest names its giver NPC (`giver` in `world.json`):

| Quest | Giver | Objective | Reward |
|---|---|---|---|
| `register_gym` | Receptionist (reception) | `TALK` to the receptionist | 25 XP |
| `protein_up` | Receptionist (reception) | `TAKE` the whey | 30 XP |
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

**Progression.** A quest has a `type` (`TALK`, `TAKE` or `ATTACK`) and a
`target` (NPC or item id). Each successful matching action advances it by
one:

- `TALK` to the target NPC;
- `TAKE` of the target item;
- a `victory` against the target NPC.

The goal is 1 unless the quest sets `count`. Only actions done **after**
accepting the quest count, so a quest always comes from its giver first (for
`register_gym`: ask the receptionist for the quest, then talk to them).
Progress is shown by `QUESTS` as `"progress":"0/1"`.

**Completion validation.** The server checks it after every `TALK`, `TAKE`
and victory: once the goal is reached, the quest is marked completed and its
reward is given. There is no command to turn a quest in, which avoids a trip
back to the giver for every objective. `QUESTS` then shows
`"status":"completed"`.

**Rewards.** Experience only (`reward_xp`), so rewards do not interfere with
unique items. The `reward` field of the `QUEST` reply reads `"25 XP"`.

**Additional commands.** None: no `ABANDON_QUEST` is needed while quests
cannot fail.

## World Design

The world is in [`data/world.json`](data/world.json): rooms, NPCs, items,
quests, and the GUI's images and walls. The server checks it at startup
(see below).

**Layout.** Nine rooms. The eight rooms of the gym form a loop: in each room,
the left door leads west and the right door east. Going west from the
reception:

```
reception → locker_room → pool → climbing → sauna → massage → cardio → muscu → (reception)
    ↓
 parking
```

Going east follows the loop the other way. The parking is a dead end south of
the reception. A loop means there are always two ways to a room, and players
meet each other on the way.

| Room | Exits | NPCs | Items |
|---|---|---|---|
| reception (start) | west locker_room, east muscu, south parking | Receptionist, Supplement Vendor | |
| locker_room | east reception, west pool | | Whey Protein |
| pool | east locker_room, west climbing | Pool Shark (enemy) | |
| climbing | east pool, west sauna | | Supplements |
| sauna | east climbing, west massage | | |
| massage | east sauna, west cardio | | |
| cardio | east massage, west muscu | Cardio Queen (enemy) | Creatine |
| muscu | east cardio, west reception | Iron Challenger (enemy) | Testo |
| parking | north reception | Marco (quest giver) | |

**NPC roles.** `quest_giver` (receptionist, Marco) give quests; the
`merchant` (Supplement Vendor) only talks, since the RFC has no buying
command; `enemy` NPCs can be fought. The reception, where players start and
respawn, has no enemy. The Iron Challenger is next to it (muscu); the
Cardio Queen and the Pool Shark are two rooms away, in opposite directions.

**Items.** Four items, in four different rooms, each unique: `TAKE` and
`DROP` move them, they are never created or destroyed.

**Checked at startup.** The server refuses to start if `world.json` is not
valid: every exit must lead to an existing room, every NPC and item of a room
must exist (and an item be in one room only), every quest needs a known giver
and a target of its type (an NPC for `TALK`, an item for `TAKE`, an enemy for
`ATTACK`), enemies need integer `stats.hp` and `stats.damage`, and the
starting room `reception` must exist. Each problem is logged as
`world_invalid`:

```
[2026-12-08T15:52:51.102+01:00] CRITICAL world_invalid {"error":"room sauna: exit north leads to unknown room \"attic\""}
Server stopped: data/world.json has 1 error(s), listed above
```

| Key | Used for |
|---|---|
| `rooms.<id>` | `name`, `description`, `exits` (direction → room id), `npcs`, starting `items`; for the GUI: `background`, `hitboxes` (walls) |
| `npcs.<id>` | `name`, `role` (`enemy`, `quest_giver`, `merchant`), `dialogue` (lines joined into one reply), `stats.hp`, `stats.damage` |
| `items.<id>` | `name` (players can use it instead of the id); for the GUI: `texture` |
| `quests[]` | `id`, `description`, `type`, `target`, `giver`, `reward_xp`, optional `count` |
| `assets` | GUI images |

## Server Logging

The server logs to two places:

- **`logfile`** (in the directory the server runs from): one JSON object per
  line, for tools (`jq`, `grep`). The file is appended to, never truncated.
- **The terminal**: the same entries in a readable form,
  `[time] LEVEL event {fields}`, coloured when the output is a terminal. DEBUG and INFO go to **stdout**, WARNING and above to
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

**Server.**

| `event` | Level | Fields | When |
|---|---|---|---|
| `world_loaded` | INFO | `rooms`, `items`, `npcs`, `quests` | `world.json` is valid |
| `world_invalid` | CRITICAL | `error` | A problem in `world.json`; the server does not start |
| `server_started` | INFO | `port` | The server listens |
| `command_failed` | ERROR | `fd`, `command`, `error` | A command threw an exception (answered `ERR 902`) |

**Connections and traffic.**

| `event` | Level | Fields | When |
|---|---|---|---|
| `client_connected` | INFO | `fd`, `ip` | A connection is accepted |
| `client_disconnected` | INFO | `fd`, `ip`, `player`, `room`, `items_dropped` | A connection ends (QUIT, closed socket, error) |
| `command` | INFO | `fd`, `ip`, `player`, `command`, `args` | Every command received, before it runs |
| `command_rejected` | WARNING | `fd`, `ip`, `player`, `reason` (`unknown_command`, `invalid_utf8`, `line_too_long`), `command` or `bytes` | A line answered with `ERR 500` before reaching a command |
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
most six commands at once (on login: `CONNECT`, `LOOK`, `INVENTORY`,
`QUESTS`, `STATUS`, `WHO`). Abuse is only logged, not blocked: the commands are
still answered.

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

## Group Contributions

| Member | Responsibilities |
|---|---|
| kacherch | Server: `poll()` loop, connections, command dispatcher, every command, groups, combat and quest systems, world check, logging. CLI client. Makefile. Connecting the GUI to the server. |
| arogard | GUI client: raylib rendering, rooms, player movement and walls, NPC and item interactions, inventory, quest log, chat, fight and exercise screens, all the art. World design: the gym's rooms, NPCs, items and quests in `world.json`. |

## Building and Running

The build tool is a **Makefile** (C++23, `clang++` with `libc++`).

| Target | Effect |
|---|---|
| `make install` | Installs the dependencies, nlohmann-json and raylib, with Homebrew |
| `make` / `make all` | Builds `server.out`, `cli.out` and `gui.out` (also one by one: `make server.out`) |
| `make run-server` | Builds and starts the server on port 8080 |
| `make run-server-valgrind` | The same under valgrind (memory leaks, file descriptors left open) |
| `make run-client` | Builds and starts the CLI client on `127.0.0.1:8080` |
| `make run-client-gui` | Builds and starts the GUI client on `127.0.0.1:8080` |
| `make lint` | Checks the style (`clang-format`, `.clang-format`: LLVM style) and runs the static analysis (`clang-tidy`, `.clang-tidy`); fails on any finding |
| `make format` | Applies the style to every source file |
| `make clean` / `make fclean` / `make re` | Removes the objects / also the programs / rebuilds everything |

**Dependencies.** If nlohmann-json or raylib is not installed system-wide,
point the Makefile at it: `make NLOHMANN_DIR=/path/to/nlohmann-json
RAYLIB_DIR=/path/to/raylib`. By default it looks in
`$HOME/.brew/opt/nlohmann-json` and `$HOME/.brew/opt/raylib`. When
`libraylib.a` is there, the GUI links it statically: Homebrew's
`libraylib.so` needs a newer glibc than Ubuntu 22.04 has. `make lint` uses
`clang-format` and `clang-tidy` from the `PATH` (or
`make lint CLANG_TIDY=/path/to/clang-tidy`).

**Running each component**, from the repository root:

```sh
./server.out                        # port 8080; log in ./logfile
./cli.out [IP PORT]                 # defaults: 127.0.0.1 8080
./gui.out [IP [PORT [USERNAME]]]    # defaults: 127.0.0.1 8080 Antoine
nc 127.0.0.1 8080                   # any TCP tool works too
```

The GUI opens full screen and logs in with `USERNAME`; to play with two GUIs
on one machine, give them different names.

## Testing

The tests are scenarios to play by hand, with the CLI (or `nc`) in several
terminals and the GUI. Start the server first: `make run-server`. In the
listings, `>` is what you type and the other lines are what you receive.

**1. Connection and errors.**

```
> LOOK
ERR 205 NOT_AUTHENTICATED
> CONNECT alice
OK connected
> CONNECT alice
ERR 203 ALREADY_CONNECTED
> DANCE
ERR 500 UNKNOWN_COMMAND
> MOVE north
ERR 301 NO_EXIT
```

In a second terminal, `CONNECT alice` gives `ERR 201 NAME_IN_USE`.

**2. Multiplayer: presence, chat, counters.** Terminal A: `CONNECT alice`.
Terminal B: `CONNECT bob`; A receives `EVT ROOM PRESENCE ENTER bob` and
`EVT STATS players=2`.

```
B> CHAT GLOBAL hello            A receives: EVT GLOBAL CHAT bob hello
B> MOVE west                    A receives: EVT ROOM PRESENCE LEAVE bob
A> MOVE west                    B receives: EVT ROOM PRESENCE ENTER alice
A> CHAT ROOM hi bob             B receives: EVT ROOM CHAT alice hi bob
A> WHO                          OK players=2
B> QUIT                         A receives: EVT ROOM PRESENCE LEAVE bob, EVT STATS players=1
```

Closing a terminal instead of `QUIT` gives the same events.

**3. Groups.**

```
A> GROUP CREATE                 OK group=group1
A> GROUP INVITE bob             OK          (B receives EVT GROUP INVITE alice)
B> GROUP JOIN alice             OK group=group1   (A receives EVT GROUP JOIN bob)
B> CHAT GROUP ready?            A receives: EVT GROUP CHAT bob ready?
A> GROUP LEAVE                  OK          (B receives EVT GROUP LEAVE alice)
```

**4. Items.** In the locker room: `TAKE whey` gives `OK taken=whey`, then
`LOOK` shows no item and `INVENTORY` gives `OK ["whey"]`. Another player
who tries `TAKE whey` gets `ERR 404 ITEM_NOT_FOUND`: items are unique.
`DROP Whey Protein` (a display name works too) puts it back.

**5. Combat.** From the reception, `MOVE east` to muscu:

```
> DEFEND
ERR 407 NOT_IN_COMBAT
> ATTACK sparring_partner
OK {"attacker_hp":85,"target_hp":65,"damage":35,"damage_taken":15,"status":"combat"}
> DEFEND
OK {"attacker_hp":78,"target_hp":65,"damage":0,"damage_taken":7,"status":"combat"}
> ATTACK sparring_partner
OK {"attacker_hp":63,"target_hp":13,"damage":52,"damage_taken":15,"status":"combat"}
> ATTACK sparring_partner
OK {"attacker_hp":63,"target_hp":0,"damage":35,"damage_taken":0,"status":"victory"}
> STATUS
OK {"hp":63,"max_hp":110,"status":"healthy","level":2,"xp":0,"xp_next":200}
```

The riposte deals 52 (35 × 1.5), and the 100 XP of the victory give level 2.
A second player in muscu receives each round as `EVT ROOM COMBAT ...`. To
test a defeat, fight the Pool Shark (pool, 140 HP) with low HP: the last
reply has `"status":"defeat","respawn":"reception"`, and `LOOK` shows the
reception. `FLEE` ends a fight with `"status":"fled"`. `ATTACK receptionist`
gives `ERR 405 NPC_NOT_HOSTILE`.

**6. Quests.**

```
> QUEST receptionist
OK {"quest_id":"register_gym","description":"Talk to the receptionist to register.","reward":"25 XP","status":"available"}
> QUESTS
OK [{"quest_id":"register_gym","status":"active","progress":"0/1"}]
> TALK receptionist
OK Welcome at the gym ! ...
> QUESTS
OK [{"quest_id":"register_gym","status":"completed"}]
> QUEST receptionist
OK {"quest_id":"protein_up",...,"status":"available"}
```

`STATUS` shows the 25 XP. Then `TAKE whey` in the locker room completes
`protein_up`; asking the receptionist again gives
`ERR 406 NO_QUEST_AVAILABLE`. Marco, in the parking, gives `heavy_weight`,
completed by a victory against the sparring partner.

**7. GUI.** Start two GUIs with different names (`./gui.out 127.0.0.1 8080
alice`, `./gui.out 127.0.0.1 8080 bob`) or one GUI and one CLI. Check that:
walking through a door changes the room only when the server answers (press
L to see each command and reply); the other player appears and disappears in
the room; picking up an item with E removes it from the room and adds it to
the inventory (I), and DROP puts it back for everyone; talking to the
receptionist (E), then asking for a quest (F) fills the quest log (Q); a fight
(E near an enemy, then 1/2/3) gives the same numbers as with the CLI; the
counters (room, server) and the group follow the CLI's actions.

**8. Robustness.** Send a line longer than 1023 bytes, or invalid UTF-8
(`printf 'CONNECT \xff\n' | nc 127.0.0.1 8080`): one `ERR 500`, and the
server goes on. Send many commands at once
(`yes LOOK | head -100 | nc 127.0.0.1 8080`): all are answered, and
`logfile` has one `abuse_command_flood` entry. Change an exit in
`data/world.json` to a room that does not exist (and undo it afterwards):
the server refuses to start and names the problem.

**9. Code.** `make lint` must pass, and `make run-server-valgrind` must show
no leak after clients connect and leave.

## Limitations

- Everything is kept in memory: restarting the server resets the world, and a
  player who disconnects loses their quests, XP and fight state.
- The server listens on port 8080, which is not configurable.
- Replies are sent with `MSG_DONTWAIT`: if a client stops reading and its
  socket buffer fills up, the server drops what does not fit instead of
  blocking the other players. A per-client output queue would fix it; at
  this scale (short lines, a few per second) it does not happen in practice.
- Items cannot be used: the RFC has no command for it, so `bonus_damage`
  stays at 0.
