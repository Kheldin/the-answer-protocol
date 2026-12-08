#pragma once

#include "gui/button.hpp"
#include "raylib.h"
#include <string>

// The game is designed for 1920x1080: backgrounds, hitboxes (world.json),
// buttons and positions all use these coordinates. It is drawn at this size
// and then scaled to the real screen (GameApp::Present), so it looks and
// collides the same on any monitor.
constexpr int VIRTUAL_WIDTH = 1920;
constexpr int VIRTUAL_HEIGHT = 1080;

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

// An item lying in the current room (from the server's LOOK)
struct WorldItem {
  std::string id; // the server's id, sent with TAKE
  Texture2D texture;
  Vector2 pos;
  InteractiveButton pickupButton;
};

// Another player in the current room. The protocol has no positions, so
// the GUI places them itself.
struct RemotePlayer {
  std::string username;
  Vector2 pos;
};

// The player's state, as the server's STATUS reply gives it
struct PlayerStats {
  int hp{100};
  int maxHp{100};
  int level{1};
  int xp{0};
  int xpNext{100};
  std::string status{"healthy"};
};

// Room ids used by the protocol (data/world.json)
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

inline Rooms roomFromProtocolName(const std::string &id) {
  for (Rooms r :
       {Rooms::LockerRoom, Rooms::Muscu, Rooms::Cardio, Rooms::Pool,
        Rooms::Climbing, Rooms::Sauna, Rooms::Massage, Rooms::Parking}) {
    if (roomToProtocolName(r) == id) {
      return r;
    }
  }
  return Rooms::Reception;
}
