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

void Server::send_not_auth_err(int fd) {
  static constexpr std::string_view err{"ERR 205 NOT_AUTHENTICATED\n"};
  ::send(fd, err.data(), err.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Warning, "File descriptor {}: {}", fd, err);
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
    ::send(client.fd, already_connected.data(), already_connected.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Warning, "Player {}: {}", client.player.username,
               already_connected);
    return;
  }
  if (command.payload == "") {
    ::send(client.fd, empty_payload.data(), empty_payload.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Warning, "File descriptor {}: {}", client.fd,
               empty_payload);
    return;
  };
  if (has_whitespace(command.payload)) {
    ::send(client.fd, space_in_name.data(), space_in_name.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Warning, "File descriptor {}: {}", client.fd,
               space_in_name);
    return;
  }
  // Names are sent to other players in events: a control character could
  // manipulate their terminal (RFC 9.2)
  if (has_control_chars(command.payload)) {
    ::send(client.fd, invalid_name.data(), invalid_name.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Warning, "File descriptor {}: {}", client.fd,
               invalid_name);
    return;
  }
  for (const auto &[fd, p_client] : clients) {
    // Case-insensitive, so "Bob" and "bob" can't both exist: names are
    // matched case-insensitively by GROUP INVITE / GROUP JOIN.
    if (iequals(p_client.player.username, command.payload)) {
      ::send(client.fd, name_used.data(), name_used.size(),
             MSG_DONTWAIT | MSG_NOSIGNAL);
      logger.log(LogLevel::Error, "File descriptor {}: {}", client.fd,
                 name_used);
      return;
    }
  }
  client.player.username = command.payload;
  ::send(client.fd, connected.data(), connected.size(),
         MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
             connected);
  client.state = ConState::Authenticated;
  broadcast(
      std::format("EVT ROOM PRESENCE ENTER {}\n", client.player.username),
      [&](const Client &other) {
        return other.fd != client.fd && other.player.room == client.player.room;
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
  ::send(client.fd, bye.data(), bye.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, bye);
  client.state = ConState::Terminated;
}

void Server::who(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::string res{std::format("OK players={}\n", count_players())};
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
}

void Server::move(Client &client, Command &command) {
  std::string_view target{command.payload};
  static constexpr std::string_view already_in_room{
      "ERR 302 ALREADY_IN_ROOM\n"};
  static constexpr std::string_view no_exit{"ERR 301 NO_EXIT\n"};
  static constexpr std::string_view load_failed{"ERR 902 DATA_LOAD_FAILED\n"};

  if (target.empty()) {
    send_unknown_command(client);
    return;
  }
  if (iequals(client.player.room, target)) {
    ::send(client.fd, already_in_room.data(), already_in_room.size(),
           MSG_NOSIGNAL | MSG_DONTWAIT);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               already_in_room);
    return;
  }

  const json &world{world_data()};
  if (world.is_discarded()) {
    logger.log(LogLevel::Error, load_failed);
    ::send(client.fd, load_failed.data(), load_failed.size(),
           MSG_NOSIGNAL | MSG_DONTWAIT);
    return;
  }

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
    ::send(client.fd, no_exit.data(), no_exit.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               no_exit);
    return;
  }
  const std::string previous{client.player.room};
  client.player.room = std::move(destination);
  broadcast(
      std::format("EVT ROOM PRESENCE LEAVE {}\n", client.player.username),
      [&](const Client &other) {
        return other.fd != client.fd && other.player.room == previous;
      });
  broadcast(
      std::format("EVT ROOM PRESENCE ENTER {}\n", client.player.username),
      [&](const Client &other) {
        return other.fd != client.fd && other.player.room == client.player.room;
      });
  client.fight = {}; // leaving the room ends the fight (flee)
  std::string res{std::format("OK room={}\n", client.player.room)};
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
}

void Server::talk(Client &client, Command &command) {
  static constexpr std::string_view npc_not_found{"ERR 404 NPC_NOT_FOUND\n"};
  std::string_view target{command.payload};

  if (target.empty()) {
    send_unknown_command(client);
    return;
  }

  static constexpr std::string_view load_failed{"ERR 902 DATA_LOAD_FAILED\n"};
  const json &world{world_data()};
  if (world.is_discarded()) {
    logger.log(LogLevel::Error, load_failed);
    ::send(client.fd, load_failed.data(), load_failed.size(),
           MSG_NOSIGNAL | MSG_DONTWAIT);
    return;
  }

  std::string npc_id{};
  const json *npc{find_npc_in_room(world, client.player.room, target, npc_id)};

  if (npc == nullptr) {
    ::send(client.fd, npc_not_found.data(), npc_not_found.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               npc_not_found);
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
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
  advance_quests(client, "TALK", npc_id);
}

void Server::inventory(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::string res{std::format("OK {}\n", json(client.player.inventory).dump())};
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
}

void Server::load_room_items() {
  const json &world{world_data()};
  if (world.is_discarded() || !world.contains("rooms")) {
    logger.log(LogLevel::Error, "Failed to load room items from world.json");
    return;
  }
  for (const auto &[room_id, room] : world["rooms"].items()) {
    room_items[room_id] =
        room.value("items", json::array()).get<std::vector<std::string>>();
  }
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
    ::send(client.fd, not_found.data(), not_found.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               not_found);
    return;
  }
  std::string res{std::format("OK taken={}\n", *item)};
  client.player.inventory.push_back(std::move(*item));
  here.erase(item);
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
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
    ::send(client.fd, not_held.data(), not_held.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               not_held);
    return;
  }
  std::string res{std::format("OK dropped={}\n", *item)};
  room_items[client.player.room].push_back(std::move(*item));
  held.erase(item);
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
}

void Server::look(Client &client, Command &command) {
  static constexpr std::string_view load_failed{"ERR 902 DATA_LOAD_FAILED\n"};
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json &world{world_data()};
  if (world.is_discarded()) {
    logger.log(LogLevel::Error, load_failed);
    ::send(client.fd, load_failed.data(), load_failed.size(),
           MSG_NOSIGNAL | MSG_DONTWAIT);
    return;
  }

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
  ::send(client.fd, msg.data(), msg.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, msg);
}

void Server::status(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  // HP is the player's energy (items restore "HP / Energy"). The RFC leaves
  // status values to implementers: "healthy", or "ko" once out of energy.
  const Player &player{client.player};
  nlohmann::ordered_json res{
      {"hp", player.getEnergy()},
      {"max_hp", player.getMaxEnergy()},
      {"status", player.getEnergy() > 0 ? "healthy" : "ko"}};
  std::string msg{std::format("OK {}\n", res.dump())};
  ::send(client.fd, msg.data(), msg.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, msg);
}

void Server::attack(Client &client, Command &command) {
  static constexpr std::string_view npc_not_found{"ERR 404 NPC_NOT_FOUND\n"};
  static constexpr std::string_view not_hostile{"ERR 405 NPC_NOT_HOSTILE\n"};
  static constexpr std::string_view load_failed{"ERR 902 DATA_LOAD_FAILED\n"};
  // Same numbers as the GUI fight mini-game
  static constexpr int base_damage{35};
  static constexpr int victory_xp{100};

  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json &world{world_data()};
  if (world.is_discarded()) {
    logger.log(LogLevel::Error, load_failed);
    ::send(client.fd, load_failed.data(), load_failed.size(),
           MSG_NOSIGNAL | MSG_DONTWAIT);
    return;
  }

  std::string npc_id{};
  const json *npc{
      find_npc_in_room(world, client.player.room, command.payload, npc_id)};
  if (npc == nullptr) {
    ::send(client.fd, npc_not_found.data(), npc_not_found.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               npc_not_found);
    return;
  }
  if (npc->value("role", "") != "enemy") {
    ::send(client.fd, not_hostile.data(), not_hostile.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               not_hostile);
    return;
  }

  const json stats = npc->value("stats", json::object());
  Player &player{client.player};
  Fight &fight{client.fight};
  if (fight.npc_id != npc_id) { // new fight: the NPC starts at full HP
    fight.npc_id = npc_id;
    fight.npc_hp = stats.value("hp", 1);
  }

  // One ATTACK is one round: the player hits, then the NPC hits back if it
  // is still standing.
  const int damage{base_damage + player.getBonusDamage()};
  fight.npc_hp = std::max(0, fight.npc_hp - damage);
  std::string_view result{"combat"};
  if (fight.npc_hp == 0) {
    result = "victory";
    player.addXp(victory_xp);
    advance_quests(client, "ATTACK", npc_id);
  } else {
    player.consumeEnergy(stats.value("damage", 0));
    if (!player.hasEnergy()) {
      result = "defeat";
    }
  }

  nlohmann::ordered_json res{{"attacker_hp", player.getEnergy()},
                             {"target_hp", fight.npc_hp},
                             {"damage", damage},
                             {"status", result}};
  if (result != "combat") {
    fight = {};
  }
  if (result == "defeat") {
    player.restoreEnergy(player.getMaxEnergy());
  }

  std::string msg{std::format("OK {}\n", res.dump())};
  ::send(client.fd, msg.data(), msg.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, msg);
}

void Server::quest(Client &client, Command &command) {
  static constexpr std::string_view npc_not_found{"ERR 404 NPC_NOT_FOUND\n"};
  static constexpr std::string_view no_quest{"ERR 406 NO_QUEST_AVAILABLE\n"};
  static constexpr std::string_view load_failed{"ERR 902 DATA_LOAD_FAILED\n"};
  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json &world{world_data()};
  if (world.is_discarded()) {
    logger.log(LogLevel::Error, load_failed);
    ::send(client.fd, load_failed.data(), load_failed.size(),
           MSG_NOSIGNAL | MSG_DONTWAIT);
    return;
  }
  std::string npc_id{};
  if (find_npc_in_room(world, client.player.room, command.payload, npc_id) ==
      nullptr) {
    ::send(client.fd, npc_not_found.data(), npc_not_found.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               npc_not_found);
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
    ::send(client.fd, no_quest.data(), no_quest.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               no_quest);
    return;
  }

  nlohmann::ordered_json res{
      {"quest_id", offered->value("id", "")},
      {"description", offered->value("description", "")},
      {"reward", std::format("{} XP", offered->value("reward_xp", 0))},
      {"status", status}};
  std::string msg{std::format("OK {}\n", res.dump())};
  ::send(client.fd, msg.data(), msg.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, msg);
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
  ::send(client.fd, msg.data(), msg.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, msg);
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
    if (quest.progress >= quest.goal) {
      quest.completed = true;
      client.player.addXp(data->value("reward_xp", 0));
      logger.log(LogLevel::Info, "Player {}: completed quest {}",
                 client.player.username, quest.id);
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
