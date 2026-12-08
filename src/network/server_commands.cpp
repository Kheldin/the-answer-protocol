#include "network/network.hpp"
#include "player.hpp"
#include "utils/logger.hpp"
#include "utils/utils.hpp"
#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>
using nlohmann::json;

// Helpers private to this file (internal linkage)
namespace {

// data/world.json, parsed once on first use (is_discarded() if it failed)
const json &world_data() {
  static const json data = [] {
    std::ifstream file("data/world.json");
    return json::parse(file, nullptr, false);
  }();
  return data;
}

// obj[key] if it is a string, "" otherwise
std::string text_at(const json &obj, const char *key) {
  return obj.is_object() && obj.contains(key) && obj[key].is_string()
             ? obj[key].get<std::string>()
             : "";
}

bool is_string_list(const json &value) {
  return value.is_array() && std::ranges::all_of(value, [](const json &entry) {
           return entry.is_string();
         });
}

// Every problem in the world data, as readable messages: wrong types the
// commands rely on, and references to things that do not exist.
std::vector<std::string> world_errors(const json &world) {
  std::vector<std::string> errors{};
  for (const char *key : {"rooms", "items", "npcs"}) {
    if (!world.contains(key) || !world[key].is_object()) {
      errors.push_back(std::format("\"{}\" must be an object", key));
    }
  }
  if (!world.contains("quests") || !world["quests"].is_array()) {
    errors.push_back("\"quests\" must be an array");
  }
  if (!errors.empty()) {
    return errors; // the checks below need these four
  }
  const json &rooms{world["rooms"]};
  const json &items{world["items"]};
  const json &npcs{world["npcs"]};

  if (!rooms.contains("reception")) {
    errors.push_back("room reception is missing: players start there");
  }
  for (const auto &[id, item] : items.items()) {
    if (text_at(item, "name").empty()) {
      errors.push_back(std::format("item {}: needs a \"name\"", id));
    }
  }
  for (const auto &[id, npc] : npcs.items()) {
    if (text_at(npc, "name").empty() ||
        !is_string_list(npc.value("dialogue", json::array()))) {
      errors.push_back(
          std::format("npc {}: needs a \"name\" and a list of lines", id));
    }
    // `=`, not braces: `json x{value}` would wrap the value in an array
    const json stats =
        npc.is_object() ? npc.value("stats", json::object()) : json::object();
    if (text_at(npc, "role") == "enemy" &&
        !(stats.value("hp", json{}).is_number_integer() &&
          stats["hp"].get<int>() > 0 &&
          stats.value("damage", json{}).is_number_integer())) {
      errors.push_back(std::format(
          "npc {}: an enemy needs integer stats.hp (> 0) and stats.damage",
          id));
    }
  }

  std::unordered_map<std::string, std::string> item_room{};
  for (const auto &[id, room] : rooms.items()) {
    if (!room.is_object() || text_at(room, "name").empty() ||
        !room.value("exits", json::object()).is_object() ||
        !is_string_list(room.value("npcs", json::array())) ||
        !is_string_list(room.value("items", json::array()))) {
      errors.push_back(std::format(
          "room {}: needs a \"name\", an \"exits\" object and lists of "
          "npcs and items",
          id));
      continue;
    }
    for (const auto &[direction, target] :
         room.value("exits", json::object()).items()) {
      if (!target.is_string() || !rooms.contains(target.get<std::string>())) {
        errors.push_back(
            std::format("room {}: exit {} leads to unknown room {}", id,
                        direction, target.dump()));
      }
    }
    for (const std::string npc : room.value("npcs", json::array())) {
      if (!npcs.contains(npc)) {
        errors.push_back(std::format("room {}: unknown npc {}", id, npc));
      }
    }
    for (const std::string item : room.value("items", json::array())) {
      if (!items.contains(item)) {
        errors.push_back(std::format("room {}: unknown item {}", id, item));
      } else if (!item_room.emplace(item, id).second) {
        errors.push_back(
            std::format("item {} is in rooms {} and {}: items are unique", item,
                        item_room[item], id));
      }
    }
  }

  for (const json &quest : world["quests"]) {
    const std::string id{text_at(quest, "id")};
    const std::string type{text_at(quest, "type")};
    const std::string target{text_at(quest, "target")};
    if (id.empty() || !npcs.contains(text_at(quest, "giver"))) {
      errors.push_back(
          std::format("quest {}: needs an id and a known giver", quest.dump()));
    } else if (type == "TAKE"     ? !items.contains(target)
               : type == "TALK"   ? !npcs.contains(target)
               : type == "ATTACK" ? text_at(npcs.value(target, json::object()),
                                            "role") != "enemy"
                                  : true) {
      errors.push_back(std::format(
          "quest {}: type must be TALK (an npc), TAKE (an item) or ATTACK "
          "(an enemy), and its target must exist",
          id));
    }
  }
  return errors;
}

// Find an NPC present in `room_id` by its id or display name
// (case-insensitive). Returns nullptr if it is not there; sets `id_out`.
const json *find_npc_in_room(const json &world, const std::string &room_id,
                             std::string_view target, std::string &id_out) {
  if (!world.contains("rooms") || !world.contains("npcs") ||
      !world["rooms"].contains(room_id)) {
    return nullptr;
  }
  const json &room{world["rooms"][room_id]};
  for (const auto &npc_id : room.value("npcs", json::array())) {
    const std::string id{npc_id.get<std::string>()};
    if (!world["npcs"].contains(id)) {
      continue;
    }
    const json &candidate{world["npcs"][id]};
    if (iequals(id, target) || iequals(candidate.value("name", ""), target)) {
      id_out = id;
      return &candidate;
    }
  }
  return nullptr;
}

// Find an item among `ids` by its id or display name (case-insensitive)
std::vector<std::string>::iterator find_item(std::vector<std::string> &ids,
                                             std::string_view target) {
  const json &items{world_data().value("items", json::object())};
  return std::ranges::find_if(ids, [&](const std::string &id) {
    if (iequals(id, target)) {
      return true;
    }
    return items.contains(id) && iequals(items[id].value("name", ""), target);
  });
}

// Find a quest of world.json by its id. Iterates world["quests"] itself:
// world.value("quests", ...) would return a copy, and the pointer returned
// here would dangle once that copy is destroyed.
const json *find_quest(const json &world, std::string_view id) {
  if (!world.contains("quests")) {
    return nullptr;
  }
  for (const auto &quest : world["quests"]) {
    if (quest.value("id", "") == id) {
      return &quest;
    }
  }
  return nullptr;
}

constexpr std::string_view not_in_combat{"ERR 407 NOT_IN_COMBAT\n"};
} // namespace

void Server::dispatch_command(Client &client, Command &command) {
  if ((command.type != "CONNECT" && command.type != "QUIT") &&
      client.state != ConState::Authenticated) {
    send_not_auth_err(client.fd);
    return;
  }
  if (command.type == "CONNECT") {
    connect(client, command);
  } else if (command.type == "QUIT") {
    quit(client, command);
  } else if (command.type == "QUEST") {
    quest(client, command);
  } else if (command.type == "QUESTS") {
    quests(client, command);
  } else if (command.type == "ATTACK") {
    attack(client, command);
  } else if (command.type == "DEFEND") {
    defend(client, command);
  } else if (command.type == "FLEE") {
    flee(client, command);
  } else if (command.type == "STATUS") {
    status(client, command);
  } else if (command.type == "LOOK") {
    look(client, command);
  } else if (command.type == "CHAT") {
    chat(client, command);
  } else if (command.type == "WHO") {
    who(client, command);
  } else if (command.type == "GROUP") {
    group(client, command);
  } else if (command.type == "MOVE") {
    move(client, command);
  } else if (command.type == "TALK") {
    talk(client, command);
  } else if (command.type == "INVENTORY") {
    inventory(client, command);
  } else if (command.type == "TAKE") {
    take(client, command);
  } else if (command.type == "DROP") {
    drop(client, command);
  } else {
    send_unknown_command(client);
  }
  return;
}

// A change of the world state (subject V.1: item movements, NPC
// interactions, combat results, quest progress), with who and where.
void Server::log_world(std::string_view event, const Client &client,
                       nlohmann::json fields) {
  fields["player"] = client.player.username;
  fields["room"] = client.player.room;
  logger.event(LogLevel::Info, event, std::move(fields));
}

void Server::send_not_auth_err(int fd) {
  static constexpr std::string_view err{"ERR 205 NOT_AUTHENTICATED\n"};
  send_msg(clients.at(fd), err, LogLevel::Warning);
}

void Server::connect(Client &client, Command &command) {
  static constexpr std::string_view name_used{"ERR 201 NAME_IN_USE\n"};
  static constexpr std::string_view space_in_name{
      "ERR 202 WHITESPACE_IN_NAME\n"};
  static constexpr std::string_view empty_payload{"ERR 204 EMPTY_NAME\n"};
  static constexpr std::string_view invalid_name{"ERR 207 INVALID_NAME\n"};
  static constexpr std::string_view already_connected{
      "ERR 203 ALREADY_CONNECTED\n"};
  static constexpr std::string_view connected{"OK connected\n"};
  if (client.state == ConState::Authenticated) {
    send_msg(client, already_connected, LogLevel::Warning);
    return;
  }
  if (command.payload.empty()) {
    send_msg(client, empty_payload, LogLevel::Warning);
    return;
  };
  if (has_whitespace(command.payload)) {
    send_msg(client, space_in_name, LogLevel::Warning);
    return;
  }
  // Names are sent to other players in events: a control character could
  // manipulate their terminal (RFC 9.2)
  if (has_control_chars(command.payload)) {
    send_msg(client, invalid_name, LogLevel::Warning);
    return;
  }
  for (const auto &[fd, p_client] : clients) {
    // Case-insensitive, so "Bob" and "bob" can't both exist: names are
    // matched case-insensitively by GROUP INVITE / GROUP JOIN.
    if (iequals(p_client.player.username, command.payload)) {
      send_msg(client, name_used, LogLevel::Warning);
      return;
    }
  }
  client.player.username = command.payload;
  send_msg(client, connected);
  client.state = ConState::Authenticated;
  broadcast(std::format("EVT ROOM PRESENCE ENTER {}\n", client.player.username),
            [&](const Client &other) {
              return other.fd != client.fd &&
                     other.player.room == client.player.room;
            });
  broadcast(std::format("EVT STATS players={}\n", count_players()),
            [](const Client &) { return true; });
}

// The connection is closed by run(): receive_msg() returns false once the
// client is Terminated, and run() then calls remove_client() and close().
void Server::quit(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  static constexpr std::string_view bye{"OK bye\n"};
  send_msg(client, bye);
  client.state = ConState::Terminated;
}

void Server::who(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::string res{std::format("OK players={}\n", count_players())};
  send_msg(client, res);
}

void Server::move(Client &client, Command &command) {
  std::string_view target{command.payload};
  static constexpr std::string_view already_in_room{
      "ERR 302 ALREADY_IN_ROOM\n"};
  static constexpr std::string_view no_exit{"ERR 301 NO_EXIT\n"};

  if (target.empty()) {
    send_unknown_command(client);
    return;
  }
  if (iequals(client.player.room, target)) {
    send_msg(client, already_in_room);
    return;
  }

  const json &world{world_data()};

  // The target must be an exit of the current room.
  std::string destination{};
  if (world.contains("rooms") && world["rooms"].contains(client.player.room)) {
    const json &room{world["rooms"][client.player.room]};
    for (const auto &[direction, room_id] :
         room.value("exits", json::object()).items()) {
      const std::string id{room_id.get<std::string>()};
      if (iequals(direction, target) || iequals(id, target)) {
        destination = id;
        break;
      }
    }
  }

  if (destination.empty()) {
    send_msg(client, no_exit);
    return;
  }
  change_room(client, std::move(destination));
  std::string res{std::format("OK room={}\n", client.player.room)};
  send_msg(client, res);
}

void Server::talk(Client &client, Command &command) {
  static constexpr std::string_view npc_not_found{"ERR 404 NPC_NOT_FOUND\n"};
  std::string_view target{command.payload};

  if (target.empty()) {
    send_unknown_command(client);
    return;
  }

  const json &world{world_data()};

  std::string npc_id{};
  const json *npc{find_npc_in_room(world, client.player.room, target, npc_id)};

  if (npc == nullptr) {
    send_msg(client, npc_not_found);
    return;
  }

  std::string dialogue{};
  for (const auto &line : npc->value("dialogue", json::array())) {
    if (!dialogue.empty()) {
      dialogue += ' ';
    }
    dialogue += line.get<std::string>();
  }
  // The reply must stay on one line: a newline in the data would be read by
  // the client as the start of a separate message.
  std::ranges::replace(dialogue, '\n', ' ');
  std::ranges::replace(dialogue, '\r', ' ');
  std::string res{std::format("OK {}\n", dialogue)};
  send_msg(client, res);
  log_world("npc_talk", client, {{"npc", npc_id}});
  advance_quests(client, "TALK", npc_id);
}

void Server::inventory(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::string res{std::format("OK {}\n", json(client.player.inventory).dump())};
  send_msg(client, res);
}

// Called once at startup. A broken world stops the server here (subject
// V.1), so the commands can rely on every reference being valid.
void Server::load_world() {
  const json &world{world_data()};
  if (world.is_discarded()) {
    throw std::runtime_error{"data/world.json is missing or not valid JSON"};
  }
  const std::vector<std::string> errors{world_errors(world)};
  for (const std::string &error : errors) {
    logger.event(LogLevel::Critical, "world_invalid", {{"error", error}});
  }
  if (!errors.empty()) {
    throw std::runtime_error{std::format(
        "data/world.json has {} error(s), listed above", errors.size())};
  }
  for (const auto &[room_id, room] : world["rooms"].items()) {
    room_items[room_id] =
        room.value("items", json::array()).get<std::vector<std::string>>();
  }
  logger.event(LogLevel::Info, "world_loaded",
               {{"rooms", world["rooms"].size()},
                {"items", world["items"].size()},
                {"npcs", world["npcs"].size()},
                {"quests", world["quests"].size()}});
}

void Server::take(Client &client, Command &command) {
  static constexpr std::string_view not_found{"ERR 404 ITEM_NOT_FOUND\n"};
  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::vector<std::string> &here{room_items[client.player.room]};
  auto item{find_item(here, command.payload)};
  if (item == here.end()) {
    send_msg(client, not_found);
    return;
  }
  std::string res{std::format("OK taken={}\n", *item)};
  log_world("item_taken", client, {{"item", *item}});
  client.player.inventory.push_back(std::move(*item));
  here.erase(item);
  send_msg(client, res);
  advance_quests(client, "TAKE", client.player.inventory.back());
}

void Server::drop(Client &client, Command &command) {
  static constexpr std::string_view not_held{"ERR 404 ITEM_NOT_IN_INVENTORY\n"};
  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::vector<std::string> &held{client.player.inventory};
  auto item{find_item(held, command.payload)};
  if (item == held.end()) {
    send_msg(client, not_held);
    return;
  }
  std::string res{std::format("OK dropped={}\n", *item)};
  log_world("item_dropped", client, {{"item", *item}});
  room_items[client.player.room].push_back(std::move(*item));
  held.erase(item);
  send_msg(client, res);
}

void Server::look(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json &world{world_data()};

  const std::string &room_id{client.player.room};
  // Not `json room{...}`: brace-init would wrap the value in a JSON array
  const json room =
      world.value("rooms", json::object()).value(room_id, json::object());

  // Every authenticated player in this room, the caller included
  std::vector<std::string> players{};
  for (const auto &[fd, other] : clients) {
    if (other.state == ConState::Authenticated &&
        other.player.room == room_id) {
      players.push_back(other.player.username);
    }
  }

  nlohmann::ordered_json res{{"room",
                              {{"id", room_id},
                               {"name", room.value("name", "")},
                               {"description", room.value("description", "")},
                               {"exits", room.value("exits", json::object())}}},
                             {"players", players},
                             {"items", room_items[room_id]},
                             {"npcs", room.value("npcs", json::array())}};

  std::string msg{std::format("OK {}\n", res.dump())};
  send_msg(client, msg);
}

void Server::status(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  // HP is the player's energy (items restore "HP / Energy"). The RFC leaves
  // status values to implementers: "combat" during a fight (with the enemy
  // and its HP), otherwise "healthy" (or "ko" at 0 HP, which respawning
  // normally prevents).
  const Player &player{client.player};
  nlohmann::ordered_json res{{"hp", player.getEnergy()},
                             {"max_hp", player.getMaxEnergy()}};
  if (!client.fight.npc_id.empty()) {
    res["status"] = "combat";
    res["target"] = client.fight.npc_id;
    res["target_hp"] = client.fight.npc_hp;
  } else {
    res["status"] = player.getEnergy() > 0 ? "healthy" : "ko";
  }
  res["level"] = player.getLevel();
  res["xp"] = player.getXp();
  res["xp_next"] = player.getXpForNextLevel();
  send_msg(client, std::format("OK {}\n", res.dump()));
}

// Combat (README "Combat System"): each command is one round, and the player
// always acts first (initiative), then the enemy hits back if still standing.
//   ATTACK <npc>  deal 35 + bonus_damage (x1.5 right after a DEFEND)
//   DEFEND        deal nothing, take half damage, next ATTACK is a riposte
//   FLEE          end the fight, taking one last hit at half damage
// The NPC's HP is per player (Client::fight): fights are not shared.
void Server::attack(Client &client, Command &command) {
  static constexpr std::string_view npc_not_found{"ERR 404 NPC_NOT_FOUND\n"};
  static constexpr std::string_view not_hostile{"ERR 405 NPC_NOT_HOSTILE\n"};
  static constexpr int base_damage{35}; // same as the GUI fight mini-game

  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json &world{world_data()};
  std::string npc_id{};
  const json *npc{
      find_npc_in_room(world, client.player.room, command.payload, npc_id)};
  if (npc == nullptr) {
    send_msg(client, npc_not_found);
    return;
  }
  if (npc->value("role", "") != "enemy") {
    send_msg(client, not_hostile);
    return;
  }

  const json stats = npc->value("stats", json::object());
  Player &player{client.player};
  Fight &fight{client.fight};
  if (fight.npc_id != npc_id) { // new fight: the NPC starts at full HP
    fight = {.npc_id = npc_id, .npc_hp = stats.value("hp", 1)};
  }

  int damage{base_damage + player.getBonusDamage()};
  if (fight.riposte) { // the round after a DEFEND
    damage = damage * 3 / 2;
    fight.riposte = false;
  }
  fight.npc_hp = std::max(0, fight.npc_hp - damage);
  if (fight.npc_hp == 0) {
    // Harder enemies are worth more: the reward is the enemy's max HP
    player.addXp(stats.value("hp", 1));
    advance_quests(client, "ATTACK", npc_id);
    finish_combat_round(client, damage, 0, "victory");
    return;
  }
  const int taken{stats.value("damage", 0)};
  player.consumeEnergy(taken);
  finish_combat_round(client, damage, taken,
                      player.hasEnergy() ? "combat" : "defeat");
}

// Data of the NPC the player is fighting, or nullptr if not in a fight
// (leaving the room ends a fight, so the NPC is always in the player's room).
const json *Server::current_enemy(const Client &client) {
  if (client.fight.npc_id.empty()) {
    return nullptr;
  }
  return &world_data()["npcs"][client.fight.npc_id];
}

void Server::defend(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json *npc{current_enemy(client)};
  if (npc == nullptr) {
    send_msg(client, not_in_combat);
    return;
  }
  const int taken{npc->value("stats", json::object()).value("damage", 0) / 2};
  client.player.consumeEnergy(taken);
  client.fight.riposte = true;
  finish_combat_round(client, 0, taken,
                      client.player.hasEnergy() ? "combat" : "defeat");
}

void Server::flee(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json *npc{current_enemy(client)};
  if (npc == nullptr) {
    send_msg(client, not_in_combat);
    return;
  }
  // Turning your back costs one last hit, at half damage
  const int taken{npc->value("stats", json::object()).value("damage", 0) / 2};
  client.player.consumeEnergy(taken);
  finish_combat_round(client, 0, taken,
                      client.player.hasEnergy() ? "fled" : "defeat");
}

// End of every combat round (ATTACK, DEFEND, FLEE): reply to the player,
// tell the other players in the room, log the result, and end the fight
// unless it goes on. On defeat the player respawns in a safe room with half
// their max HP (subject V.1).
void Server::finish_combat_round(Client &client, int damage, int taken,
                                 std::string_view status) {
  static constexpr std::string_view respawn_room{"reception"};
  Player &player{client.player};
  const std::string npc_id{client.fight.npc_id};
  const int npc_hp{client.fight.npc_hp};

  nlohmann::ordered_json res{{"attacker_hp", player.getEnergy()},
                             {"target_hp", npc_hp},
                             {"damage", damage},
                             {"damage_taken", taken},
                             {"status", status}};
  if (status == "defeat") {
    player.restoreEnergy(player.getMaxEnergy() / 2);
    res["respawn"] = respawn_room;
    res["respawn_hp"] = player.getEnergy();
  }
  if (status != "combat") {
    client.fight = {};
  }

  json round{{"npc", npc_id},
             {"status", status},
             {"damage", damage},
             {"damage_taken", taken},
             {"player_hp", res["attacker_hp"]},
             {"npc_hp", npc_hp}};
  if (status == "defeat") {
    round["respawn"] = respawn_room;
    round["respawn_hp"] = player.getEnergy();
  }
  log_world("combat_round", client, std::move(round));
  broadcast(std::format("EVT ROOM COMBAT {} {} {} damage={} target_hp={}\n",
                        player.username, npc_id, status, damage, npc_hp),
            [&](const Client &other) {
              return other.fd != client.fd && other.player.room == player.room;
            });
  send_msg(client, std::format("OK {}\n", res.dump()));
  if (status == "defeat" && player.room != respawn_room) {
    change_room(client, std::string{respawn_room});
  }
}

// Move a player and tell both rooms (MOVE, and respawn after a defeat).
// Leaving a room ends any fight.
void Server::change_room(Client &client, std::string destination) {
  const std::string previous{client.player.room};
  client.player.room = std::move(destination);
  log_world("player_moved", client, {{"from", previous}});
  client.fight = {};
  broadcast(std::format("EVT ROOM PRESENCE LEAVE {}\n", client.player.username),
            [&](const Client &other) {
              return other.fd != client.fd && other.player.room == previous;
            });
  broadcast(std::format("EVT ROOM PRESENCE ENTER {}\n", client.player.username),
            [&](const Client &other) {
              return other.fd != client.fd &&
                     other.player.room == client.player.room;
            });
}

void Server::quest(Client &client, Command &command) {
  static constexpr std::string_view npc_not_found{"ERR 404 NPC_NOT_FOUND\n"};
  static constexpr std::string_view no_quest{"ERR 406 NO_QUEST_AVAILABLE\n"};
  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json &world{world_data()};
  std::string npc_id{};
  if (find_npc_in_room(world, client.player.room, command.payload, npc_id) ==
      nullptr) {
    send_msg(client, npc_not_found);
    return;
  }

  // The NPC's quests form a chain, in world.json order: show the one in
  // progress, otherwise hand out the first one not accepted yet.
  const json *offered{nullptr};
  std::string_view status{"available"};
  for (const auto &candidate : world.value("quests", json::array())) {
    if (candidate.value("giver", "") != npc_id) {
      continue;
    }
    const std::string id{candidate.value("id", "")};
    auto taken{std::ranges::find(client.quests, id, &QuestProgress::id)};
    if (taken == client.quests.end()) {
      client.quests.push_back(
          {.id = id, .progress = 0, .goal = candidate.value("count", 1)});
      log_world("quest_accepted", client, {{"quest", id}, {"npc", npc_id}});
      offered = find_quest(world, id);
      break;
    }
    if (!taken->completed) {
      offered = find_quest(world, id);
      status = "active";
      break;
    }
  }
  if (offered == nullptr) {
    send_msg(client, no_quest);
    return;
  }

  nlohmann::ordered_json res{
      {"quest_id", offered->value("id", "")},
      {"description", offered->value("description", "")},
      {"reward", std::format("{} XP", offered->value("reward_xp", 0))},
      {"status", status}};
  std::string msg{std::format("OK {}\n", res.dump())};
  send_msg(client, msg);
}

void Server::quests(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  nlohmann::ordered_json res = nlohmann::ordered_json::array();
  for (const QuestProgress &quest : client.quests) {
    if (quest.completed) {
      res.push_back({{"quest_id", quest.id}, {"status", "completed"}});
    } else {
      res.push_back(
          {{"quest_id", quest.id},
           {"status", "active"},
           {"progress", std::format("{}/{}", quest.progress, quest.goal)}});
    }
  }
  std::string msg{std::format("OK {}\n", res.dump())};
  send_msg(client, msg);
}

// Called after a successful TALK, TAKE or ATTACK victory: advance the
// player's active quests whose objective matches, and give the XP reward
// when one is completed.
void Server::advance_quests(Client &client, std::string_view type,
                            std::string_view target) {
  const json &world{world_data()};
  for (QuestProgress &quest : client.quests) {
    const json *data{find_quest(world, quest.id)};
    if (quest.completed || data == nullptr || data->value("type", "") != type ||
        data->value("target", "") != target) {
      continue;
    }
    ++quest.progress;
    log_world("quest_progress", client,
              {{"quest", quest.id},
               {"progress", quest.progress},
               {"goal", quest.goal}});
    if (quest.progress >= quest.goal) {
      quest.completed = true;
      client.player.addXp(data->value("reward_xp", 0));
      log_world(
          "quest_completed", client,
          {{"quest", quest.id}, {"reward_xp", data->value("reward_xp", 0)}});
    }
  }
}

// RFC 5.2.1: CHAT <scope> <message>, scope GLOBAL, ROOM or GROUP (any case).
// The sender gets OK; the other players in the scope get the event.
void Server::chat(Client &client, Command &command) {
  std::string_view payload{command.payload};
  const size_t space{payload.find(' ')};
  if (space == std::string_view::npos || space + 1 == payload.size() ||
      has_control_chars(payload)) {
    send_unknown_command(client);
    return;
  }
  const std::string_view scope{payload.substr(0, space)};
  const std::string_view message{payload.substr(space + 1)};
  const std::string &name{client.player.username};

  if (iequals(scope, "GLOBAL")) {
    broadcast(std::format("EVT GLOBAL CHAT {} {}\n", name, message),
              [&](const Client &other) { return other.fd != client.fd; });
  } else if (iequals(scope, "ROOM")) {
    broadcast(std::format("EVT ROOM CHAT {} {}\n", name, message),
              [&](const Client &other) {
                return other.fd != client.fd &&
                       other.player.room == client.player.room;
              });
  } else if (iequals(scope, "GROUP")) {
    if (client.player.group.empty()) {
      send_msg(client, not_in_group, LogLevel::Warning);
      return;
    }
    broadcast(std::format("EVT GROUP CHAT {} {}\n", name, message),
              [&](const Client &other) {
                return other.fd != client.fd &&
                       other.player.group == client.player.group;
              });
  } else {
    send_unknown_command(client);
    return;
  }
  send_msg(client, "OK\n");
}
