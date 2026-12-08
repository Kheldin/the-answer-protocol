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
make server.out          # or: make (builds all three)
./server.out             # listens on port 8080
./cli.out [IP PORT]      # defaults: 127.0.0.1 8080
./gui.out [IP [PORT [USERNAME]]]
```

If nlohmann/json is not installed system-wide, point the Makefile at it:
`make NLOHMANN_DIR=/path/to/nlohmann-json`. By default it looks in
`$HOME/.brew/opt/nlohmann-json`.

Run the server **from the repository root**: it reads `data/world.json`
relative to the current directory. It writes its log to `logfile`.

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
| `rooms.<id>` | `name`, `description`, `exits` (direction → room id), `npcs`, starting `items` |
| `npcs.<id>` | `name`, `role` (`enemy`, `quest_giver`, `merchant`), `dialogue` (lines joined into one reply), `stats.hp`, `stats.damage` |
| `items.<id>` | `name` (players can use it instead of the id) |
| `quests[]` | `id`, `description`, `type`, `target`, `giver`, `reward_xp`, optional `count` |

Players start in `reception`.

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
| 500 | `UNKNOWN_COMMAND` | Unknown command, missing or extra argument, line too long, or not valid UTF-8 |
| 902 | `DATA_LOAD_FAILED` | `data/world.json` could not be loaded (9xx: system errors, RFC 7.3) |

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

The numbers are the same as in the GUI fight mini-game, so both behave alike
once the GUI uses the server.

**Turn-based mechanics.** One `ATTACK <npc>` is one round: the player hits,
then the NPC hits back if it is still standing. There is no timer: the player
plays each round at their own pace, which fits a text protocol where every
command gets one reply.

**Damage calculation.**

- Player damage: `35 + bonus_damage`. `bonus_damage` is meant for boosters
  (such as Testo). It stays at 0 on the server for now, since no command uses
  items yet.
- NPC damage: its `stats.damage` from `world.json` (15 for the Iron
  Challenger).
- No defense and no critical hits: the result of a round is predictable,
  which keeps the reply (`attacker_hp`, `target_hp`, `damage`) easy to follow.

**Health.** A player's HP is their energy (100 at level 1). The items already
describe themselves as restoring "HP / Energy", so a separate value would
only duplicate it.

**Combat states.** The `status` field of the `ATTACK` reply is:

| Status | Meaning |
|---|---|
| `combat` | Both are still standing; the fight goes on |
| `victory` | The NPC reached 0 HP: the player gains 100 XP |
| `defeat` | The player reached 0 HP |

- A fight starts with the first `ATTACK` on an NPC, which then has its full
  `stats.hp`.
- Each player fights their own copy of the NPC: two players attacking the
  Iron Challenger do not share its HP. This avoids one player stealing
  another's victory.
- Leaving the room ends the fight, which works as fleeing. Attacking another
  NPC also starts a new fight.
- On defeat, the player gets back to full energy. The server has no way to
  heal yet (no command uses items), so a player left at 0 would be stuck.
  `STATUS` therefore reports `healthy`; `ko` is reserved for 0 HP.

**Who can be attacked.** Only NPCs with the role `enemy`. Others reply
`ERR 405 NPC_NOT_HOSTILE`.

**Experience.** Reaching `level × 100` XP gives a level, which raises the
maximum energy by 10 (current energy is not refilled).

**Additional commands and status effects.** None. `MOVE` already lets a
player flee. Boosters (`bonus_damage`) are the planned lasting effect, once
items can be used.

## Quest system (RFC 6.1.2)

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
accepting the quest count, so a quest always comes from its giver first.
Progress is shown by `QUESTS` as `"progress":"0/1"`.

**Completion.** Automatic: once the goal is reached, the quest is marked
completed and its reward is given. There is no command to turn a quest in,
which avoids a trip back to the giver for every objective.

**Rewards.** Experience only (`reward_xp`), so rewards do not interfere with
unique items. The `reward` field of the `QUEST` reply reads `"25 XP"`.

**Additional commands.** None: no `ABANDON_QUEST` is needed while quests
cannot fail.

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
