#pragma once

#include "gui/asset_manager.hpp"
#include "gui/button.hpp"
#include "gui/game_types.hpp"
#include "gui/inventory.hpp"
#include "gui/mini_games.hpp"
#include "gui/quest_log.hpp"
#include "gui/room.hpp"
#include "player.hpp"
#include "raylib.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class WorldController {
public:
  void Init(AssetManager &manager, int screenWidth, int screenHeight);

  Rooms GetCurrentRoom() const { return _currentRoom; }
  float GetPlayerScale() const { return _scale; }
  Vector2 GetPlayerPos() const { return {_destRec.x, _destRec.y}; }
  float GetButtonFrameWidth() const { return _bframeWidth; }
  float GetButtonFrameHeight() const { return _bframeHeight; }
  float GetCropOffset() const { return _cropOffset; }
  bool IsTalking() const {
    return _npcButton->getIsTalking() || _showerButton->getIsTalking() ||
           _partnerButton->getIsTalking();
  }

  void Update(int screenWidth, int screenHeight, bool canInteract,
              const Player &player, MiniGames &miniGames,
              std::vector<WorldItem> &droppedItems, float &lowEnergyTimer,
              const MiniGames::CommandCallback &sendCmd);

  // The server says the player is in `room` (LOOK): go there if the screen
  // shows another room, without sending MOVE.
  void SyncRoom(Rooms room);
  // Show the server's TALK reply in the NPC's dialog. False if no button
  // of the screen is this NPC.
  bool ShowNpcDialogue(const std::string &npcId, const std::string &text);

  void DrawRoom(int screenWidth, int screenHeight) const;
  void DrawPlayerAndDialogs(int screenWidth, int screenHeight, bool hidePlayer,
                            bool drawDialogs) const;

private:
  static Rectangle GetFeetHitbox(float x, float y);
  void HandleRoomTransitions();
  void Respawn();

  std::unordered_map<std::string, Texture2D> _playerTextures;
  Texture2D _currentGuy{};
  Texture2D _buttonsTex{};
  float _bframeWidth{0.0f};
  float _bframeHeight{0.0f};
  float _cropOffset{3.0f};

  std::unique_ptr<Room> _reception, _lockerRoom, _muscu, _cardio, _pool,
      _climbing, _sauna, _massage, _parking;
  std::unique_ptr<InteractiveButton> _npcButton, _shopButton, _fightButton,
      _showerButton, _partnerButton;
  // One enemy per room, as in world.json: muscu, cardio, pool
  std::unique_ptr<InteractiveButton> _cardioFightButton, _poolFightButton;
  const AssetManager *_manager{nullptr};
  std::unique_ptr<InteractiveButton> _pressButton, _benchButton,
      _treadmillButton;

  Rooms _currentRoom{Rooms::Reception};
  Rooms _previousRoom{Rooms::Reception};
  bool _wasShowering{false};

  Rectangle _frameRec{};
  Rectangle _destRec{};
  bool _frameFaces{true};
  int _currentFrame{0};
  int _framesCounter{0};
  int _framesSpeed{8};
  float _speed{9.0f};
  float _scale{0.6f};
};