#include "gui/room.hpp"
#include "gui/game_types.hpp"

Room::Room(std::unordered_map<std::string, Texture2D> room_textures,
           std::vector<Rectangle> room_hitboxes)
    : textures(std::move(room_textures)), hitboxes(std::move(room_hitboxes)) {}

void Room::draw() const {
  auto bg_it = textures.find("background");
  if (bg_it != textures.end()) {
    const Texture2D bg = bg_it->second;
    const Rectangle source = {0.0f, 0.0f, (float)bg.width, (float)bg.height};
    const Rectangle dest = {0.0f, 0.0f, (float)VIRTUAL_WIDTH,
                            (float)VIRTUAL_HEIGHT};
    DrawTexturePro(bg, source, dest, {0.0f, 0.0f}, 0.0f, WHITE);
  }
}
