#pragma once
#include "gui/asset_manager.hpp"
#include "raylib.h"
#include <string>
#include <vector>

// The player's items, as the server's INVENTORY reply lists them. The only
// action is DROP (the RFC has no command to use an item).
class Inventory {
public:
  explicit Inventory(const AssetManager &manager) : _manager(&manager) {}

  void Toggle() { SetOpen(!_isOpen); }
  bool IsOpen() const { return _isOpen; }
  void SetOpen(bool open);

  void SetItems(std::vector<std::string> itemIds);

  // Returns "DROP <id>" when the player drops the selected item, or ""
  std::string Update(Vector2 mousePos, int screenWidth, int screenHeight);
  void Draw(int screenWidth, int screenHeight) const;

private:
  static constexpr int COLS = 4;
  static constexpr int ROWS = 3;
  static constexpr int MAX_SLOTS = COLS * ROWS;

  Rectangle Panel(int screenWidth, int screenHeight) const;
  Rectangle Slot(const Rectangle &panel, int index) const;
  Rectangle DropButton(const Rectangle &panel) const;

  const AssetManager *_manager;
  bool _isOpen{false};
  int _selected{-1};
  std::vector<std::string> _items; // item ids
};
