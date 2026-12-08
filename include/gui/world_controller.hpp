#pragma once

#include "gui/asset_manager.hpp"
#include "gui/button.hpp"
#include "gui/game_types.hpp"
#include "gui/room.hpp"
#include "raylib.h"
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

// What the player did in the room this frame. GameApp turns it into an RFC
// command (or a cosmetic animation).
struct WorldEvent {
  enum class Kind {
    None,
    Door,    // walked into a door: target = direction (MOVE)
    Npc,     // E near an NPC: target = npc id (TALK)
    Enemy,   // E near an enemy: target = npc id (fight screen, ATTACK)
    Item,    // E near an item: target = item id (TAKE)
    Machine, // E near a machine: target = "bench", "press" or "treadmill"
    Shower,  // E near the shower
  };
  Kind kind{Kind::None};
  std::string target{};
};

// The room on screen: background, walls, doors, things to use with E, the
// items and players the server says are here, and the player walking.
class WorldController {
public:
  void Init(AssetManager &manager);

  Rooms GetCurrentRoom() const { return _currentRoom; }

  // Show `room`, after the server confirmed it (MOVE reply, or LOOK after a
  // respawn). The player appears at the door they came through, if any.
  void EnterRoom(Rooms room);
  // The room's content, from the server's LOOK
  void SetItems(const std::vector<std::string> &itemIds);
  void SetPlayers(const std::vector<std::string> &usernames);
  void AddPlayer(const std::string &username);
  void RemovePlayer(const std::string &username);

  // Moves the player (if `canMove`) and reports what they did
  WorldEvent Update(bool canMove);
  void Draw(bool showHitboxes, bool hidePlayer) const;

private:
  // Something to use with E in a room: an NPC, an enemy, a machine, the
  // shower
  struct Spot {
    Rooms room;
    WorldEvent::Kind kind;
    std::string target;
    InteractiveButton button;
  };

  InteractiveButton MakeButton(float x, float y) const;
  Rectangle GetFeetHitbox(float x, float y) const;
  void Walk(const std::vector<Rectangle> &walls);
  const std::vector<Rectangle> &Walls() const;

  const AssetManager *_manager{nullptr};
  std::map<Rooms, Room> _rooms;
  std::vector<Spot> _spots;
  std::vector<WorldItem> _items;
  std::vector<RemotePlayer> _players;

  Rooms _currentRoom{Rooms::Reception};
  bool _inDoor{false}; // a door is used once per visit of its zone

  std::unordered_map<std::string, Texture2D> _playerTextures;
  Texture2D _currentGuy{};
  Texture2D _buttonsTex{};
  float _bframeWidth{0.0f};
  float _bframeHeight{0.0f};
  float _cropOffset{3.0f};

  Rectangle _frameRec{};
  Rectangle _destRec{};
  bool _frameFaces{true};
  int _currentFrame{0};
  int _framesCounter{0};
  int _framesSpeed{8};
  float _speed{9.0f};
  float _scale{0.6f};
};
