#pragma once
#include "gui/quest.hpp"
#include "raylib.h"
#include <string>
#include <vector>

// One quest of the QUESTS reply
struct ServerQuest {
  std::string id;
  QuestStatus status{QuestStatus::IN_PROGRESS};
  int progress{0};
  int goal{1};
};

class QuestLog {
public:
  QuestLog();

  void Toggle();
  bool IsOpen() const;
  void SetOpen(bool open);

  void AddQuest(const Quest &quest);
  // The player's quests as the server gives them (QUESTS): a quest the server
  // does not list is still locked. A quest this log does not know (another
  // server's world) gets a row titled with its id.
  void Sync(const std::vector<ServerQuest> &quests);
  // The description of a quest unknown to this log (QUEST reply)
  void SetDescription(const std::string &id, const std::string &description);

  std::string Update(Vector2 mousePos, int screenWidth, int screenHeight);
  void DrawJournal(int screenWidth, int screenHeight) const;
  void DrawTracker(int screenWidth) const;

private:
  bool _isOpen = false;
  int _trackedIndex = -1;
  int _selectedIndex = -1;
  std::vector<Quest> _quests;
};