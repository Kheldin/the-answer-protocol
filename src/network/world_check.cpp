#include "network/world_check.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

using nlohmann::json;

namespace {

constexpr std::string_view START_ROOM{"reception"}; // also the respawn room
constexpr std::array<std::string_view, 6> QUEST_TYPES{"TALK", "TAKE",  "ATTACK",
                                                      "BUY",  "TRAIN", "REST"};

class Checker {
public:
  explicit Checker(const json &world) : _world{world} {}

  std::vector<WorldProblem> run() {
    if (!_world.is_object()) {
      add("", "the file must contain a JSON object");
      return std::move(_problems);
    }
    // Items and NPCs first: rooms and quests refer to them.
    check_items();
    check_npcs();
    check_rooms();
    check_stocks(); // after the rooms: an item is in one place only
    check_quests();
    return std::move(_problems);
  }

private:
  const json &_world;
  std::vector<WorldProblem> _problems{};
  std::unordered_set<std::string> _placed_npcs{};
  // item id -> "room <id>" or "npc <id>" (a stock): items are unique
  std::unordered_map<std::string, std::string> _placed_items{};
  std::unordered_set<std::string> _machines{};   // TRAIN targets
  std::unordered_set<std::string> _rest_rooms{}; // REST targets

  void add(std::string where, std::string problem) {
    _problems.push_back({std::move(where), std::move(problem)});
  }

  bool has(const char *section, const std::string &id) const {
    return _world.contains(section) && _world[section].is_object() &&
           _world[section].contains(id);
  }

  // The section `key` of the file, or nullptr if it is missing (a problem
  // only when `required`) or of the wrong type.
  const json *section(const char *key, json::value_t type, bool required) {
    if (!_world.contains(key)) {
      if (required) {
        add(key, "missing");
      }
      return nullptr;
    }
    const json &value{_world[key]};
    if (value.type() != type) {
      add(key, type == json::value_t::array ? "must be an array"
                                            : "must be an object");
      return nullptr;
    }
    return &value;
  }

  void optional_string(const json &object, const char *key,
                       const std::string &where) {
    if (object.contains(key) && !object[key].is_string()) {
      add(std::format("{}.{}", where, key), "must be a string");
    }
  }

  // A string that must be there and not be empty. Returns it, or "" after
  // reporting the problem.
  std::string required_string(const json &object, const char *key,
                              const std::string &where) {
    const std::string path{std::format("{}.{}", where, key)};
    if (!object.contains(key)) {
      add(path, "missing");
    } else if (!object[key].is_string()) {
      add(path, "must be a string");
    } else if (object[key].get<std::string>().empty()) {
      add(path, "must not be empty");
    } else {
      return object[key].get<std::string>();
    }
    return "";
  }

  // An integer in [min, INT_MAX] (the server reads it as an int).
  void integer(const json &object, const char *key, int min, bool required,
               const std::string &where) {
    const std::string path{std::format("{}.{}", where, key)};
    if (!object.contains(key)) {
      if (required) {
        add(path, "missing");
      }
      return;
    }
    const json &value{object[key]};
    // The parser stores non-negative integers as unsigned, others as signed
    bool in_range{false};
    if (value.is_number_unsigned()) {
      const std::uint64_t n{value.get<std::uint64_t>()};
      in_range = std::cmp_greater_equal(n, min) && n <= INT_MAX;
    } else if (value.is_number_integer()) {
      const std::int64_t n{value.get<std::int64_t>()};
      in_range = n >= min && n <= INT_MAX;
    }
    if (!in_range) {
      add(path, std::format("must be an integer of at least {}", min));
    }
  }

  // An array whose elements are all strings. Returns it, or nullptr if it is
  // missing (no problem) or broken (reported).
  const json *string_array(const json &object, const char *key,
                           const std::string &where) {
    if (!object.contains(key)) {
      return nullptr;
    }
    const json &value{object[key]};
    const std::string path{std::format("{}.{}", where, key)};
    if (!value.is_array()) {
      add(path, "must be an array");
      return nullptr;
    }
    bool ok{true};
    for (std::size_t i{0}; i < value.size(); ++i) {
      if (!value[i].is_string()) {
        add(std::format("{}[{}]", path, i), "must be a string");
        ok = false;
      }
    }
    return ok ? &value : nullptr;
  }

  void check_items() {
    const json *items{section("items", json::value_t::object, false)};
    if (items == nullptr) {
      return;
    }
    for (const auto &[id, item] : items->items()) {
      const std::string where{std::format("items.{}", id)};
      if (!item.is_object()) {
        add(where, "must be an object");
        continue;
      }
      optional_string(item, "name", where);
      // USE: a CONSUMABLE restores `value` HP, a BOOSTER raises the damage
      optional_string(item, "type", where);
      integer(item, "value", 0, false, where);
    }
  }

  void check_npcs() {
    const json *npcs{section("npcs", json::value_t::object, false)};
    if (npcs == nullptr) {
      return;
    }
    for (const auto &[id, npc] : npcs->items()) {
      const std::string where{std::format("npcs.{}", id)};
      if (!npc.is_object()) {
        add(where, "must be an object");
        continue;
      }
      optional_string(npc, "name", where);
      optional_string(npc, "description", where);
      string_array(npc, "dialogue", where);
      // Roles are free (subject V.1: "dialogue, quest-giver, enemy"...); the
      // server only gives a meaning to "enemy" (RFC 405 NPC_NOT_HOSTILE).
      optional_string(npc, "role", where);
      const bool enemy{npc.contains("role") && npc["role"] == "enemy"};
      // ATTACK needs an enemy's stats; other NPCs may have them too.
      if (!npc.contains("stats")) {
        if (enemy) {
          add(where + ".stats", "missing (required for an enemy)");
        }
        continue;
      }
      if (!npc["stats"].is_object()) {
        add(where + ".stats", "must be an object");
        continue;
      }
      integer(npc["stats"], "hp", 1, enemy, where + ".stats");
      integer(npc["stats"], "damage", 0, enemy, where + ".stats");
    }
  }

  void check_rooms() {
    const json *rooms{section("rooms", json::value_t::object, true)};
    if (rooms == nullptr) {
      return;
    }
    if (!rooms->contains(START_ROOM)) {
      add("rooms", std::format("no \"{}\" room (where players start and "
                               "respawn)",
                               START_ROOM));
    }
    for (const auto &[id, room] : rooms->items()) {
      const std::string where{std::format("rooms.{}", id)};
      if (!room.is_object()) {
        add(where, "must be an object");
        continue;
      }
      optional_string(room, "name", where);
      optional_string(room, "description", where);
      check_exits(room, where);
      check_machines(room, where);
      integer(room, "rest", 1, false, where);
      if (room.contains("rest")) {
        _rest_rooms.insert(id);
      }
      if (const json *npcs{string_array(room, "npcs", where)}) {
        for (std::size_t i{0}; i < npcs->size(); ++i) {
          const std::string npc{(*npcs)[i].get<std::string>()};
          if (!has("npcs", npc)) {
            add(std::format("{}.npcs[{}]", where, i),
                std::format("unknown NPC \"{}\"", npc));
          }
          _placed_npcs.insert(npc);
        }
      }
      if (const json *items{string_array(room, "items", where)}) {
        for (std::size_t i{0}; i < items->size(); ++i) {
          const std::string item{(*items)[i].get<std::string>()};
          const std::string path{std::format("{}.items[{}]", where, i)};
          if (!has("items", item)) {
            add(path, std::format("unknown item \"{}\"", item));
          } else if (auto [placed, added]{
                         _placed_items.try_emplace(item, "room " + id)};
                     !added) {
            add(path, std::format("item \"{}\" is already in \"{}\" "
                                  "(items are unique)",
                                  item, placed->second));
          }
        }
      }
    }
  }

  void check_exits(const json &room, const std::string &where) {
    if (!room.contains("exits")) {
      return;
    }
    if (!room["exits"].is_object()) {
      add(where + ".exits", "must be an object");
      return;
    }
    for (const auto &[direction, target] : room["exits"].items()) {
      const std::string path{std::format("{}.exits.{}", where, direction)};
      if (!target.is_string()) {
        add(path, "must be a string");
      } else if (!has("rooms", target.get<std::string>())) {
        add(path,
            std::format("unknown room \"{}\"", target.get<std::string>()));
      }
    }
  }

  // TRAIN <machine>: "machines" maps a machine id to its display name, the
  // energy it costs and the XP it gives.
  void check_machines(const json &room, const std::string &where) {
    if (!room.contains("machines")) {
      return;
    }
    if (!room["machines"].is_object()) {
      add(where + ".machines", "must be an object");
      return;
    }
    for (const auto &[id, machine] : room["machines"].items()) {
      const std::string path{std::format("{}.machines.{}", where, id)};
      if (!machine.is_object()) {
        add(path, "must be an object");
        continue;
      }
      optional_string(machine, "name", path);
      integer(machine, "energy", 0, false, path);
      integer(machine, "xp", 0, false, path);
      _machines.insert(id);
    }
  }

  // BUY <item>: a vendor's "stock" holds items like a room does, so an item
  // is in one room or one stock, never in two places (items are unique).
  void check_stocks() {
    if (!_world.contains("npcs") || !_world["npcs"].is_object()) {
      return;
    }
    for (const auto &[id, npc] : _world["npcs"].items()) {
      const std::string where{std::format("npcs.{}", id)};
      if (!npc.is_object()) {
        continue;
      }
      const json *stock{string_array(npc, "stock", where)};
      if (stock == nullptr) {
        continue;
      }
      if (!_placed_npcs.contains(id)) {
        add(where + ".stock", "the NPC is in no room: nobody can buy");
      }
      for (std::size_t i{0}; i < stock->size(); ++i) {
        const std::string item{(*stock)[i].get<std::string>()};
        const std::string path{std::format("{}.stock[{}]", where, i)};
        if (!has("items", item)) {
          add(path, std::format("unknown item \"{}\"", item));
        } else if (auto [placed,
                         added]{_placed_items.try_emplace(item, "npc " + id)};
                   !added) {
          add(path, std::format("item \"{}\" is already in \"{}\" "
                                "(items are unique)",
                                item, placed->second));
        }
      }
    }
  }

  void check_quests() {
    const json *quests{section("quests", json::value_t::array, false)};
    if (quests == nullptr) {
      return;
    }
    std::unordered_set<std::string> ids{};
    for (std::size_t i{0}; i < quests->size(); ++i) {
      const json &quest{(*quests)[i]};
      const std::string where{std::format("quests[{}]", i)};
      if (!quest.is_object()) {
        add(where, "must be an object");
        continue;
      }
      const std::string id{required_string(quest, "id", where)};
      if (!id.empty() && !ids.insert(id).second) {
        add(where + ".id", std::format("duplicate quest id \"{}\"", id));
      }
      optional_string(quest, "title", where);
      optional_string(quest, "description", where);
      integer(quest, "reward_xp", 0, false, where);
      integer(quest, "count", 1, false, where);

      // The giver hands out the quest (QUEST <npc>): it must be met somewhere
      const std::string giver{required_string(quest, "giver", where)};
      if (!giver.empty()) {
        check_npc_reference(giver, where + ".giver", false);
      }
      const std::string type{required_string(quest, "type", where)};
      if (!type.empty() &&
          std::ranges::find(QUEST_TYPES, type) == QUEST_TYPES.end()) {
        add(where + ".type",
            R"(must be "TALK", "TAKE", "ATTACK", "BUY", "TRAIN" or "REST")");
        continue;
      }
      const std::string target{required_string(quest, "target", where)};
      if (type.empty() || target.empty()) {
        continue;
      }
      if (type == "TAKE") {
        if (!has("items", target)) {
          add(where + ".target", std::format("unknown item \"{}\"", target));
        } else if (!_placed_items.contains(target) ||
                   !_placed_items.at(target).starts_with("room ")) {
          add(where + ".target",
              std::format("item \"{}\" is in no room", target));
        }
      } else if (type == "BUY") { // target: the vendor
        check_npc_reference(target, where + ".target", false);
        if (has("npcs", target) && !_world["npcs"][target].contains("stock")) {
          add(where + ".target",
              std::format(R"(NPC "{}" has no "stock")", target));
        }
      } else if (type == "TRAIN") { // target: a machine
        if (!_machines.contains(target)) {
          add(where + ".target",
              std::format("no room has the machine \"{}\"", target));
        }
      } else if (type == "REST") { // target: a room with "rest"
        if (!_rest_rooms.contains(target)) {
          add(where + ".target",
              std::format(R"(room "{}" does not exist or has no "rest")",
                          target));
        }
      } else {
        check_npc_reference(target, where + ".target", type == "ATTACK");
      }
    }
  }

  // A quest's NPC must exist, be in a room, and be an enemy for ATTACK, or
  // the quest could never be given or completed.
  void check_npc_reference(const std::string &npc, const std::string &where,
                           bool must_be_enemy) {
    if (!has("npcs", npc)) {
      add(where, std::format("unknown NPC \"{}\"", npc));
      return;
    }
    if (!_placed_npcs.contains(npc)) {
      add(where, std::format("NPC \"{}\" is in no room", npc));
    }
    const json &data{_world["npcs"][npc]};
    if (must_be_enemy && !(data.is_object() && data.contains("role") &&
                           data["role"] == "enemy")) {
      add(where, std::format("NPC \"{}\" is not an enemy", npc));
    }
  }
};

} // namespace

std::vector<WorldProblem> find_world_problems(const json &world) {
  return Checker{world}.run();
}
