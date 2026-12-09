#pragma once
#include "gui/quest.hpp"
#include "raylib.h"
#include <string>
#include <vector>

class QuestLog {
public:
  QuestLog();

  void Toggle();
  bool IsOpen() const;
  void SetOpen(bool open);

  void AddQuest(const Quest &quest);
  bool AdvanceQuest(const std::string &id, int amount = 1);

  std::string Update(Vector2 mousePos, int screenWidth, int screenHeight);
  void DrawJournal(int screenWidth, int screenHeight) const;
  void DrawTracker(int screenWidth) const;

private:
  bool _isOpen = false;
  int _trackedIndex = -1;
  int _selectedIndex = -1;
  std::vector<Quest> _quests;
};