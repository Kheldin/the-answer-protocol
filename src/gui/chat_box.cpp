#include "gui/chat_box.hpp"
#include "gui/ui_font.hpp"

void ChatBox::AddMessage(ChatTab tab, const std::string &sender,
                         const std::string &text, Color color) {
  auto &target = (tab == ChatTab::GLOBAL)  ? _globalMsgs
                 : (tab == ChatTab::ROOM)  ? _roomMsgs
                 : (tab == ChatTab::GROUP) ? _groupMsgs
                                           : _logMsgs;
  target.push_back({sender, text, color});
  if (target.size() > 60)
    target.erase(target.begin());
}

void ChatBox::AddSystemMessage(const std::string &text) {
  AddMessage(ChatTab::LOGS, "SYS", text, LIGHTGRAY);
}

void ChatBox::NextChannel() {
  _activeTab = (_activeTab == ChatTab::GLOBAL) ? ChatTab::ROOM
               : (_activeTab == ChatTab::ROOM) ? ChatTab::GROUP
                                               : ChatTab::GLOBAL;
}

std::string ChatBox::Channel() const {
  return (_activeTab == ChatTab::ROOM)    ? "ROOM"
         : (_activeTab == ChatTab::GROUP) ? "GROUP"
                                          : "GLOBAL";
}

// Enter opens the input, Enter again sends: a chat message to the current
// channel, or, starting with '/', any command as typed (e.g. /GROUP INVITE bob)
void ChatBox::Update(const SendCallback &onSend) {
  if (IsKeyPressed(KEY_ENTER)) {
    if (!_isFocused) {
      _isFocused = true;
    } else {
      if (!_input.empty()) {
        if (_input[0] == '/') {
          if (onSend)
            onSend(_input.substr(1));
        } else {
          if (_activeTab == ChatTab::LOGS)
            _activeTab = ChatTab::GLOBAL;
          // The server sends the message to the others only
          AddMessage(_activeTab, _username, _input, WHITE);
          if (onSend)
            onSend("CHAT " + Channel() + " " + _input);
        }
        _input.clear();
      }
      _isFocused = false;
    }
  }
  if (!_isFocused)
    return;

  if (IsKeyPressed(KEY_ESCAPE)) {
    _isFocused = false;
    return;
  }
  if (IsKeyPressed(KEY_BACKSPACE) && !_input.empty()) {
    _input.pop_back();
  }
  int key = GetCharPressed();
  while (key > 0) {
    if (key >= 32 && key <= 125 && _input.size() < 120) {
      _input.push_back(static_cast<char>(key));
    }
    key = GetCharPressed();
  }
}

void ChatBox::Draw(int screenWidth, int screenHeight) const {
  const float w = 460.0f;
  const float h = 210.0f;
  const float x = static_cast<float>(screenWidth) - w - 20.0f;
  const float y = static_cast<float>(screenHeight) - h - 20.0f;

  DrawRectangleRounded({x, y, w, h}, 0.06f, 8, Fade(BLACK, 0.78f));

  const char *labels[4] = {"Global", "Room", "Group", "Logs"};
  ChatTab tabs[4] = {ChatTab::GLOBAL, ChatTab::ROOM, ChatTab::GROUP,
                     ChatTab::LOGS};
  for (int i = 0; i < 4; ++i) {
    Rectangle tabRect = {x + 8.0f + i * 110.0f, y + 6.0f, 102.0f, 24.0f};
    bool selected = (_activeTab == tabs[i]);
    DrawRectangleRec(tabRect, selected ? DARKBLUE : Fade(DARKGRAY, 0.7f));
    UiFont::Draw(labels[i], static_cast<int>(tabRect.x + 18.0f),
                 static_cast<int>(tabRect.y + 4.0f), 16, WHITE);
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) &&
        CheckCollisionPointRec(GetMousePosition(), tabRect)) {
      const_cast<ChatBox *>(this)->_activeTab = tabs[i];
    }
  }

  const auto &msgs = (_activeTab == ChatTab::GLOBAL)  ? _globalMsgs
                     : (_activeTab == ChatTab::ROOM)  ? _roomMsgs
                     : (_activeTab == ChatTab::GROUP) ? _groupMsgs
                                                      : _logMsgs;

  float lineY = y + 38.0f;
  size_t start = (msgs.size() > 6) ? msgs.size() - 6 : 0;
  for (size_t i = start; i < msgs.size(); ++i) {
    std::string line = "[" + msgs[i].sender + "] " + msgs[i].text;
    UiFont::Draw(line.c_str(), static_cast<int>(x + 12.0f),
                 static_cast<int>(lineY), 16, msgs[i].color);
    lineY += 22.0f;
  }

  Rectangle inputRect = {x + 8.0f, y + h - 32.0f, w - 16.0f, 24.0f};
  DrawRectangleRec(inputRect,
                   _isFocused ? Fade(DARKBLUE, 0.85f) : Fade(DARKGRAY, 0.5f));
  std::string prompt =
      _isFocused ? ("> " + _input + "_") : "Press Enter to write...";
  UiFont::Draw(prompt.c_str(), static_cast<int>(inputRect.x + 8.0f),
               static_cast<int>(inputRect.y + 4.0f), 15, WHITE);
}