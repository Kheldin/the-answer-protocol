#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// A problem found in data/world.json: where it is (a path such as
// "rooms.pool.exits.west" or "quests[2].target", empty for the whole file)
// and what is wrong.
struct WorldProblem {
  std::string where{};
  std::string problem{};
};

// Every problem of the parsed world.json that would make a command fail or
// misbehave (README "The world"): wrong types, exits to unknown rooms,
// unknown NPCs and items, broken quests, missing enemy stats. Empty when the
// world is usable. The server refuses to start otherwise.
std::vector<WorldProblem> find_world_problems(const nlohmann::json &world);
