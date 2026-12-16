#pragma once
#include "raylib.h"
#include <string>
#include <unordered_map>
#include <vector>

// One rendered gym room: its background texture and wall collision boxes.
class Room {
public:
  Room(std::unordered_map<std::string, Texture2D> room_textures,
       std::vector<Rectangle> room_hitboxes);

  void draw();

  std::vector<Rectangle> getHitboxes() { return hitboxes; }

private:
  std::unordered_map<std::string, Texture2D> textures{};
  std::vector<Rectangle> hitboxes{};
};