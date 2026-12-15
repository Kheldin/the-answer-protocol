#include "network/network.hpp"
#include "network/world_check.hpp"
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

constexpr const char *WORLD_PATH{"data/world.json"};

// data/world.json, parsed once on first use (is_discarded() if it failed).
// The server checks it at startup (Server::validate_world) and does not start
// on a broken world, so the commands can rely on its content.
const json &world_data() {
  static const json data = [] {
    std::ifstream file(WORLD_PATH);
    return json::parse(file, nullptr, false);
  }();
  return data;
}

// Why world.json could not be parsed (world_data() keeps no error message)
std::string world_read_error() {
  std::ifstream file(WORLD_PATH);
  if (!file) {
    return "cannot be opened";
  }
  try {
    (void)json::parse(file);
  } catch (const json::exception &e) {
    return e.what();
  }
  return "is not valid JSON";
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
  } else if (command.type == "USE") {
    use(client, command);
  } else if (command.type == "BUY") {
    buy(client, command);
  } else if (command.type == "TRAIN") {
    train(client, command);
  } else if (command.type == "REST") {
    rest(client, command);
  } else {
    send_unknown_command(client);
  }
}

// A change of the world state (subject V.1: item movements, NPC
// interactions, combat results, quest progress), with who and where.
void Server::log_world(std::string_view event, const Client &client,
                       nlohmann::json fields) {
  fields["player"] = client.player.username;
  fields["room"] = client.player.room;
  logger.event(LogLevel::Info, event, std::move(fields));
}

// Refuse to start on a broken world.json (README "The world"). Every
// problem is logged as world_invalid, so all can be fixed in one go; then the
// constructor throws and main() exits with a failure.
void Server::validate_world() {
  const json &world{world_data()};
  const std::vector<WorldProblem> problems{
      world.is_discarded()
          ? std::vector<WorldProblem>{{.where = "",
                                       .problem = world_read_error()}}
          : find_world_problems(world)};
  for (const WorldProblem &problem : problems) {
    json fields{{"file", WORLD_PATH}, {"problem", problem.problem}};
    if (!problem.where.empty()) {
      fields["where"] = problem.where;
    }
    logger.event(LogLevel::Error, "world_invalid", std::move(fields));
  }
  if (!problems.empty()) {
    throw std::runtime_error(std::format(
        "{} is invalid ({} problem(s), see the world_invalid entries of the "
        "log): the server does not start.",
        WORLD_PATH, problems.size()));
  }
  logger.event(LogLevel::Info, "world_loaded",
               {{"file", WORLD_PATH},
                {"rooms", world["rooms"].size()},
                {"npcs", world.value("npcs", json::object()).size()},
                {"items", world.value("items", json::object()).size()},
                {"quests", world.value("quests", json::array()).size()}});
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

// The items of every room and every vendor's stock, as world.json places
// them, and where each item belongs (a used item goes back there).
void Server::load_room_items() {
  const json &world{world_data()};
  for (const auto &[room_id, room] : world["rooms"].items()) {
    room_items[room_id] =
        room.value("items", json::array()).get<std::vector<std::string>>();
    for (const std::string &item : room_items[room_id]) {
      item_home[item] = {.room = room_id, .vendor = ""};
    }
  }
  for (const auto &[npc_id, npc] :
       world.value("npcs", json::object()).items()) {
    if (!npc.contains("stock")) {
      continue;
    }
    npc_stock[npc_id] = npc["stock"].get<std::vector<std::string>>();
    for (const std::string &item : npc_stock[npc_id]) {
      item_home[item] = {.room = "", .vendor = npc_id};
    }
  }
}

// Put a used item back where world.json placed it: items stay unique
// (RFC 8.1) and the world never runs out of them.
void Server::return_home(const std::string &item) {
  const auto home{item_home.find(item)};
  if (home == item_home.end()) {
    return; // never: every item a player holds comes from world.json
  }
  if (home->second.vendor.empty()) {
    room_items[home->second.room].push_back(item);
  } else {
    npc_stock[home->second.vendor].push_back(item);
  }
}

// On disconnect, drop carried items in the current room — or back into the
// vendor's stock if the player disconnected in that vendor's room, so both
// RFC TAKE and GUI BUY stay available.
void Server::drop_on_disconnect(const std::string &room,
                                std::vector<std::string> &inventory) {
  const json npcs = world_data()
                        .value("rooms", json::object())
                        .value(room, json::object())
                        .value("npcs", json::array());
  for (std::string &item : inventory) {
    const auto home{item_home.find(item)};
    const bool vendor_here{
        home != item_home.end() && !home->second.vendor.empty() &&
        std::ranges::any_of(npcs, [&](const json &npc) {
          return npc.get<std::string>() == home->second.vendor;
        })};
    if (vendor_here) {
      npc_stock[home->second.vendor].push_back(std::move(item));
    } else {
      room_items[room].push_back(std::move(item));
    }
  }
  inventory.clear();
}

// USE <item> (extension): use an item of the inventory, by id or display
// name. A CONSUMABLE restores `value` HP; a BOOSTER raises the player's
// damage bonus to `value` (boosters do not add up). The item is used up and
// goes back to its place in world.json.
void Server::use(Client &client, Command &command) {
  static constexpr std::string_view not_held{"ERR 404 ITEM_NOT_IN_INVENTORY\n"};
  static constexpr std::string_view not_usable{"ERR 408 ITEM_NOT_USABLE\n"};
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
  const json data =
      world_data().value("items", json::object()).value(*item, json::object());
  const std::string type{data.value("type", "")};
  const int value{data.value("value", 0)};
  Player &player{client.player};
  if (type == "CONSUMABLE") {
    player.restoreEnergy(value);
  } else if (type == "BOOSTER") {
    player.setBonusDamage(std::max(player.getBonusDamage(), value));
  } else {
    send_msg(client, not_usable);
    return;
  }
  const std::string id{std::move(*item)};
  held.erase(item);
  return_home(id);
  log_world("item_used", client,
            {{"item", id},
             {"hp", player.getEnergy()},
             {"bonus_damage", player.getBonusDamage()}});
  send_msg(client, std::format("OK used={}\n", id));
}

// BUY <item> (extension): get an item from the stock of a vendor NPC of the
// room, by id or display name. There is no currency: the vendor hands out
// its stock, and a used item comes back to it.
void Server::buy(Client &client, Command &command) {
  static constexpr std::string_view not_found{"ERR 404 ITEM_NOT_FOUND\n"};
  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  const json room = world_data()
                        .value("rooms", json::object())
                        .value(client.player.room, json::object());
  for (const auto &npc : room.value("npcs", json::array())) {
    const std::string npc_id{npc.get<std::string>()};
    const auto stock{npc_stock.find(npc_id)};
    if (stock == npc_stock.end()) {
      continue;
    }
    auto item{find_item(stock->second, command.payload)};
    if (item != stock->second.end()) {
      const std::string id{std::move(*item)};
      stock->second.erase(item);
      client.player.inventory.push_back(id);
      log_world("item_bought", client, {{"item", id}, {"npc", npc_id}});
      send_msg(client, std::format("OK bought={}\n", id));
      advance_quests(client, "BUY", npc_id);
      return;
    }
    // Also recover a vendor-homed item that was dropped in this vendor's room
    std::vector<std::string> &here{room_items[client.player.room]};
    auto dropped{find_item(here, command.payload)};
    if (dropped != here.end()) {
      const auto home{item_home.find(*dropped)};
      if (home != item_home.end() && home->second.vendor == npc_id) {
        const std::string id{std::move(*dropped)};
        here.erase(dropped);
        client.player.inventory.push_back(id);
        log_world("item_bought", client, {{"item", id}, {"npc", npc_id}});
        send_msg(client, std::format("OK bought={}\n", id));
        advance_quests(client, "BUY", npc_id);
        return;
      }
    }
  }
  send_msg(client, not_found);
}

// TRAIN <machine> (extension): use a machine of the room, by id or display
// name: it costs its "energy" in HP and gives its "xp".
void Server::train(Client &client, Command &command) {
  static constexpr std::string_view not_found{"ERR 404 MACHINE_NOT_FOUND\n"};
  static constexpr std::string_view tired{"ERR 409 NOT_ENOUGH_ENERGY\n"};
  static constexpr std::string_view in_combat{"ERR 411 IN_COMBAT\n"};
  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  if (!client.fight.npc_id.empty()) {
    send_msg(client, in_combat);
    return;
  }
  const json machines = world_data()
                            .value("rooms", json::object())
                            .value(client.player.room, json::object())
                            .value("machines", json::object());
  for (const auto &[id, machine] : machines.items()) {
    if (!iequals(id, command.payload) &&
        !iequals(machine.value("name", ""), command.payload)) {
      continue;
    }
    Player &player{client.player};
    const int energy{machine.value("energy", 0)};
    if (!player.hasEnergy(energy)) {
      send_msg(client, tired);
      return;
    }
    player.consumeEnergy(energy);
    player.addXp(machine.value("xp", 0));
    log_world("machine_used", client,
              {{"machine", id}, {"hp", player.getEnergy()}});
    send_msg(client, std::format("OK trained={}\n", id));
    advance_quests(client, "TRAIN", id);
    return;
  }
  send_msg(client, not_found);
}

// REST (extension): recover in a room that allows it (its "rest" value, the
// shower of the locker room): restores that many HP.
void Server::rest(Client &client, Command &command) {
  static constexpr std::string_view cannot_rest{"ERR 410 CANNOT_REST_HERE\n"};
  static constexpr std::string_view in_combat{"ERR 411 IN_COMBAT\n"};
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  if (!client.fight.npc_id.empty()) {
    send_msg(client, in_combat);
    return;
  }
  const int amount{world_data()
                       .value("rooms", json::object())
                       .value(client.player.room, json::object())
                       .value("rest", 0)};
  if (amount <= 0) {
    send_msg(client, cannot_rest);
    return;
  }
  Player &player{client.player};
  player.restoreEnergy(amount);
  log_world("player_rested", client, {{"hp", player.getEnergy()}});
  send_msg(client, std::format("OK hp={}\n", player.getEnergy()));
  advance_quests(client, "REST", client.player.room);
}

void Server::take(Client &client, Command &command) {
  static constexpr std::string_view not_found{"ERR 404 ITEM_NOT_FOUND\n"};
  if (command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::vector<std::string> &here{room_items[client.player.room]};
  auto item{find_item(here, command.payload)};
  if (item != here.end()) {
    std::string res{std::format("OK taken={}\n", *item)};
    log_world("item_taken", client, {{"item", *item}});
    client.player.inventory.push_back(std::move(*item));
    here.erase(item);
    send_msg(client, res);
    advance_quests(client, "TAKE", client.player.inventory.back());
    return;
  }
  // RFC clients have no BUY command: allow TAKE on a vendor's stock in the room
  const json room = world_data()
                        .value("rooms", json::object())
                        .value(client.player.room, json::object());
  for (const auto &npc : room.value("npcs", json::array())) {
    const std::string npc_id{npc.get<std::string>()};
    const auto stock{npc_stock.find(npc_id)};
    if (stock == npc_stock.end()) {
      continue;
    }
    auto stocked{find_item(stock->second, command.payload)};
    if (stocked == stock->second.end()) {
      continue;
    }
    const std::string id{std::move(*stocked)};
    stock->second.erase(stocked);
    client.player.inventory.push_back(id);
    log_world("item_taken", client, {{"item", id}, {"npc", npc_id}});
    send_msg(client, std::format("OK taken={}\n", id));
    advance_quests(client, "TAKE", id);
    advance_quests(client, "BUY", npc_id);
    return;
  }
  send_msg(client, not_found);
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

  // Include vendor stock in LOOK so RFC clients see obtainable items in the
  // room alongside dropped items.
  std::vector<std::string> visible_items{room_items[room_id]};
  for (const auto &npc : room.value("npcs", json::array())) {
    const auto stock{npc_stock.find(npc.get<std::string>())};
    if (stock != npc_stock.end()) {
      visible_items.insert(visible_items.end(), stock->second.begin(),
                           stock->second.end());
    }
  }

  nlohmann::ordered_json res{{"room",
                              {{"id", room_id},
                               {"name", room.value("name", "")},
                               {"description", room.value("description", "")},
                               {"exits", room.value("exits", json::object())}}},
                             {"players", players},
                             {"items", visible_items},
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
  // normally prevents). Progression follows: `xp` counts from the current
  // level, and the next level is reached at `xp_next` (XP resets on level up).
  const Player &player{client.player};
  const bool fighting{!client.fight.npc_id.empty()};
  nlohmann::ordered_json res{
      {"hp", player.getEnergy()},
      {"max_hp", player.getMaxEnergy()},
      {"status",
       fighting ? "combat" : (player.getEnergy() > 0 ? "healthy" : "ko")},
      {"level", player.getLevel()},
      {"xp", player.getXp()},
      {"xp_next", player.xpForNextLevel()}};
  if (fighting) {
    res["target"] = client.fight.npc_id;
    res["target_hp"] = client.fight.npc_hp;
  }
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
  const json &world{world_data()};
  if (client.fight.npc_id.empty() || !world.contains("npcs") ||
      !world["npcs"].contains(client.fight.npc_id)) {
    return nullptr;
  }
  return &world["npcs"][client.fight.npc_id];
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
  // progress, otherwise hand out the next one.
  const json *offered{nullptr};
  std::string_view status{"active"};
  for (const QuestProgress &taken : client.quests) {
    const json *data{find_quest(world, taken.id)};
    if (!taken.completed && data != nullptr &&
        data->value("giver", "") == npc_id) {
      offered = data;
      break;
    }
  }
  if (offered == nullptr) {
    offered = accept_next_quest(client, npc_id);
    status = "available";
    // Completed at once if the player already held what it asks for
    if (offered != nullptr) {
      const auto taken{std::ranges::find(
          client.quests, offered->value("id", ""), &QuestProgress::id)};
      if (taken != client.quests.end() && taken->completed) {
        status = "completed";
      }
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

// Accept the first quest of `giver` (world.json order) that the player has
// not accepted yet. Returns its data, or nullptr if there is none left.
const json *Server::accept_next_quest(Client &client,
                                      const std::string &giver) {
  const json &world{world_data()};
  if (!world.contains("quests")) {
    return nullptr;
  }
  for (const json &candidate : world["quests"]) {
    const std::string id{candidate.value("id", "")};
    if (candidate.value("giver", "") != giver ||
        std::ranges::find(client.quests, id, &QuestProgress::id) !=
            client.quests.end()) {
      continue;
    }
    client.quests.push_back(
        {.id = id, .progress = 0, .goal = candidate.value("count", 1)});
    log_world("quest_accepted", client, {{"quest", id}, {"npc", giver}});

    // A quest to obtain an item the player already holds (bought or taken
    // before the quest was given) counts those items at once.
    const int held{held_for_quest(client, candidate)};
    if (held > 0) {
      QuestProgress &quest{client.quests.back()};
      quest.progress = std::min(held, quest.goal);
      log_world(
          "quest_progress", client,
          {{"quest", id}, {"progress", quest.progress}, {"goal", quest.goal}});
      if (quest.progress >= quest.goal) {
        finish_quest(client, quest, candidate);
        accept_next_quest(client, giver); // `quest` is not used after this
      }
    }
    return &candidate;
  }
  return nullptr;
}

// How many items of the inventory a TAKE or BUY quest accepts: its target
// item (TAKE), or items from the stock of its target vendor (BUY).
int Server::held_for_quest(const Client &client, const json &quest) const {
  const std::string type{quest.value("type", "")};
  const std::string target{quest.value("target", "")};
  return static_cast<int>(std::ranges::count_if(
      client.player.inventory, [&](const std::string &item) {
        if (type == "TAKE") {
          return item == target;
        }
        const auto home{item_home.find(item)};
        return type == "BUY" && home != item_home.end() &&
               home->second.vendor == target;
      }));
}

// Mark a quest completed and give its reward
void Server::finish_quest(Client &client, QuestProgress &quest,
                          const json &data) {
  quest.completed = true;
  client.player.addXp(data.value("reward_xp", 0));
  log_world("quest_completed", client,
            {{"quest", quest.id}, {"reward_xp", data.value("reward_xp", 0)}});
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

// Called after a successful TALK, TAKE, ATTACK victory, BUY, TRAIN or REST:
// advance the player's active quests whose objective matches, and give the XP
// reward when one is completed. A giver's quests form a chain (world.json
// order): completing one starts the next, as QUEST <giver> would.
void Server::advance_quests(Client &client, std::string_view type,
                            std::string_view target) {
  const json &world{world_data()};
  std::vector<std::string> givers{}; // of the quests completed now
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
      finish_quest(client, quest, *data);
      givers.push_back(data->value("giver", ""));
    }
  }
  // After the loop: accepting a quest adds to client.quests
  for (const std::string &giver : givers) {
    accept_next_quest(client, giver);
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
