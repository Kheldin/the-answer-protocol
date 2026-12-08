#pragma once
#include "gui/game_types.hpp"
#include "raylib.h"
#include <deque>
#include <string>
#include <vector>

// The current room, as the server's LOOK describes it
struct RoomInfo {
  struct Thing {
    std::string id;   // sent in commands
    std::string name; // shown
    bool enemy{false};
  };
  std::string name{"Reception"};
  std::string description{};
  std::vector<std::string> exits{}; // directions
  std::vector<Thing> items{};
  std::vector<Thing> npcs{};
  std::vector<std::string> players{}; // the other players
};

// A text or a button of the room panel. A button has a command: an RFC
// command, or FIGHT <npc> to open the fight screen.
struct PanelWidget {
  Rectangle rect;
  std::string text;
  std::string command;
  int fontSize;
  Color color;
};

// Panels drawn over the room
class HudRenderer {
public:
  static void DrawPlayerHud(const std::string &name, const PlayerStats &stats);
  // The room panel (left): its layout, used to draw it and to find the
  // button clicked
  static std::vector<PanelWidget> RoomPanel(const RoomInfo &room);
  static void DrawRoomPanel(const std::vector<PanelWidget> &widgets);
  static void DrawControlsBox(int screenHeight);
  static void DrawNotice(int screenWidth, const std::string &text);
  static void DrawServerStats(int screenWidth, int roomPlayersCount,
                              int serverPlayersCount,
                              const std::string &channel,
                              const std::string &group);
  static void DrawServerLogs(int screenWidth, int screenHeight,
                             const std::deque<std::string> &logs,
                             bool isChatOpen);
};
