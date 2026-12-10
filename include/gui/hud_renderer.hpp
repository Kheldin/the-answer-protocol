#pragma once
#include "gui/game_types.hpp"
#include "player.hpp"
#include "raylib.h"
#include <deque>
#include <string>
#include <vector>

class HudRenderer {
public:
  static void DrawPlayerHud(const Player &player);
  static void DrawControlsBox(int screenHeight);
  static void DrawLowEnergyWarning(int screenWidth, float timer);
  static void DrawRemotePlayers(const std::vector<RemotePlayer> &players,
                                Rooms currentRoom, Texture2D tex, float scale);

  // The room the server describes (LOOK): name, description, then `lines`
  // (exits, NPCs, items). Just above the controls box.
  static void DrawRoomInfo(int screenHeight, const std::string &title,
                           const std::string &description,
                           const std::vector<std::string> &lines);
  static void DrawServerStats(int screenWidth, int roomPlayersCount,
                              int serverPlayersCount,
                              const std::string &activeChannel);
  static void DrawServerLogs(int screenWidth, int screenHeight,
                             const std::deque<std::string> &logs,
                             bool isChatOpen);
};