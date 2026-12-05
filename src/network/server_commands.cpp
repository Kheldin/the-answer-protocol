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
  } else if (command.type == "STATUS") {
    status(client, command);
  } else if (command.type == "LOOK") {
    look(client, command);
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
  for (const auto &[fd, p_client] : clients) {
    if (p_client.player.username == command.payload) {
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
}

void Server::quit(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
  }
  static constexpr std::string_view bye{"OK bye\n"};
  ::send(client.fd, bye.data(), bye.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, bye);
}

void Server::who(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::string res{
      std::format("OK players={}\n", std::to_string(clients.size() - 1))};
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
}

static const json &world_data() {
  static const json data = [] {
    std::ifstream file("data/world.json");
    return json::parse(file, nullptr, false);
  }();
  return data;
}

static bool iequals(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
    return std::tolower(x) == std::tolower(y);
  });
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
  client.player.room = std::move(destination);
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

  const json *npc{nullptr};
  if (world.contains("rooms") && world.contains("npcs") &&
      world["rooms"].contains(client.player.room)) {
    const json &room{world["rooms"][client.player.room]};
    for (const auto &npc_id : room.value("npcs", json::array())) {
      const std::string id{npc_id.get<std::string>()};
      if (!world["npcs"].contains(id)) {
        continue;
      }
      const json &candidate{world["npcs"][id]};
      if (iequals(id, target) || iequals(candidate.value("name", ""), target)) {
        npc = &candidate;
        break;
      }
    }
  }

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
  std::string res{std::format("OK {}\n", dialogue)};
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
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

static std::vector<std::string>::iterator
find_item(std::vector<std::string> &ids, std::string_view target) {
  const json &items{world_data().value("items", json::object())};
  return std::ranges::find_if(ids, [&](const std::string &id) {
    if (iequals(id, target)) {
      return true;
    }
    return items.contains(id) && iequals(items[id].value("name", ""), target);
  });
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
