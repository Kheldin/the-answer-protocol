#include "gui/hud_renderer.hpp"
#include "gui/ui_font.hpp"
#include <algorithm>

namespace {

std::string Join(const std::vector<std::string> &names) {
  if (names.empty())
    return "nobody else";
  std::string text = names[0];
  for (size_t i = 1; i < names.size(); ++i)
    text += ", " + names[i];
  return text;
}

constexpr float kPanelX = 20.0f;
constexpr float kPanelY = 150.0f;
constexpr float kPanelW = 330.0f;

int LineCount(const std::string &text) {
  return 1 + static_cast<int>(std::ranges::count(text, '\n'));
}

void Panel(int x, int y, int w, int h, Color border) {
  const Rectangle r = {(float)x, (float)y, (float)w, (float)h};
  DrawRectangleRounded(r, 0.12f, 8, Fade(BLACK, 0.75f));
  DrawRectangleRoundedLinesEx(r, 0.12f, 8, 1.5f, border);
}

// A bar filled to value / max, with a label on it
void Bar(int x, int y, int w, int h, int value, int max, Color color,
         const char *label, Color textColor) {
  const float ratio =
      max > 0 ? std::clamp((float)value / (float)max, 0.0f, 1.0f) : 0.0f;
  DrawRectangle(x, y, w, h, DARKGRAY);
  DrawRectangle(x, y, (int)(w * ratio), h, color);
  DrawRectangleLines(x, y, w, h, WHITE);
  UiFont::Draw(label, x + 7, y + 3, h - 6, textColor);
}

} // namespace

void HudRenderer::DrawPlayerHud(const std::string &name,
                                const PlayerStats &stats) {
  const int x = 20;
  const int y = 20;
  const int w = 300;
  Panel(x, y, w, 115, Fade(WHITE, 0.4f));
  UiFont::Draw(name.c_str(), x + 15, y + 12, 22, WHITE);
  const char *level = TextFormat("LVL %d", stats.level);
  UiFont::Draw(level, x + w - UiFont::Measure(level, 22) - 15, y + 12, 22,
               GOLD);

  const float ratio = stats.maxHp > 0 ? (float)stats.hp / stats.maxHp : 0.0f;
  const Color hpColor = ratio > 0.5f ? GOLD : (ratio > 0.25f ? ORANGE : RED);
  Bar(x + 15, y + 46, w - 30, 22, stats.hp, stats.maxHp, hpColor,
      TextFormat("HP: %d / %d (%s)", stats.hp, stats.maxHp,
                 stats.status.c_str()),
      BLACK);
  Bar(x + 15, y + 78, w - 30, 18, stats.xp, stats.xpNext, SKYBLUE,
      TextFormat("XP: %d / %d", stats.xp, stats.xpNext), WHITE);
}

// Lines of text, and rows of buttons that wrap at the panel's edge. The
// first widget is the panel's background.
std::vector<PanelWidget> HudRenderer::RoomPanel(const RoomInfo &room) {
  const float left = kPanelX + 15.0f;
  const float right = kPanelX + kPanelW - 15.0f;
  std::vector<PanelWidget> widgets{
      {{kPanelX, kPanelY, kPanelW, 0}, "", "", 0, BLANK}};
  float x = left;
  float y = kPanelY + 12.0f;

  auto text = [&](const std::string &s, int size, Color color) {
    const std::string wrapped = UiFont::Wrap(s, size, (int)(right - left));
    const float h = LineCount(wrapped) * (size + 2.0f);
    widgets.push_back({{left, y, right - left, h}, wrapped, "", size, color});
    y += h + 8.0f;
  };
  auto label = [&](const std::string &s) { // starts a row of buttons
    x = left;
    widgets.push_back({{x, y + 4, 0, 18}, s, "", 15, LIGHTGRAY});
    x += UiFont::Measure(s.c_str(), 15) + 8.0f;
  };
  auto button = [&](const std::string &s, const std::string &command) {
    const float w = UiFont::Measure(s.c_str(), 15) + 16.0f;
    if (x + w > right) { // next line
      x = left + 20.0f;
      y += 28.0f;
    }
    widgets.push_back({{x, y, w, 24}, s, command, 15, WHITE});
    x += w + 6.0f;
  };
  auto endRow = [&]() { y += 32.0f; };

  text(room.name, 22, GOLD);
  text(room.description, 16, LIGHTGRAY);
  label("Exits:");
  for (const std::string &direction : room.exits)
    button(direction, "MOVE " + direction);
  endRow();
  if (!room.items.empty()) {
    label("Items:");
    for (const RoomInfo::Thing &item : room.items)
      button("TAKE " + item.name, "TAKE " + item.id);
    endRow();
  }
  for (const RoomInfo::Thing &npc : room.npcs) {
    label(npc.name);
    button("TALK", "TALK " + npc.id);
    if (npc.enemy)
      button("ATTACK", "FIGHT " + npc.id);
    else
      button("QUEST", "QUEST " + npc.id);
    endRow();
  }
  text("Players here: " + Join(room.players), 15, WHITE);
  widgets[0].rect.height = y - kPanelY;
  return widgets;
}

void HudRenderer::DrawRoomPanel(const std::vector<PanelWidget> &widgets) {
  const Rectangle frame = widgets[0].rect;
  Panel((int)frame.x, (int)frame.y, (int)frame.width, (int)frame.height,
        Fade(GOLD, 0.6f));
  const Vector2 mouse = GetMousePosition();
  for (size_t i = 1; i < widgets.size(); ++i) {
    const PanelWidget &w = widgets[i];
    if (!w.command.empty()) {
      const bool hover = CheckCollisionPointRec(mouse, w.rect);
      DrawRectangleRounded(w.rect, 0.3f, 6,
                           hover ? DARKBLUE : Fade(DARKGRAY, 0.9f));
      DrawRectangleRoundedLinesEx(w.rect, 0.3f, 6, 1.0f, Fade(WHITE, 0.5f));
    }
    const int pad = w.command.empty() ? 0 : 8;
    UiFont::Draw(w.text.c_str(), (int)w.rect.x + pad,
                 (int)w.rect.y + pad / 2 + 1, w.fontSize, w.color);
  }
}

void HudRenderer::DrawControlsBox(int screenHeight) {
  static const char *lines[] = {
      "[Arrows]  Move",
      "[E]       Talk, fight, take, use",
      "[F]       Ask for a quest (talking)",
      "[I]       Inventory (drop)",
      "[Q]       Quests",
      "[Enter]   Chat (/cmd: any command)",
      "[Tab]     Chat channel",
      "[J]       Join group (when invited)",
      "[L]       Server logs and walls",
      "[ESC]     Close / Quit",
  };
  const int w = 300;
  const int h = 40 + 21 * 10;
  const int x = 20;
  const int y = screenHeight - h - 20;
  Panel(x, y, w, h, Fade(WHITE, 0.4f));
  UiFont::Draw("CONTROLS", x + 15, y + 10, 18, YELLOW);
  for (int i = 0; i < 10; ++i)
    UiFont::Draw(lines[i], x + 15, y + 38 + i * 21, 15, LIGHTGRAY);
}

// A message for a few seconds, below the action bar
void HudRenderer::DrawNotice(int screenWidth, const std::string &text) {
  if (text.empty())
    return;
  const int w = UiFont::Measure(text.c_str(), 22);
  DrawRectangle(screenWidth / 2 - w / 2 - 15, 60, w + 30, 40,
                Fade(DARKBLUE, 0.9f));
  UiFont::Draw(text.c_str(), screenWidth / 2 - w / 2, 69, 22, WHITE);
}

void HudRenderer::DrawServerStats(int screenWidth, int roomPlayersCount,
                                  int serverPlayersCount,
                                  const std::string &channel,
                                  const std::string &group) {
  const int w = 340;
  const int x = screenWidth - w - 25;
  const int y = 130;
  Panel(x, y, w, 58, SKYBLUE);
  UiFont::Draw(TextFormat("ROOM: %d   SERVER: %d   GROUP: %s", roomPlayersCount,
                          serverPlayersCount,
                          group.empty() ? "none" : group.c_str()),
               x + 14, y + 10, 16, WHITE);
  UiFont::Draw(
      TextFormat("CHAT CHANNEL: [%s] (Tab to switch)", channel.c_str()), x + 14,
      y + 32, 14, GOLD);
}

void HudRenderer::DrawServerLogs(int screenWidth, int screenHeight,
                                 const std::deque<std::string> &logs,
                                 bool isChatOpen) {
  const int w = 460;
  const int h = 165;
  const int x = screenWidth - w - 20;
  const int y = isChatOpen ? (screenHeight - h - 245) : (screenHeight - h - 20);
  Panel(x, y, w, h, GRAY);
  UiFont::Draw("SERVER LOGS [L]", x + 12, y + 8, 15, SKYBLUE);
  int lineY = y + 30;
  for (const auto &entry : logs) {
    const std::string clipped =
        (entry.size() > 54) ? entry.substr(0, 51) + "..." : entry;
    UiFont::Draw(clipped.c_str(), x + 12, lineY, 14, LIGHTGRAY);
    lineY += 20;
  }
}
