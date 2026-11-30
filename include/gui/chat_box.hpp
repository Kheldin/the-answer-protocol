#pragma once

#include "raylib.h"
#include <string>
#include <vector>

struct ChatMessage {
    std::string sender;
    std::string text;
    Color color;
};

class ChatBox {
public:
    ChatBox();

    bool IsFocused() const { return _isFocused; }

    void AddMessage(const std::string& sender, const std::string& text, Color color = WHITE);
    void AddSystemMessage(const std::string& text) { AddMessage("[SYS]", text, GOLD); }

    std::string Update(bool canOpen);
    void Draw(int screenWidth, int screenHeight) const;

private:
    std::vector<ChatMessage> _messages;
    std::string _inputBuffer;
    bool _isFocused{false};
};