#pragma once

#include "cli/cli.hpp"
#include "gui/asset_manager.hpp"
#include "gui/chat_box.hpp"
#include "gui/game_types.hpp"
#include "gui/inventory.hpp"
#include "gui/mini_games.hpp"
#include "gui/quest_log.hpp"
#include "gui/world_controller.hpp"
#include "player.hpp"
#include "raylib.h"
#include <deque>
#include <memory>
#include <string>
#include <vector>

class GameApp {
public:
  bool Init(const std::string &ip = "127.0.0.1", int port = 8080,
            const std::string &username = "Antoine");
  void Update(float dt);
  void Draw();
  void Shutdown();

  void sendNetworkCommand(const std::string &cmd);
  void spawnDroppedItem(const std::string &rawName, Rooms room,
                        Vector2 dropPos);
  void upsertRemotePlayer(const std::string &username, Rooms room, Vector2 pos);
  void removeRemotePlayer(const std::string &username);
  ChatBox &getChatBox() { return _chatBox; }

  bool ShouldQuit() const { return _shouldQuit; }

private:
  std::string _roomTitle{"Reception"};
  std::string _roomDesc{"Hall principal de la salle de sport."};
  std::vector<std::string> _roomExits{"locker_room", "muscu", "parking"};

  void pollServerMessages();
  void pushServerLog(const std::string &msg);
  void handleJsonResponse(const std::string &jsonStr);
  static Rooms parseProtocolRoom(const std::string &roomName);

  void setupCanvas(int windowWidth, int windowHeight);
  void drawScene();

  // Every position in the game is in canvas pixels, whatever the screen
  int _screenWidth{VIRTUAL_WIDTH};
  int _screenHeight{VIRTUAL_HEIGHT};
  RenderTexture2D _canvas{};
  Rectangle _canvasDest{}; // where the canvas is drawn on the real screen
  bool _shouldQuit{false};
  bool _showQuitConfirm{false};
  bool _showLogs{false};

  AssetManager _manager;
  std::unique_ptr<Inventory> _inventory;
  std::unique_ptr<Cli> _cli;
  Player _player{"Antoine", 100};
  QuestLog _questLog;
  ChatBox _chatBox;
  MiniGames _miniGames;
  WorldController _world;

  std::vector<WorldItem> _droppedItems;
  std::vector<RemotePlayer> _otherPlayers;
  float _lowEnergyTimer{0.0f};

  std::deque<std::string> _serverLogs;
  std::string _chatChannel{"GLOBAL"};
  int _roomPlayersCount{1};
  int _serverPlayersCount{1};
  std::vector<std::string> _roomNpcIds;
  std::string _activeNpcDialogue;
};