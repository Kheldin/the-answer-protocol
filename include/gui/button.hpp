#pragma once

#include "raylib.h"
#include <string>
#include <utility>

class InteractiveButton {
public:
  InteractiveButton(Rectangle b, Rectangle zone, std::string text)
      : bounds(b), interactionZone(zone),
        dialogText(std::move(std::move(text))) {}
  void Update(Rectangle playerHitbox, bool inSameRoom);
  void Draw(Texture2D texture, float bframeWidth, float bframeHeight,
            float cropOffset);
  void DrawDialog(int screenWidth, int screenHeight);

  bool getIsTalking() const { return isTalking; }
  void setIsTalking(bool state) { isTalking = state; }
  // The NPC's words, as the server gives them (TALK)
  void setDialogText(std::string text) { dialogText = std::move(text); }

private:
  Rectangle bounds;
  Rectangle interactionZone;
  std::string dialogText;
  bool isNear{false};
  bool isTalking{false};
};