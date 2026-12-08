#pragma once

#include "raylib.h"

// An "E" prompt drawn at `bounds`. The player can use it while their feet
// are in `zone`.
class InteractiveButton {
public:
  InteractiveButton(Rectangle bounds, Rectangle zone)
      : _bounds(bounds), _zone(zone) {}

  // True on the frame E is pressed while the player is near it
  bool Update(Rectangle playerFeet, bool enabled);
  void Draw(Texture2D texture, float frameWidth, float frameHeight,
            float cropOffset) const;
  bool IsNear() const { return _isNear; }

private:
  Rectangle _bounds;
  Rectangle _zone;
  bool _isNear{false};
};
