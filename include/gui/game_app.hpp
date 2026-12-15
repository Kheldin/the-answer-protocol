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
#include <map>
#include <memory>
#include <string>
#include <vector>

class JsonValue;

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

  // A command sent to the server. The server answers commands in order, one
  // OK or ERR line each (RFC): the oldest pending command is the one a reply
  // answers. Events (EVT) answer nothing.
  struct PendingCommand {
    std::string text;
    bool fromUser{false}; // its reply goes to the Logs tab
  };

  void sendCommand(const std::string &cmd, bool fromUser = false);
  bool waitForReply(std::string &line, double seconds);
  void pollServerMessages();
  void pushServerLog(const std::string &msg);
  void handleReply(const PendingCommand &command, const std::string &line);
  void handleError(const std::string &keyword, const std::string &line);
  void handleEvent(const std::string &line);
  void handleLook(const JsonValue &j);
  void handleInventory(const JsonValue &j);
  void handleStatus(const JsonValue &j);
  void handleQuests(const JsonValue &j);
  void handleCombat(const JsonValue &j);
  void handleTalk(const std::string &npc, const std::string &payload);
  bool isMovePending() const;
  std::string directionTo(const std::string &roomId) const;
  std::string npcIdFor(const std::string &target) const;
  static Rooms parseProtocolRoom(const std::string &roomName);
  static bool isKnownRoom(const std::string &roomName);

  void setupCanvas(int windowWidth, int windowHeight);
  void updateViewport(int windowWidth, int windowHeight);
  void drawScene();

  // Every position in the game is in canvas pixels, whatever the screen
  int _screenWidth{VIRTUAL_WIDTH};
  int _screenHeight{VIRTUAL_HEIGHT};
  int _windowWidth{0};
  int _windowHeight{0};
  float _canvasScale{1.0f};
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
  std::deque<PendingCommand> _pending;
  std::deque<std::string> _earlyEvents; // received during the handshake
  // room id -> its exits (direction -> room id), from LOOK: MOVE sends the
  // direction of the exit, as the RFC does
  std::map<std::string, std::map<std::string, std::string>> _knownExits;
  std::string _serverRoom{"reception"};    // the room of the last MOVE sent
  std::vector<std::string> _roomInfoLines; // exits, NPCs, items (LOOK)
  bool _askedFirstQuest{false};
  int _roomPlayersCount{1};
  int _serverPlayersCount{1};
  std::vector<std::string> _roomNpcIds;
  std::string _activeNpcDialogue;
};