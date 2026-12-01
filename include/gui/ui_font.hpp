#pragma once

#include "raylib.h"
#include <string>

class UiFont {
public:
    static void Init(const std::string& path = "src/gui/assets/fonts/font.ttf", int baseSize = 32) {
        if (FileExists(path.c_str())) {
            _font = LoadFontEx(path.c_str(), baseSize, nullptr, 256);
            SetTextureFilter(_font.texture, TEXTURE_FILTER_BILINEAR);
            _customLoaded = true;
        } else {
            _font = GetFontDefault();
            _customLoaded = false;
        }
    }

    static void Unload() {
        if (_customLoaded && _font.texture.id != 0) {
            UnloadFont(_font);
            _customLoaded = false;
        }
    }

    static void Draw(const char* text, int x, int y, int fontSize, Color color) {
        DrawTextEx(
            _font,
            text,
            { static_cast<float>(x), static_cast<float>(y) },
            static_cast<float>(fontSize),
            1.0f,
            color
        );
    }

    static int Measure(const char* text, int fontSize) {
        return static_cast<int>(MeasureTextEx(_font, text, static_cast<float>(fontSize), 1.0f).x);
    }

private:
    static inline Font _font{};
    static inline bool _customLoaded{false};
};