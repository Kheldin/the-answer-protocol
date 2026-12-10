#include "gui/quest_log.hpp"

#include "gui/ui_font.hpp"
#include <algorithm>
#include <iterator>
#include <utility>

// The titles and texts of the quests of data/world.json, in its order. All
// start locked: the server says which ones the player has (Sync).
QuestLog::QuestLog() : _trackedIndex(0), _selectedIndex(0) {
  AddQuest(Quest(
      "register_gym", "0. Gym Registration",
      "Talk to the receptionist at the front desk\nto register at the gym.", 1,
      QuestStatus::AVAILABLE));
  AddQuest(Quest("protein_up", "1. Fuel the Machine",
                 "Buy Whey Protein or Creatine\nfrom the reception shop.", 1,
                 QuestStatus::AVAILABLE));
  AddQuest(Quest("use_bench", "2. Chest Pump",
                 "Use the bench press machine\nin the Muscu room.", 1,
                 QuestStatus::AVAILABLE));
  AddQuest(Quest("use_press", "3. Leg Day",
                 "Use the leg press machine\nin the Muscu room.", 1,
                 QuestStatus::AVAILABLE));
  AddQuest(Quest("use_treadmill", "4. Endurance Run",
                 "Use the treadmill\nin the Cardio room.", 1,
                 QuestStatus::AVAILABLE));
  AddQuest(Quest("take_shower", "5. Post-Workout Shower",
                 "Take a shower in the Locker Room\nto recover energy.", 1,
                 QuestStatus::AVAILABLE));
  AddQuest(Quest("heavy_weight", "6. Iron Challenger",
                 "Defeat the sparring partner\nin the Muscu room.", 1,
                 QuestStatus::AVAILABLE));
}

void QuestLog::Toggle() { _isOpen = !_isOpen; }

bool QuestLog::IsOpen() const { return _isOpen; }

void QuestLog::SetOpen(bool open) { _isOpen = open; }

void QuestLog::AddQuest(const Quest &quest) { _quests.push_back(quest); }

void QuestLog::Sync(const std::vector<ServerQuest> &quests) {
  for (Quest &quest : _quests) {
    quest.setState(QuestStatus::AVAILABLE, 0, quest.getTargetProgress());
  }
  for (const ServerQuest &server : quests) {
    auto known{std::ranges::find(_quests, server.id, &Quest::getId)};
    if (known == _quests.end()) {
      _quests.emplace_back(server.id, server.id, "", server.goal);
      known = std::prev(_quests.end());
    }
    known->setState(server.status, server.progress, server.goal);
  }

  // Track the first quest in progress, or the last completed one ("All
  // tasks completed!")
  _trackedIndex = -1;
  for (size_t i = 0; i < _quests.size(); ++i) {
    if (_quests[i].getStatus() == QuestStatus::IN_PROGRESS) {
      _trackedIndex = static_cast<int>(i);
      break;
    }
    if (_quests[i].getStatus() == QuestStatus::COMPLETED) {
      _trackedIndex = static_cast<int>(i);
    }
  }
  if (_selectedIndex < 0 ||
      std::cmp_greater_equal(_selectedIndex, _quests.size()) ||
      _quests[_selectedIndex].getStatus() == QuestStatus::AVAILABLE) {
    _selectedIndex = _trackedIndex;
  }
}

void QuestLog::SetDescription(const std::string &id,
                              const std::string &description) {
  auto known{std::ranges::find(_quests, id, &Quest::getId)};
  if (known != _quests.end() && known->getDescription().empty()) {
    Quest updated(id, known->getTitle(), description,
                  known->getTargetProgress());
    updated.setState(known->getStatus(), known->getCurrentProgress(),
                     known->getTargetProgress());
    *known = std::move(updated);
  }
}

std::string QuestLog::Update(Vector2 mousePos, int screenWidth,
                             int screenHeight) {
  if (!_isOpen)
    return "";

  if (IsKeyPressed(KEY_ESCAPE)) {
    SetOpen(false);
    return "";
  }

  const float panelW = 820.0f;
  const float panelH = 580.0f;
  const float panelX = (static_cast<float>(screenWidth) - panelW) / 2.0f;
  const float panelY = (static_cast<float>(screenHeight) - panelH) / 2.0f;

  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    for (size_t i = 0; i < _quests.size(); ++i) {
      if (_quests[i].getStatus() == QuestStatus::AVAILABLE)
        continue;

      Rectangle rowRec = {panelX + 30.0f, panelY + 75.0f + i * 58.0f, 320.0f,
                          50.0f};
      if (CheckCollisionPointRec(mousePos, rowRec)) {
        _selectedIndex = static_cast<int>(i);
        return "";
      }
    }
  }

  return "";
}

void QuestLog::DrawJournal(int screenWidth, int screenHeight) const {
  if (!_isOpen)
    return;

  DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.55f));

  const float panelW = 820.0f;
  const float panelH = 580.0f;
  const float panelX = (screenWidth - panelW) / 2.0f;
  const float panelY = (screenHeight - panelH) / 2.0f;

  DrawRectangleRounded({panelX, panelY, panelW, panelH}, 0.04f, 8,
                       {28, 30, 38, 245});
  DrawRectangleRoundedLinesEx({panelX, panelY, panelW, panelH}, 0.04f, 8, 2.0f,
                              LIGHTGRAY);
  UiFont::Draw("QUEST LOG [Q / ESC]", static_cast<int>(panelX + 30),
               static_cast<int>(panelY + 22), 24, WHITE);

  for (size_t i = 0; i < _quests.size(); ++i) {
    const Quest &q = _quests[i];
    Rectangle rowRec = {panelX + 30.0f, panelY + 75.0f + i * 58.0f, 320.0f,
                        50.0f};

    bool isLocked = (q.getStatus() == QuestStatus::AVAILABLE);
    bool isSelected = (!isLocked && std::cmp_equal(i, _selectedIndex));
    bool isTracked = (q.getStatus() == QuestStatus::IN_PROGRESS);

    DrawRectangleRec(rowRec, isLocked ? Color{32, 34, 42, 255}
                                      : (isSelected ? Color{65, 85, 125, 255}
                                                    : Color{42, 45, 55, 255}));
    DrawRectangleLinesEx(rowRec, isSelected ? 2.5f : 1.0f,
                         isSelected ? YELLOW : (isLocked ? DARKGRAY : GRAY));

    if (isLocked) {
      UiFont::Draw("??? (Locked)", static_cast<int>(rowRec.x + 12),
                   static_cast<int>(rowRec.y + 16), 18, DARKGRAY);
    } else {
      Color titleColor =
          (q.getStatus() == QuestStatus::COMPLETED) ? GREEN : WHITE;
      std::string label = (isTracked ? "> " : "") + q.getTitle();
      UiFont::Draw(label.c_str(), static_cast<int>(rowRec.x + 12),
                   static_cast<int>(rowRec.y + 16), 18, titleColor);
    }
  }

  DrawLine(static_cast<int>(panelX + 370), static_cast<int>(panelY + 75),
           static_cast<int>(panelX + 370),
           static_cast<int>(panelY + panelH - 25), GRAY);

  if (_selectedIndex >= 0 && std::cmp_less(_selectedIndex, _quests.size())) {
    const Quest &selected = _quests[_selectedIndex];
    if (selected.getStatus() != QuestStatus::AVAILABLE) {
      float detailX = panelX + 390.0f;

      UiFont::Draw(selected.getTitle().c_str(), static_cast<int>(detailX),
                   static_cast<int>(panelY + 85), 24, YELLOW);

      const char *statusText = (selected.getStatus() == QuestStatus::COMPLETED)
                                   ? "COMPLETED"
                                   : "IN PROGRESS";
      Color statusColor =
          (selected.getStatus() == QuestStatus::COMPLETED) ? GREEN : ORANGE;
      UiFont::Draw(statusText, static_cast<int>(detailX),
                   static_cast<int>(panelY + 120), 16, statusColor);

      UiFont::Draw(selected.getDescription().c_str(), static_cast<int>(detailX),
                   static_cast<int>(panelY + 160), 18, RAYWHITE);

      UiFont::Draw(
          TextFormat("Progress: %d / %d", selected.getCurrentProgress(),
                     selected.getTargetProgress()),
          static_cast<int>(detailX), static_cast<int>(panelY + 320), 20, WHITE);
    }
  }
}

void QuestLog::DrawTracker(int screenWidth) const {
  if (_trackedIndex < 0 ||
      std::cmp_greater_equal(_trackedIndex, _quests.size()))
    return;

  const Quest &q = _quests[_trackedIndex];
  if (q.getStatus() == QuestStatus::AVAILABLE)
    return;

  const float boxW = 340.0f;
  const float boxH = 95.0f;
  const float boxX = screenWidth - boxW - 25.0f;
  const float boxY = 25.0f;

  DrawRectangleRounded({boxX, boxY, boxW, boxH}, 0.1f, 6, Fade(BLACK, 0.65f));
  DrawRectangleRoundedLinesEx({boxX, boxY, boxW, boxH}, 0.1f, 6, 1.5f,
                              q.isCompleted() ? GREEN : GOLD);

  UiFont::Draw("CURRENT TASK [Q]", static_cast<int>(boxX + 15),
               static_cast<int>(boxY + 10), 14, GOLD);
  UiFont::Draw(q.getTitle().c_str(), static_cast<int>(boxX + 15),
               static_cast<int>(boxY + 32), 18, WHITE);

  if (q.isCompleted()) {
    UiFont::Draw("All tasks completed!", static_cast<int>(boxX + 15),
                 static_cast<int>(boxY + 60), 16, GREEN);
  } else {
    UiFont::Draw(TextFormat("Progress: %d / %d", q.getCurrentProgress(),
                            q.getTargetProgress()),
                 static_cast<int>(boxX + 15), static_cast<int>(boxY + 60), 16,
                 LIGHTGRAY);
  }
}