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

    bool IsOpen() const { return _isOpen; }
    bool IsFocused() const { return _isFocused; }

    void Toggle();
    void SetOpen(bool open);
    void AddMessage(const std::string& sender, const std::string& text, Color color = WHITE);
    void AddSystemMessage(const std::string& text) { AddMessage("[SYS]", text, GOLD); }

    std::string Update(bool canInteract);
    void Draw(int screenWidth, int screenHeight) const;

private:
    std::vector<ChatMessage> _messages;
    std::string _inputBuffer;
    bool _isOpen{false};
    bool _isFocused{false};
};