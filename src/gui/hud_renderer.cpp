#include "gui/hud_renderer.hpp"

#include "gui/ui_font.hpp"
#include <algorithm>

void HudRenderer::DrawPlayerHud(const Player &player) {
  const int hudX = 20;
  const int hudY = 20;
  const int hudW = 300;
  const int hudH = 115;

  DrawRectangleRounded({(float)hudX, (float)hudY, (float)hudW, (float)hudH},
                       0.15f, 8, Fade(BLACK, 0.75f));
  DrawRectangleRoundedLinesEx(
      {(float)hudX, (float)hudY, (float)hudW, (float)hudH}, 0.15f, 8, 1.5f,
      Fade(WHITE, 0.4f));

  UiFont::Draw(player.getName().c_str(), hudX + 15, hudY + 12, 22, WHITE);
  const char *lvlText = TextFormat("LVL %d", player.getLevel());
  UiFont::Draw(lvlText, hudX + hudW - MeasureText(lvlText, 22) - 15, hudY + 12,
               22, GOLD);

  float energyRatio =
      (player.getMaxEnergy() > 0)
          ? (float)player.getEnergy() / (float)player.getMaxEnergy()
          : 0.0f;
  Color energyColor =
      (energyRatio > 0.5f) ? GOLD : ((energyRatio > 0.25f) ? ORANGE : RED);
  DrawRectangle(hudX + 15, hudY + 46, hudW - 30, 22, DARKGRAY);
  DrawRectangle(hudX + 15, hudY + 46, (int)((hudW - 30) * energyRatio), 22,
                energyColor);
  DrawRectangleLines(hudX + 15, hudY + 46, hudW - 30, 22, WHITE);
  UiFont::Draw(
      TextFormat("ENERGY: %d / %d", player.getEnergy(), player.getMaxEnergy()),
      hudX + 22, hudY + 49, 16, BLACK);

  int xpNeeded = player.getLevel() * 100;
  float xpRatio =
      (xpNeeded > 0) ? (float)player.getXp() / (float)xpNeeded : 0.0f;
  xpRatio = std::min(xpRatio, 1.0f);
  DrawRectangle(hudX + 15, hudY + 78, hudW - 30, 18, DARKGRAY);
  DrawRectangle(hudX + 15, hudY + 78, (int)((hudW - 30) * xpRatio), 18,
                SKYBLUE);
  DrawRectangleLines(hudX + 15, hudY + 78, hudW - 30, 18, WHITE);
  UiFont::Draw(TextFormat("XP: %d / %d", player.getXp(), xpNeeded), hudX + 22,
               hudY + 80, 14, WHITE);
}

void HudRenderer::DrawControlsBox(int screenHeight) {
  const int boxW = 275;
  const int boxH = 195;
  const int boxX = 20;
  const int boxY = screenHeight - boxH - 20;

  DrawRectangleRounded({static_cast<float>(boxX), static_cast<float>(boxY),
                        static_cast<float>(boxW), static_cast<float>(boxH)},
                       0.15f, 8, Fade(BLACK, 0.75f));
  DrawRectangleRoundedLinesEx(
      {static_cast<float>(boxX), static_cast<float>(boxY),
       static_cast<float>(boxW), static_cast<float>(boxH)},
      0.15f, 8, 1.5f, Fade(WHITE, 0.4f));

  UiFont::Draw("CONTROLS", boxX + 15, boxY + 10, 18, YELLOW);
  UiFont::Draw("[Arrows]  Move", boxX + 15, boxY + 38, 16, LIGHTGRAY);
  UiFont::Draw("[E/Enter] Interact", boxX + 15, boxY + 60, 16, LIGHTGRAY);
  UiFont::Draw("[I]       Inventory", boxX + 15, boxY + 82, 16, LIGHTGRAY);
  UiFont::Draw("[Q]       Quests / Tasks", boxX + 15, boxY + 104, 16,
               LIGHTGRAY);
  UiFont::Draw("[T]       Chat", boxX + 15, boxY + 126, 16, LIGHTGRAY);
  UiFont::Draw("[L]       Server Logs", boxX + 15, boxY + 148, 16, LIGHTGRAY);
  UiFont::Draw("[ESC]     Close / Quit", boxX + 15, boxY + 170, 16, LIGHTGRAY);
}

void HudRenderer::DrawLowEnergyWarning(int screenWidth, float timer) {
  if (timer <= 0.0f)
    return;
  const char *warn = "Not enough energy! Take a shower or use a supplement.";
  int wText = MeasureText(warn, 22);
  DrawRectangle(screenWidth / 2 - wText / 2 - 15, 150, wText + 30, 40,
                Fade(RED, 0.85f));
  UiFont::Draw(warn, screenWidth / 2 - wText / 2, 160, 22, WHITE);
}

void HudRenderer::DrawRemotePlayers(const std::vector<RemotePlayer> &players,
                                    Rooms currentRoom, Texture2D tex,
                                    float scale) {
  for (const auto &rp : players) {
    if (rp.room != currentRoom)
      continue;

    Rectangle rSrc = {0.0f, 0.0f, (float)tex.width / 2.0f, (float)tex.height};
    Rectangle rDest = {rp.pos.x, rp.pos.y, rSrc.width * scale,
                       rSrc.height * scale};
    DrawTexturePro(tex, rSrc, rDest, {0.0f, 0.0f}, 0.0f, SKYBLUE);

    int nameW = MeasureText(rp.username.c_str(), 18);
    DrawRectangle((int)(rp.pos.x + rDest.width / 2 - nameW / 2.0f - 6),
                  (int)(rp.pos.y - 26), nameW + 12, 22, Fade(BLACK, 0.7f));
    UiFont::Draw(rp.username.c_str(),
                 (int)(rp.pos.x + rDest.width / 2 - nameW / 2.0f),
                 (int)(rp.pos.y - 23), 18, WHITE);
  }
}

void HudRenderer::DrawServerStats(int screenWidth, int roomPlayersCount,
                                  int serverPlayersCount,
                                  const std::string &activeChannel) {
  const int w = 340;
  const int h = 58;
  const int x = screenWidth - w - 25;
  const int y = 130;

  DrawRectangleRounded({(float)x, (float)y, (float)w, (float)h}, 0.12f, 6,
                       Fade(BLACK, 0.75f));
  DrawRectangleRoundedLinesEx({(float)x, (float)y, (float)w, (float)h}, 0.12f,
                              6, 1.5f, SKYBLUE);

  UiFont::Draw(TextFormat("PLAYERS  Room: %d  |  Server: %d", roomPlayersCount,
                          serverPlayersCount),
               x + 14, y + 10, 16, WHITE);
  UiFont::Draw(
      TextFormat("CHAT CHANNEL: [%s] (Tab to switch)", activeChannel.c_str()),
      x + 14, y + 32, 14, GOLD);
}

void HudRenderer::DrawServerLogs(int screenWidth, int screenHeight,
                                 const std::deque<std::string> &logs,
                                 bool isChatOpen) {
  const int w = 460;
  const int h = 165;
  const int x = screenWidth - w - 20;
  const int y = isChatOpen ? (screenHeight - h - 245) : (screenHeight - h - 20);

  DrawRectangleRounded({static_cast<float>(x), static_cast<float>(y),
                        static_cast<float>(w), static_cast<float>(h)},
                       0.08f, 6, Fade(BLACK, 0.78f));
  DrawRectangleRoundedLinesEx({static_cast<float>(x), static_cast<float>(y),
                               static_cast<float>(w), static_cast<float>(h)},
                              0.08f, 6, 1.5f, GRAY);
  UiFont::Draw("SERVER LOGS [L]", x + 12, y + 8, 15, SKYBLUE);

  int lineY = y + 30;
  for (const auto &entry : logs) {
    std::string clipped =
        (entry.size() > 54) ? entry.substr(0, 51) + "..." : entry;
    UiFont::Draw(clipped.c_str(), x + 12, lineY, 14, LIGHTGRAY);
    lineY += 20;
  }
}
// Above the controls box (clear of the doors), in the HUD's style. The
// description is wrapped on word boundaries to the width of the box.
void HudRenderer::DrawRoomInfo(int screenHeight, const std::string &title,
                               const std::string &description,
                               const std::vector<std::string> &lines) {
  const int x = 20;
  const int w = 300;
  const int textW = w - 30;

  std::vector<std::string> descLines;
  std::string current;
  std::string word;
  auto flushWord = [&]() {
    if (word.empty())
      return;
    std::string candidate = current.empty() ? word : current + " " + word;
    if (!current.empty() && UiFont::Measure(candidate.c_str(), 14) > textW) {
      descLines.push_back(current);
      current = word;
    } else {
      current = candidate;
    }
    word.clear();
  };
  for (char c : description) {
    if (c == ' ')
      flushWord();
    else
      word.push_back(c);
  }
  flushWord();
  if (!current.empty())
    descLines.push_back(current);

  const int h = 42 + (static_cast<int>(descLines.size()) * 18) +
                (static_cast<int>(lines.size()) * 20);
  const int y = screenHeight - 195 - 20 - 10 - h; // controls box: 195 high
  DrawRectangleRounded({(float)x, (float)y, (float)w, (float)h}, 0.08f, 8,
                       Fade(BLACK, 0.75f));
  DrawRectangleRoundedLinesEx({(float)x, (float)y, (float)w, (float)h}, 0.08f,
                              8, 1.5f, Fade(WHITE, 0.4f));

  UiFont::Draw(title.c_str(), x + 15, y + 10, 20, YELLOW);
  int lineY = y + 38;
  for (const auto &line : descLines) {
    UiFont::Draw(line.c_str(), x + 15, lineY, 14, LIGHTGRAY);
    lineY += 18;
  }
  lineY += 4;
  for (const auto &line : lines) {
    std::string clipped = line;
    while (clipped.size() > 4 && UiFont::Measure(clipped.c_str(), 15) > textW)
      clipped = clipped.substr(0, clipped.size() - 4) + "...";
    UiFont::Draw(clipped.c_str(), x + 15, lineY, 15, WHITE);
    lineY += 20;
  }
}
