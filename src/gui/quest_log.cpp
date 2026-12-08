#include "gui/quest_log.hpp"
#include "gui/ui_font.hpp"
#include <cctype>

namespace {

// "register_gym" -> "Register gym"
std::string Title(std::string id) {
  for (char &c : id) {
    if (c == '_')
      c = ' ';
  }
  if (!id.empty())
    id[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(id[0])));
  return id;
}

} // namespace

QuestLog::Quest *QuestLog::Find(const std::string &id) {
  for (Quest &quest : _quests) {
    if (quest.id == id)
      return &quest;
  }
  return nullptr;
}

void QuestLog::OnQuest(const JsonValue &quest) {
  const std::string id = quest["quest_id"].asString();
  Quest *known = Find(id);
  if (known == nullptr) {
    _quests.push_back({id, "", "", false, ""});
    known = &_quests.back();
  }
  known->description = quest["description"].asString();
  known->reward = quest["reward"].asString();
}

// The server's list is the truth: keep only its quests, in its order
void QuestLog::OnQuests(const JsonValue &list) {
  std::vector<Quest> quests;
  for (const JsonValue &entry : list.asArray()) {
    Quest quest{entry["quest_id"].asString(), "", "", false, ""};
    if (const Quest *known = Find(quest.id)) {
      quest = *known;
    }
    quest.completed = (entry["status"].asString() == "completed");
    quest.progress = entry["progress"].asString();
    quests.push_back(quest);
  }
  _quests = std::move(quests);
  if (_selected >= static_cast<int>(_quests.size()))
    _selected = 0;
}

Rectangle QuestLog::Panel(int screenWidth, int screenHeight) const {
  const float w = 820.0f;
  const float h = 580.0f;
  return {(screenWidth - w) / 2.0f, (screenHeight - h) / 2.0f, w, h};
}

Rectangle QuestLog::Row(const Rectangle &panel, size_t index) const {
  return {panel.x + 30.0f, panel.y + 75.0f + index * 58.0f, 320.0f, 50.0f};
}

void QuestLog::Update(Vector2 mousePos, int screenWidth, int screenHeight) {
  if (!_isOpen)
    return;
  if (IsKeyPressed(KEY_ESCAPE)) {
    SetOpen(false);
    return;
  }
  if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    return;
  const Rectangle panel = Panel(screenWidth, screenHeight);
  for (size_t i = 0; i < _quests.size(); ++i) {
    if (CheckCollisionPointRec(mousePos, Row(panel, i)))
      _selected = static_cast<int>(i);
  }
}

void QuestLog::DrawJournal(int screenWidth, int screenHeight) const {
  if (!_isOpen)
    return;
  DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.55f));
  const Rectangle panel = Panel(screenWidth, screenHeight);
  DrawRectangleRounded(panel, 0.04f, 8, {28, 30, 38, 245});
  DrawRectangleRoundedLinesEx(panel, 0.04f, 8, 2.0f, LIGHTGRAY);
  UiFont::Draw("QUEST LOG [Q / ESC]", (int)panel.x + 30, (int)panel.y + 22, 24,
               WHITE);

  if (_quests.empty()) {
    UiFont::Draw("No quest yet. Talk to someone [E], then ask for a quest "
                 "[F].",
                 (int)panel.x + 30, (int)panel.y + 90, 20, LIGHTGRAY);
    return;
  }
  for (size_t i = 0; i < _quests.size(); ++i) {
    const Quest &q = _quests[i];
    const Rectangle row = Row(panel, i);
    const bool selected = static_cast<int>(i) == _selected;
    DrawRectangleRec(row, selected ? Color{65, 85, 125, 255}
                                   : Color{42, 45, 55, 255});
    DrawRectangleLinesEx(row, selected ? 2.5f : 1.0f, selected ? YELLOW : GRAY);
    UiFont::Draw(Title(q.id).c_str(), (int)row.x + 12, (int)row.y + 16, 18,
                 q.completed ? GREEN : WHITE);
  }

  DrawLine((int)panel.x + 370, (int)panel.y + 75, (int)panel.x + 370,
           (int)(panel.y + panel.height) - 25, GRAY);
  const Quest &q = _quests[_selected];
  const int x = (int)panel.x + 390;
  UiFont::Draw(Title(q.id).c_str(), x, (int)panel.y + 85, 24, YELLOW);
  UiFont::Draw(q.completed ? "COMPLETED" : "IN PROGRESS", x, (int)panel.y + 120,
               16, q.completed ? GREEN : ORANGE);
  UiFont::Draw(UiFont::Wrap(q.description, 18, 400).c_str(), x,
               (int)panel.y + 160, 18, RAYWHITE);
  if (!q.completed) {
    UiFont::Draw(TextFormat("Progress: %s", q.progress.c_str()), x,
                 (int)panel.y + 320, 20, WHITE);
  }
  if (!q.reward.empty()) {
    UiFont::Draw(TextFormat("Reward: %s", q.reward.c_str()), x,
                 (int)panel.y + 350, 20, GOLD);
  }
}

// The first active quest, top right
void QuestLog::DrawTracker(int screenWidth) const {
  const Quest *current = nullptr;
  for (const Quest &q : _quests) {
    if (!q.completed) {
      current = &q;
      break;
    }
  }
  const float w = 340.0f;
  const float h = 95.0f;
  const float x = screenWidth - w - 25.0f;
  const float y = 25.0f;
  DrawRectangleRounded({x, y, w, h}, 0.1f, 6, Fade(BLACK, 0.65f));
  DrawRectangleRoundedLinesEx({x, y, w, h}, 0.1f, 6, 1.5f,
                              current ? GOLD : GREEN);
  UiFont::Draw("CURRENT QUEST [Q]", (int)x + 15, (int)y + 10, 14, GOLD);
  if (current != nullptr) {
    UiFont::Draw(Title(current->id).c_str(), (int)x + 15, (int)y + 32, 18,
                 WHITE);
    UiFont::Draw(TextFormat("Progress: %s", current->progress.c_str()),
                 (int)x + 15, (int)y + 60, 16, LIGHTGRAY);
  } else if (_quests.empty()) {
    UiFont::Draw("None: talk to someone [E],\nthen ask for a quest [F]",
                 (int)x + 15, (int)y + 34, 16, LIGHTGRAY);
  } else {
    UiFont::Draw("All quests completed!", (int)x + 15, (int)y + 45, 18, GREEN);
  }
}
