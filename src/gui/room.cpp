#include "gui/room.hpp"
#include "gui/game_types.hpp"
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
    // Drawn on the 1920x1080 canvas, like the hitboxes of world.json
    Rectangle dest = {0.0f, 0.0f, static_cast<float>(VIRTUAL_WIDTH),
                      static_cast<float>(VIRTUAL_HEIGHT)};
    DrawTexturePro(bg, source, dest, {0.0f, 0.0f}, 0.0f, WHITE);
  }
}