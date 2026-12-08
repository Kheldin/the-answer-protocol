#pragma once

#include "cli/cli.hpp"
#include "gui/asset_manager.hpp"
#include "gui/chat_box.hpp"
#include "gui/game_types.hpp"
#include "gui/hud_renderer.hpp"
#include "gui/inventory.hpp"
#include "gui/json_parser.hpp"
#include "gui/mini_games.hpp"
#include "gui/quest_log.hpp"
#include "gui/world_controller.hpp"
#include "raylib.h"
#include <deque>
#include <memory>
#include <string>
#include <vector>

// The GUI client. The server owns the game: the GUI acts only through RFC
// commands and shows what the replies and events say.
class GameApp {
public:
  bool Init(const std::string &ip, int port, const std::string &username);
  void Update(float dt);
  // Draw a frame at 1920x1080, then scale it to the screen
  void Present();
  void Shutdown();
  bool ShouldQuit() const { return _shouldQuit; }

private:
  // A button of the action bar: a command with no target
  struct Action {
    std::string label;
    std::string command;
  };

  // Network
  void Send(const std::string &command);
  void PollServer();
  void OnLine(const std::string &line);
  void OnReply(const std::string &command, const std::string &line);
  void OnError(const std::string &name, const std::string &arg,
               const std::string &line);
  void OnEvent(const std::string &line);
  void OnLook(const JsonValue &look);
  void OnStatus(const JsonValue &status);
  void OnFight(const std::string &action, const JsonValue &reply);

  // Player input
  void OnWorldEvent(const WorldEvent &event);
  std::vector<Action> Actions() const;
  void UpdateActionBar();
  void UpdateRoomPanel();
  void Notice(const std::string &text);
  void Log(const std::string &line);

  void Draw();
  void DrawActionBar() const;
  void DrawDialogue() const;
  void DrawModal(const std::string &title, const char *hint) const;

  std::unique_ptr<Cli> _cli;
  // Commands sent and not answered yet, oldest first: the server answers
  // each command with one OK or ERR line, in order.
  std::deque<std::string> _pending;
  bool _greeted{false};  // "OK hello proto=1" received
  bool _loggedIn{false}; // CONNECT succeeded
  std::string _username;

  AssetManager _manager;
  std::unique_ptr<Inventory> _inventory;
  QuestLog _questLog;
  ChatBox _chatBox;
  MiniGames _miniGames;
  WorldController _world;

  // What the server told us
  PlayerStats _stats;
  RoomInfo _room;
  int _serverPlayers{1};
  std::string _group;       // group id, empty when in no group
  std::string _invitedBy;   // leader of the last invite (J joins)
  std::string _dialogueNpc; // npc id of the dialogue shown
  std::string _dialogue;    // what the NPC said (TALK, QUEST)

  std::string _notice;
  float _noticeTimer{0.0f};
  std::string _fatal; // the game cannot go on: shown until ESC
  bool _showQuitConfirm{false};
  bool _showLogs{false};
  bool _shouldQuit{false};
  std::deque<std::string> _serverLogs;

  // Game coordinates, always VIRTUAL_WIDTH x VIRTUAL_HEIGHT
  int _screenWidth{VIRTUAL_WIDTH};
  int _screenHeight{VIRTUAL_HEIGHT};
  RenderTexture2D _frame{}; // the frame drawn at the virtual size
  float _frameScale{1.0f};
  Vector2 _frameOffset{0.0f, 0.0f}; // black bars when the ratio differs
};
