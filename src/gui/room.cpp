#include "gui/room.hpp"
#include "raylib.h"

#include <utility>

Room::Room(std::unordered_map<std::string, Texture2D> room_textures,
           std::vector<Rectangle> room_hitboxes)
    : textures(std::move(room_textures)), hitboxes(std::move(room_hitboxes)) {}

void Room::draw() {
  auto bg_it = textures.find("background");
  if (bg_it != textures.end()) {
    Texture2D bg = bg_it->second;
    Rectangle source = {0.0f, 0.0f, (float)bg.width, (float)bg.height};
    Rectangle dest = {0.0f, 0.0f, (float)GetScreenWidth(),
                      (float)GetScreenHeight()};
    DrawTexturePro(bg, source, dest, {0.0f, 0.0f}, 0.0f, WHITE);
  }
}