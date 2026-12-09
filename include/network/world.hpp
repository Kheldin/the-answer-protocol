#pragma once

#include "utils/logger.hpp"
#include <string>
#include <unordered_map>
#include <vector>

struct ItemData {
  std::string id{};
  std::string name{};
  std::string description{};
  std::string type{};
  int value{0};
  bool obtainable{true};
};

struct NpcData {
  std::string id{};
  std::string name{};
  std::string role{};
  std::string description{};
  std::vector<std::string> dialogue{};
  int hp{50};
  int maxHp{50};
  int damage{5};
  std::size_t dialogueIndex{0};
};

struct RoomData {
  std::string id{};
  std::string name{};
  std::string description{};
  std::unordered_map<std::string, std::string> exits{};
  std::vector<std::string> npcs{};
  std::vector<std::string> items{};
};

struct QuestData {
  std::string id{};
  std::string title{};
  std::string description{};
  std::string type{};
  std::string target{};
  int rewardXp{0};
};

class World {
public:
  bool loadFromFile(const std::string &path, Logger &logger);
  bool validate(Logger &logger) const;
  bool isLoaded() const { return !_rooms.empty(); }

  RoomData *getRoom(const std::string &id);
  const RoomData *getRoom(const std::string &id) const;
  NpcData *getNpc(const std::string &id);
  const ItemData *getItem(const std::string &id) const;
  const QuestData *getQuest(const std::string &id) const;
  const std::unordered_map<std::string, QuestData> &getQuests() const {
    return _quests;
  }

  std::string resolveItemId(const std::string &idOrName) const;
  std::string resolveNpcId(const std::string &idOrName) const;

private:
  std::unordered_map<std::string, ItemData> _items{};
  std::unordered_map<std::string, NpcData> _npcs{};
  std::unordered_map<std::string, RoomData> _rooms{};
  std::unordered_map<std::string, QuestData> _quests{};
};