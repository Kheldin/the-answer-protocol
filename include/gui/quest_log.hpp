#pragma once
#include "gui/json_parser.hpp"
#include "raylib.h"
#include <string>
#include <vector>

// The player's quests, as the server tells them: QUESTS gives the status
// and progress of each quest, QUEST <npc> its description and reward.
class QuestLog {
public:
  void Toggle() { _isOpen = !_isOpen; }
  bool IsOpen() const { return _isOpen; }
  void SetOpen(bool open) { _isOpen = open; }

  void OnQuest(const JsonValue &quest); // QUEST <npc> reply
  void OnQuests(const JsonValue &list); // QUESTS reply

  void Update(Vector2 mousePos, int screenWidth, int screenHeight);
  void DrawJournal(int screenWidth, int screenHeight) const;
  void DrawTracker(int screenWidth) const;

private:
  struct Quest {
    std::string id;
    std::string description; // from QUEST
    std::string reward;      // from QUEST, e.g. "25 XP"
    bool completed{false};
    std::string progress; // e.g. "0/1" while active
  };

  Quest *Find(const std::string &id);
  Rectangle Panel(int screenWidth, int screenHeight) const;
  Rectangle Row(const Rectangle &panel, size_t index) const;

  bool _isOpen{false};
  int _selected{0};
  std::vector<Quest> _quests;
};
