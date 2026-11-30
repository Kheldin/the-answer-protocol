#include "gui/chat_box.hpp"
#include "gui/ui_font.hpp"

ChatBox::ChatBox() {
    AddSystemMessage("Welcome. Press on [T] to display.");
}

void ChatBox::Toggle() {
    _isOpen = !_isOpen;
    _isFocused = _isOpen;
    if (_isFocused) {
        _inputBuffer.clear();
        while (GetCharPressed() != 0) {}
    }
}

void ChatBox::SetOpen(bool open) {
    _isOpen = open;
    if (!_isOpen) {
        _isFocused = false;
        _inputBuffer.clear();
    }
}

void ChatBox::AddMessage(const std::string& sender, const std::string& text, Color color) {
    _messages.push_back({ sender, text, color });
    if (_messages.size() > 50) {
        _messages.erase(_messages.begin());
    }
}

std::string ChatBox::Update(bool canInteract) {
    if (!_isOpen) {
        if (canInteract && IsKeyPressed(KEY_T)) {
            Toggle();
        }
        return "";
    }

    if (!_isFocused) {
        if ((canInteract && IsKeyPressed(KEY_T)) || IsKeyPressed(KEY_ESCAPE)) {
            SetOpen(false);
            return "";
        }
        if (canInteract && IsKeyPressed(KEY_ENTER)) {
            _isFocused = true;
            _inputBuffer.clear();
            while (GetCharPressed() != 0) {}
        }
        return "";
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
        _isFocused = false;
        _inputBuffer.clear();
        return "";
    }

    int key = GetCharPressed();
    while (key > 0) {
        if (key >= 32 && key <= 125 && _inputBuffer.size() < 120) {
            _inputBuffer.push_back(static_cast<char>(key));
        }
        key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
        if (!_inputBuffer.empty()) {
            _inputBuffer.pop_back();
        }
    }

    if (IsKeyPressed(KEY_ENTER)) {
        std::string submitted = _inputBuffer;
        _inputBuffer.clear();
        _isFocused = false;

        if (submitted.empty()) return "";

        if (submitted.rfind("/w ", 0) == 0) {
            AddMessage("Moi (chuchote)", submitted.substr(3), SKYBLUE);
            return "whisper " + submitted.substr(3);
        }
        if (submitted[0] == '/') {
            return submitted.substr(1);
        }

        return "say " + submitted;
    }

    return "";
}

void ChatBox::Draw(int screenWidth, int screenHeight) const {
    if (!_isOpen) return;

    const int boxW = 460;
    const int boxH = 210;
    const int boxX = screenWidth - boxW - 20;
    const int boxY = screenHeight - boxH - 20;

    float bgAlpha = _isFocused ? 0.88f : 0.65f;
    DrawRectangleRounded({ static_cast<float>(boxX), static_cast<float>(boxY), static_cast<float>(boxW), static_cast<float>(boxH) }, 0.08f, 8, Fade(BLACK, bgAlpha));
    DrawRectangleRoundedLinesEx({ static_cast<float>(boxX), static_cast<float>(boxY), static_cast<float>(boxW), static_cast<float>(boxH) }, 0.08f, 8, 1.5f, _isFocused ? GOLD : Fade(WHITE, 0.35f));

    const int maxVisible = 6;
    int startIdx = (static_cast<int>(_messages.size()) > maxVisible) ? static_cast<int>(_messages.size()) - maxVisible : 0;
    int lineY = boxY + 12;

    for (int i = startIdx; i < static_cast<int>(_messages.size()); ++i) {
        const auto& msg = _messages[i];
        std::string formatted = msg.sender.empty() ? msg.text : (msg.sender + ": " + msg.text);
        UiFont::Draw(formatted.c_str(), boxX + 14, lineY, 16, msg.color);
        lineY += 24;
    }

    Rectangle inputRec = { static_cast<float>(boxX + 10), static_cast<float>(boxY + boxH - 38), static_cast<float>(boxW - 20), 28.0f };
    DrawRectangleRec(inputRec, _isFocused ? Color{ 35, 38, 48, 255 } : Color{ 20, 22, 28, 180 });
    DrawRectangleLinesEx(inputRec, 1.0f, _isFocused ? YELLOW : GRAY);

    if (_isFocused) {
        std::string display = "> " + _inputBuffer + (((static_cast<int>(GetTime() * 2) % 2) == 0) ? "_" : "");
        UiFont::Draw(display.c_str(), static_cast<int>(inputRec.x) + 8, static_cast<int>(inputRec.y) + 6, 16, WHITE);
    } else {
        UiFont::Draw("[ENTER] Ecrire | [T / ESC] Fermer", static_cast<int>(inputRec.x) + 8, static_cast<int>(inputRec.y) + 6, 15, LIGHTGRAY);
    }
}