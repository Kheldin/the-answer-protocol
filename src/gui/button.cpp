#include "gui/button.hpp"

bool InteractiveButton::Update(Rectangle playerFeet, bool enabled) {
  _isNear = enabled && CheckCollisionRecs(playerFeet, _zone);
  return _isNear && IsKeyPressed(KEY_E);
}

void InteractiveButton::Draw(Texture2D texture, float frameWidth,
                             float frameHeight, float cropOffset) const {
  // Frame 3 of the sprite sheet when near (highlighted), frame 5 otherwise
  const int index = _isNear ? 3 : 5;
  const int col = index % 2;
  const int row = index / 2;
  const Rectangle source = {(col * frameWidth) + cropOffset, row * frameHeight,
                            frameWidth - cropOffset, frameHeight};
  DrawTexturePro(texture, source, _bounds, {0.0f, 0.0f}, 0.0f, WHITE);
}
