#pragma once
#include "raylib.h"
#include <functional>
#include <string>
#include <vector>

enum class ChatTab { GLOBAL, ROOM, GROUP, LOGS };

struct ChatMessage {
  std::string sender;
  std::string text;
  Color color;
};

class ChatBox {
public:
  using SendCallback = std::function<void(const std::string &)>;

  void SetUsername(const std::string &username) { _username = username; }
  void Update(const SendCallback &onSend);
  void Draw(int screenWidth, int screenHeight) const;

  void AddMessage(ChatTab tab, const std::string &sender,
                  const std::string &text, Color color = WHITE);
  void AddSystemMessage(const std::string &text);
  bool IsFocused() const { return _isFocused; }
  // Open the input with `text` already typed (e.g. "/GROUP ")
  void StartInput(const std::string &text) {
    _isFocused = true;
    _input = text;
  }

private:
  // Changed by a click on a tab, which Draw() handles
  mutable ChatTab _activeTab{ChatTab::GLOBAL};
  std::vector<ChatMessage> _globalMsgs;
  std::vector<ChatMessage> _roomMsgs;
  std::vector<ChatMessage> _groupMsgs;
  std::vector<ChatMessage> _logMsgs;
  std::string _username{"Moi"};
  std::string _input;
  bool _isFocused{false};
};