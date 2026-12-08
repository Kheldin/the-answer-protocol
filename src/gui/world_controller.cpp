#include "gui/world_controller.hpp"
#include "gui/ui_font.hpp"
#include <algorithm>

namespace {

// A door: the zone of a room that uses it (player position), the RFC
// direction sent with MOVE, the room behind it and where the player appears
// there. The directions match the exits in data/world.json: the left door
// of the top wall goes west, the right one east.
struct Door {
  Rooms room;
  Rectangle zone;
  const char *direction;
  Rooms to;
  Vector2 arrival;
};

constexpr Door kDoors[] = {
    {Rooms::Reception,
     {150, 0, 120, 160},
     "west",
     Rooms::LockerRoom,
     {1650, 270}},
    {Rooms::Reception, {1650, 0, 200, 160}, "east", Rooms::Muscu, {100, 170}},
    {Rooms::Reception,
     {800, 900, 200, 180},
     "south",
     Rooms::Parking,
     {920, 300}},
    {Rooms::LockerRoom, {150, 0, 120, 160}, "west", Rooms::Pool, {1650, 270}},
    {Rooms::LockerRoom,
     {1650, 0, 200, 160},
     "east",
     Rooms::Reception,
     {200, 250}},
    {Rooms::Pool, {150, 0, 120, 160}, "west", Rooms::Climbing, {1650, 270}},
    {Rooms::Pool, {1650, 0, 200, 160}, "east", Rooms::LockerRoom, {220, 250}},
    {Rooms::Climbing, {150, 0, 120, 160}, "west", Rooms::Sauna, {1650, 270}},
    {Rooms::Climbing, {1650, 0, 200, 160}, "east", Rooms::Pool, {250, 180}},
    {Rooms::Sauna, {150, 0, 120, 160}, "west", Rooms::Massage, {1650, 270}},
    {Rooms::Sauna, {1550, 0, 200, 160}, "east", Rooms::Climbing, {180, 230}},
    {Rooms::Massage, {150, 0, 120, 160}, "west", Rooms::Cardio, {1650, 240}},
    {Rooms::Massage, {1550, 0, 200, 160}, "east", Rooms::Sauna, {180, 230}},
    {Rooms::Cardio, {0, 0, 70, 160}, "west", Rooms::Muscu, {1710, 180}},
    {Rooms::Cardio, {1650, 0, 200, 160}, "east", Rooms::Massage, {180, 250}},
    {Rooms::Muscu, {0, 0, 70, 160}, "west", Rooms::Reception, {1650, 270}},
    {Rooms::Muscu, {1650, 0, 200, 160}, "east", Rooms::Cardio, {80, 200}},
    {Rooms::Parking, {850, 0, 150, 260}, "north", Rooms::Reception, {900, 850}},
};

// Size of the player sprite: the backgrounds are not drawn at the same scale
float RoomScale(Rooms room) {
  switch (room) {
  case Rooms::Climbing:
  case Rooms::Sauna:
  case Rooms::Massage:
    return 0.8f;
  case Rooms::Parking:
    return 0.7f;
  default:
    return 0.6f;
  }
}

// Where the room's items (the first one, the others go right) and the other
// players are drawn: on the floor, where the player can walk. Cardio and
// muscu only have a narrow strip of floor.
struct Layout {
  Vector2 items;
  Vector2 players;
};

Layout RoomLayout(Rooms room) {
  switch (room) {
  case Rooms::Cardio:
    return {{800, 370}, {300, 205}};
  case Rooms::Muscu:
    return {{900, 345}, {1150, 180}};
  default:
    return {{700, 700}, {1000, 450}};
  }
}

} // namespace

void WorldController::Init(AssetManager &manager) {
  _manager = &manager;
  _playerTextures = manager.getPlayerTextures();
  _currentGuy = _playerTextures.at("guy_front");

  _buttonsTex = manager.getButtonsTextures();
  _bframeWidth = (float)_buttonsTex.width / 1.9f;
  _bframeHeight = (float)_buttonsTex.height / 3.0f;

  _rooms.emplace(Rooms::Reception, Room(manager.getReceptionTextures(),
                                        manager.getReceptionHitboxes()));
  _rooms.emplace(Rooms::LockerRoom, Room(manager.getLockerRoomTextures(),
                                         manager.getLockerRoomHitboxes()));
  _rooms.emplace(Rooms::Muscu,
                 Room(manager.getMuscuTextures(), manager.getMuscuHitboxes()));
  _rooms.emplace(Rooms::Cardio, Room(manager.getCardioTextures(),
                                     manager.getCardioHitboxes()));
  _rooms.emplace(Rooms::Pool,
                 Room(manager.getPoolTexture(), manager.getPoolHitboxes()));
  _rooms.emplace(Rooms::Climbing, Room(manager.getClimbingTexture(),
                                       manager.getClimbingHitboxes()));
  _rooms.emplace(Rooms::Sauna,
                 Room(manager.getSaunaTexture(), manager.getSaunaHitboxes()));
  _rooms.emplace(Rooms::Massage, Room(manager.getMassageTexture(),
                                      manager.getMassageHitboxes()));
  _rooms.emplace(Rooms::Parking, Room(manager.getParkingTexture(),
                                      manager.getParkingHitboxes()));

  // The NPCs are the ones of data/world.json, in the same rooms
  using Kind = WorldEvent::Kind;
  auto addSpot = [&](Rooms room, Kind kind, const std::string &target, float x,
                     float y) {
    _spots.push_back({room, kind, target, MakeButton(x, y)});
  };
  addSpot(Rooms::Reception, Kind::Npc, "receptionist", 1650, 570);
  addSpot(Rooms::Reception, Kind::Npc, "coach_shop", 1200, 120);
  addSpot(Rooms::Parking, Kind::Npc, "partner", 1650, 570);
  addSpot(Rooms::Muscu, Kind::Enemy, "sparring_partner", 600, 700);
  addSpot(Rooms::Cardio, Kind::Enemy, "cardio_queen", 1300, 450);
  addSpot(Rooms::Pool, Kind::Enemy, "pool_shark", 900, 650);
  addSpot(Rooms::Muscu, Kind::Machine, "press", 680, 110);
  addSpot(Rooms::Muscu, Kind::Machine, "bench", 200, 130);
  addSpot(Rooms::Cardio, Kind::Machine, "treadmill", 500, 450);
  addSpot(Rooms::LockerRoom, Kind::Shower, "", 50, 440);

  _scale = RoomScale(_currentRoom);
  _destRec = {VIRTUAL_WIDTH / 2.0f, VIRTUAL_HEIGHT / 2.0f, 0.0f, 0.0f};
}

// An E prompt at (x, y), usable from a large zone around it
InteractiveButton WorldController::MakeButton(float x, float y) const {
  const Rectangle pos = {x, y, _bframeWidth * 0.2f, _bframeHeight * 0.2f};
  const Rectangle zone = {pos.x - 250.0f, pos.y - 50.0f, pos.width + 350.0f,
                          pos.height + 280.0f};
  return InteractiveButton(pos, zone);
}

Rectangle WorldController::GetFeetHitbox(float x, float y) const {
  return {x + 5.0f, y + 172.0f, 70.0f, 20.0f};
}

const std::vector<Rectangle> &WorldController::Walls() const {
  return _rooms.at(_currentRoom).getHitboxes();
}

void WorldController::EnterRoom(Rooms room) {
  // Appear at the door between the two rooms, or else at any door of the
  // new room (after a respawn)
  Vector2 arrival = {VIRTUAL_WIDTH / 2.0f, VIRTUAL_HEIGHT / 2.0f};
  bool found = false;
  for (const Door &door : kDoors) {
    if (door.to == room && (!found || door.room == _currentRoom)) {
      arrival = door.arrival;
      found = true;
    }
  }
  _currentRoom = room;
  _destRec.x = arrival.x;
  _destRec.y = arrival.y;
  _scale = RoomScale(room);
  _currentGuy = _playerTextures.at("guy_front");
  _frameFaces = true;
  _inDoor = true; // never bounce back through a door on arrival
  _items.clear(); // until the LOOK reply
  _players.clear();
}

void WorldController::SetItems(const std::vector<std::string> &itemIds) {
  _items.clear();
  Vector2 pos = RoomLayout(_currentRoom).items;
  for (const std::string &id : itemIds) {
    const ItemMeta *meta = _manager->getItemMeta(id);
    const Rectangle button = {pos.x + 15.0f, pos.y - 45.0f, _bframeWidth * 0.2f,
                              _bframeHeight * 0.2f};
    const Rectangle zone = {pos.x - 60.0f, pos.y - 60.0f, 180.0f, 180.0f};
    _items.push_back({id, meta ? meta->texture : Texture2D{}, pos,
                      InteractiveButton(button, zone)});
    pos.x += 90.0f;
  }
}

void WorldController::SetPlayers(const std::vector<std::string> &usernames) {
  _players.clear();
  for (const std::string &username : usernames) {
    AddPlayer(username);
  }
}

void WorldController::AddPlayer(const std::string &username) {
  auto named = [&](const RemotePlayer &p) { return p.username == username; };
  if (std::ranges::any_of(_players, named)) {
    return;
  }
  // First free place in the row
  Vector2 pos = RoomLayout(_currentRoom).players;
  auto taken = [&](const RemotePlayer &p) { return p.pos.x == pos.x; };
  while (std::ranges::any_of(_players, taken)) {
    pos.x += 110.0f;
  }
  _players.push_back({username, pos});
}

void WorldController::RemovePlayer(const std::string &username) {
  std::erase_if(_players,
                [&](const RemotePlayer &p) { return p.username == username; });
}

WorldEvent WorldController::Update(bool canMove) {
  _framesCounter++;
  const Rectangle feet = GetFeetHitbox(_destRec.x, _destRec.y);
  WorldEvent event{};

  // E works on one thing at a time: the first one the player is near.
  // Items come first: their zone is small, so the player is right on them.
  bool busy = !canMove;
  for (auto item = _items.begin(); item != _items.end(); ++item) {
    const bool pressed = item->pickupButton.Update(feet, !busy);
    busy = busy || item->pickupButton.IsNear();
    if (pressed) {
      event = {WorldEvent::Kind::Item, item->id};
      _items.erase(item); // the next LOOK shows it again if TAKE fails
      break;
    }
  }
  for (Spot &spot : _spots) {
    const bool pressed =
        spot.button.Update(feet, !busy && spot.room == _currentRoom);
    busy = busy || spot.button.IsNear();
    if (pressed) {
      event = {spot.kind, spot.target};
    }
  }

  if (canMove) {
    Walk(Walls());
    // Walking into a door asks the server to move: the room changes when
    // it answers (EnterRoom)
    const Door *door = nullptr;
    for (const Door &d : kDoors) {
      if (d.room == _currentRoom &&
          CheckCollisionPointRec({_destRec.x, _destRec.y}, d.zone)) {
        door = &d;
      }
    }
    if (door == nullptr) {
      _inDoor = false;
    } else if (!_inDoor && event.kind == WorldEvent::Kind::None) {
      event = {WorldEvent::Kind::Door, door->direction};
      _inDoor = true;
    }
  }

  if (_framesCounter >= (60 / _framesSpeed)) {
    _framesCounter = 0;
    const int maxFrames = _frameFaces ? 2 : 3;
    if (_currentFrame >= maxFrames)
      _currentFrame = 0;
  }
  const int frames = _frameFaces ? 2 : 1;
  _frameRec.width = (float)_currentGuy.width / frames;
  _frameRec.height = (float)_currentGuy.height;
  _frameRec.x = _frameFaces ? ((float)_currentFrame * _frameRec.width) : 0.0f;
  _destRec.width = _frameRec.width * _scale;
  _destRec.height = _frameRec.height * _scale;
  return event;
}

// Arrow keys: move unless the feet would touch a wall
void WorldController::Walk(const std::vector<Rectangle> &walls) {
  if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_DOWN) ||
      IsKeyDown(KEY_UP)) {
    if (_framesCounter % 5 == 0)
      _currentFrame++;
  }
  auto blocked = [&](float x, float y) {
    const Rectangle future = GetFeetHitbox(x, y);
    return std::ranges::any_of(walls, [&](const Rectangle &wall) {
      return CheckCollisionRecs(future, wall);
    });
  };
  auto frame = [&](const char *a, const char *b, const char *c) {
    return _playerTextures.at(_currentFrame % 3 == 1   ? a
                              : _currentFrame % 3 == 2 ? b
                                                       : c);
  };

  if (IsKeyDown(KEY_RIGHT)) {
    if (!blocked(_destRec.x + _speed, _destRec.y) &&
        _destRec.x < VIRTUAL_WIDTH - 50)
      _destRec.x += _speed;
    _currentGuy = frame("guy_right1", "guy_right2", "guy_right3");
    _frameFaces = false;
  }
  if (IsKeyDown(KEY_LEFT)) {
    if (!blocked(_destRec.x - _speed, _destRec.y) && _destRec.x > 3)
      _destRec.x -= _speed;
    _currentGuy = frame("guy_left1", "guy_left2", "guy_left3");
    _frameFaces = false;
  }
  if (IsKeyDown(KEY_DOWN)) {
    if (!blocked(_destRec.x, _destRec.y + _speed) &&
        _destRec.y < VIRTUAL_HEIGHT - 170)
      _destRec.y += _speed;
    _currentGuy = _playerTextures.at("guy_front");
    _frameFaces = true;
  }
  if (IsKeyDown(KEY_UP)) {
    if (!blocked(_destRec.x, _destRec.y - _speed) && _destRec.y > 10)
      _destRec.y -= _speed;
    _currentGuy = _playerTextures.at("guy_back");
    _frameFaces = true;
  }
}

void WorldController::Draw(bool showHitboxes, bool hidePlayer) const {
  _rooms.at(_currentRoom).draw();
  if (showHitboxes) {
    for (const Rectangle &wall : Walls()) {
      DrawRectangleRec(wall, Fade(RED, 0.35f));
      DrawRectangleLinesEx(wall, 2.0f, RED);
    }
  }
  for (const Spot &spot : _spots) {
    if (spot.room == _currentRoom) {
      spot.button.Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    }
  }
  for (const WorldItem &item : _items) {
    DrawTextureEx(item.texture, item.pos, 0.0f, 0.25f, WHITE);
    item.pickupButton.Draw(_buttonsTex, _bframeWidth, _bframeHeight,
                           _cropOffset);
  }

  // The other players, tinted blue, with their name
  const Texture2D tex = _playerTextures.at("guy_front");
  for (const RemotePlayer &p : _players) {
    const Rectangle src = {0.0f, 0.0f, tex.width / 2.0f, (float)tex.height};
    const Rectangle dest = {p.pos.x, p.pos.y, src.width * _scale,
                            src.height * _scale};
    DrawTexturePro(tex, src, dest, {0.0f, 0.0f}, 0.0f, SKYBLUE);
    const int nameW = UiFont::Measure(p.username.c_str(), 18);
    const int nameX = (int)(p.pos.x + dest.width / 2) - nameW / 2;
    DrawRectangle(nameX - 6, (int)p.pos.y - 26, nameW + 12, 22,
                  Fade(BLACK, 0.7f));
    UiFont::Draw(p.username.c_str(), nameX, (int)p.pos.y - 23, 18, WHITE);
  }

  if (!hidePlayer) {
    DrawTexturePro(_currentGuy, _frameRec, _destRec, {0.0f, 0.0f}, 0.0f, WHITE);
  }
}
