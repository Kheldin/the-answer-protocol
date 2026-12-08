#pragma once

#include "raylib.h"
#include <sstream>
#include <string>

class UiFont {
public:
  static void Init(const std::string &path = "src/gui/assets/fonts/font.ttf",
                   int baseSize = 32) {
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

  static void Draw(const char *text, int x, int y, int fontSize, Color color) {
    DrawTextEx(_font, text, {static_cast<float>(x), static_cast<float>(y)},
               static_cast<float>(fontSize), 1.0f, color);
  }

  static int Measure(const char *text, int fontSize) {
    return static_cast<int>(
        MeasureTextEx(_font, text, static_cast<float>(fontSize), 1.0f).x);
  }

  // The text with line breaks, so that no line is wider than maxWidth
  static std::string Wrap(const std::string &text, int fontSize, int maxWidth) {
    std::istringstream words(text);
    std::string result;
    std::string line;
    std::string word;
    while (words >> word) {
      std::string longer = line;
      if (!longer.empty())
        longer += ' ';
      longer += word;
      if (!line.empty() && Measure(longer.c_str(), fontSize) > maxWidth) {
        result += line;
        result += '\n';
        line = word;
      } else {
        line = longer;
      }
    }
    return result + line;
  }

private:
  static inline Font _font{};
  static inline bool _customLoaded{false};
};