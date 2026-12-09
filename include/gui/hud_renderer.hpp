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

  static void DrawServerStats(int screenWidth, int roomPlayersCount,
                              int serverPlayersCount,
                              const std::string &activeChannel);
  static void DrawServerLogs(int screenWidth, int screenHeight,
                             const std::deque<std::string> &logs,
                             bool isChatOpen);
};