#pragma once
#include "raylib.h"
#include <string>
#include <unordered_map>
#include <vector>

// A room's background and walls (hitboxes from data/world.json)
class Room {
public:
  Room(std::unordered_map<std::string, Texture2D> room_textures,
       std::vector<Rectangle> room_hitboxes);

  void draw() const;
  const std::vector<Rectangle> &getHitboxes() const { return hitboxes; }

private:
  std::unordered_map<std::string, Texture2D> textures{};
  std::vector<Rectangle> hitboxes{};
};
