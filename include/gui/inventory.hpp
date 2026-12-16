#pragma once
#include "gui/asset_manager.hpp"
#include "gui/item.hpp"
#include "raylib.h"
#include <string>
#include <vector>

// 4x3 grid inventory overlay. Synced from server INVENTORY replies.
class Inventory {
public:
  Inventory();

  void Toggle();
  bool IsOpen() const;
  void SetOpen(bool open);

  void AddItem(const Item &newItem);
  void RemoveItem(int index, int quantity = 1);
  void Clear() { _items.clear(); }

  // Handles clicks on slots and USE/DROP buttons. Returns "use <name>" or
  // "drop <name>" when an action is triggered, or an empty string otherwise.
  std::string Update(Vector2 mousePos, int screenWidth, int screenHeight,
                     int &playerHP, int maxHP);
  void Draw(int screenWidth, int screenHeight) const;

private:
  bool isOpen = false;
  int selectedIndex = -1;
  std::vector<Item> _items;

  static constexpr int COLS = 4;
  static constexpr int ROWS = 3;
  static constexpr int MAX_SLOTS = COLS * ROWS;
};