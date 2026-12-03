#include "network/world.hpp"
#include "gui/json_parser.hpp"
#include <algorithm>
#include <cctype>

namespace {
std::string toLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}
} // namespace

bool World::loadFromFile(const std::string &path, Logger &logger) {
  JsonValue root;
  try {
    root = JsonValue::parseFile(path);
  } catch (const std::exception &e) {
    logger.log(LogLevel::Error, "Failed to parse world file {}: {}", path, e.what());
    return false;
  }

  if (!root.isObject()) {
    logger.log(LogLevel::Error, "Invalid root object in {}", path);
    return false;
  }

  _items.clear();
  _npcs.clear();
  _rooms.clear();
  _quests.clear();

  if (root.contains("items")) {
    for (const auto &[id, val] : root["items"].asObject()) {
      ItemData item;
      item.id = id;
      item.name = val["name"].asString(id);
      item.description = val["description"].asString();
      item.type = val["type"].asString("CONSUMABLE");
      item.value = val["value"].asInt(0);
      item.obtainable = val["obtainable"].asBool(true);
      _items[id] = std::move(item);
    }
  }

  if (root.contains("npcs")) {
    for (const auto &[id, val] : root["npcs"].asObject()) {
      NpcData npc;
      npc.id = id;
      npc.name = val["name"].asString(id);
      npc.role = val["role"].asString("dialogue");
      npc.description = val["description"].asString();
      if (val.contains("dialogue")) {
        for (const auto &line : val["dialogue"].asArray()) {
          npc.dialogue.push_back(line.asString());
        }
      }
      if (val.contains("stats")) {
        npc.hp = val["stats"]["hp"].asInt(50);
        npc.maxHp = npc.hp;
        npc.damage = val["stats"]["damage"].asInt(5);
      }
      _npcs[id] = std::move(npc);
    }
  }

  if (root.contains("rooms")) {
    for (const auto &[id, val] : root["rooms"].asObject()) {
      RoomData room;
      room.id = id;
      room.name = val["name"].asString(id);
      room.description = val["description"].asString();
      if (val.contains("exits")) {
        for (const auto &[dir, target] : val["exits"].asObject()) {
          room.exits[dir] = target.asString();
        }
      }
      if (val.contains("npcs")) {
        for (const auto &n : val["npcs"].asArray()) {
          room.npcs.push_back(n.asString());
        }
      }
      if (val.contains("items")) {
        for (const auto &it : val["items"].asArray()) {
          room.items.push_back(it.asString());
        }
      }
      _rooms[id] = std::move(room);
    }
  }

  if (root.contains("quests")) {
    for (const auto &qVal : root["quests"].asArray()) {
      QuestData q;
      q.id = qVal["id"].asString();
      q.title = qVal["title"].asString(q.id);
      q.description = qVal["description"].asString();
      q.type = qVal["type"].asString();
      q.target = qVal["target"].asString();
      q.rewardXp = qVal["reward_xp"].asInt(0);
      if (!q.id.empty()) {
        _quests[q.id] = std::move(q);
      }
    }
  }

  return validate(logger);
}

bool World::validate(Logger &logger) const {
  if (_rooms.empty()) {
    logger.log(LogLevel::Error, "World validation failed: no rooms defined");
    return false;
  }
  for (const auto &[roomId, room] : _rooms) {
    for (const auto &[dir, targetRoom] : room.exits) {
      (void)dir;
      if (_rooms.find(targetRoom) == _rooms.end()) {
        logger.log(LogLevel::Error, "Room '{}' exit points to unknown room '{}'", roomId, targetRoom);
        return false;
      }
    }
    for (const auto &itemId : room.items) {
      if (_items.find(itemId) == _items.end()) {
        logger.log(LogLevel::Error, "Room '{}' references unknown item '{}'", roomId, itemId);
        return false;
      }
    }
    for (const auto &npcId : room.npcs) {
      if (_npcs.find(npcId) == _npcs.end()) {
        logger.log(LogLevel::Error, "Room '{}' references unknown NPC '{}'", roomId, npcId);
        return false;
      }
    }
  }
  logger.log(LogLevel::Info, "World loaded ({} rooms, {} items, {} NPCs, {} quests)",
             _rooms.size(), _items.size(), _npcs.size(), _quests.size());
  return true;
}

RoomData *World::getRoom(const std::string &id) {
  auto it = _rooms.find(id);
  return (it != _rooms.end()) ? &it->second : nullptr;
}

const RoomData *World::getRoom(const std::string &id) const {
  auto it = _rooms.find(id);
  return (it != _rooms.end()) ? &it->second : nullptr;
}

NpcData *World::getNpc(const std::string &id) {
  auto it = _npcs.find(id);
  return (it != _npcs.end()) ? &it->second : nullptr;
}

const ItemData *World::getItem(const std::string &id) const {
  auto it = _items.find(id);
  return (it != _items.end()) ? &it->second : nullptr;
}

const QuestData *World::getQuest(const std::string &id) const {
  auto it = _quests.find(id);
  return (it != _quests.end()) ? &it->second : nullptr;
}

std::string World::resolveItemId(const std::string &idOrName) const {
  std::string query = toLower(idOrName);
  if (query.rfind("item.", 0) == 0) {
    query = query.substr(5);
  }
  if (_items.find(query) != _items.end()) {
    return query;
  }
  for (const auto &[id, item] : _items) {
    if (toLower(item.name) == query) {
      return id;
    }
  }
  return "";
}

std::string World::resolveNpcId(const std::string &idOrName) const {
  std::string query = toLower(idOrName);
  if (_npcs.find(query) != _npcs.end()) {
    return query;
  }
  for (const auto &[id, npc] : _npcs) {
    if (toLower(npc.name) == query) {
      return id;
    }
  }
  return "";
}