#pragma once

#include "gui/button.hpp"
#include "gui/item.hpp"
#include "raylib.h"

// The GUI was calibrated on a 1920x1080 screen: the walls (world.json
// "hitboxes"), buttons, spawn points and room exits are in those pixels. The
// game is drawn on a canvas of this size, then scaled to the real screen, so
// they line up on any monitor.
constexpr int VIRTUAL_WIDTH{1920};
constexpr int VIRTUAL_HEIGHT{1080};

enum class Rooms {
  Reception,
  LockerRoom,
  Muscu,
  Cardio,
  Pool,
  Climbing,
  Sauna,
  Massage,
  Parking
};

struct WorldItem {
  Rooms room;
  std::string name;
  ItemType type;
  Texture2D texture;
  int value;
  Vector2 pos;
  InteractiveButton pickupButton;
};

struct RemotePlayer {
  std::string username;
  Rooms room;
  Vector2 pos;
};

inline std::string roomToProtocolName(Rooms r) {
  switch (r) {
  case Rooms::Reception:
    return "reception";
  case Rooms::LockerRoom:
    return "locker_room";
  case Rooms::Muscu:
    return "muscu";
  case Rooms::Cardio:
    return "cardio";
  case Rooms::Pool:
    return "pool";
  case Rooms::Climbing:
    return "climbing";
  case Rooms::Sauna:
    return "sauna";
  case Rooms::Massage:
    return "massage";
  case Rooms::Parking:
    return "parking";
  }
  return "reception";
}