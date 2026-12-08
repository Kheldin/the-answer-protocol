#include "gui/inventory.hpp"
#include "gui/ui_font.hpp"

void Inventory::SetOpen(bool open) {
  _isOpen = open;
  _selected = -1;
}

void Inventory::SetItems(std::vector<std::string> itemIds) {
  _items = std::move(itemIds);
  if (_selected >= static_cast<int>(_items.size())) {
    _selected = -1;
  }
}

Rectangle Inventory::Panel(int screenWidth, int screenHeight) const {
  const float w = 540.0f;
  const float h = 460.0f;
  return {(screenWidth - w) / 2.0f, (screenHeight - h) / 2.0f, w, h};
}

Rectangle Inventory::Slot(const Rectangle &panel, int index) const {
  const float size = 100.0f;
  const float gap = 20.0f;
  const int col = index % COLS;
  const int row = index / COLS;
  return {panel.x + 40.0f + col * (size + gap),
          panel.y + 70.0f + row * (size + gap), size, size};
}

Rectangle Inventory::DropButton(const Rectangle &panel) const {
  return {panel.x + 40.0f, panel.y + panel.height - 60.0f, 140.0f, 40.0f};
}

std::string Inventory::Update(Vector2 mousePos, int screenWidth,
                              int screenHeight) {
  if (!_isOpen) {
    return "";
  }
  if (IsKeyPressed(KEY_ESCAPE)) {
    SetOpen(false);
    return "";
  }
  if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    return "";
  }
  const Rectangle panel = Panel(screenWidth, screenHeight);
  for (int i = 0; i < MAX_SLOTS; ++i) {
    if (CheckCollisionPointRec(mousePos, Slot(panel, i))) {
      _selected = (i < static_cast<int>(_items.size())) ? i : -1;
      return "";
    }
  }
  if (_selected >= 0 && CheckCollisionPointRec(mousePos, DropButton(panel))) {
    const std::string id = _items[_selected];
    _selected = -1;
    return "DROP " + id; // the list changes with the next INVENTORY reply
  }
  return "";
}

void Inventory::Draw(int screenWidth, int screenHeight) const {
  if (!_isOpen) {
    return;
  }
  DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.55f));
  const Rectangle panel = Panel(screenWidth, screenHeight);
  DrawRectangleRounded(panel, 0.05f, 8, {30, 32, 40, 245});
  DrawRectangleRoundedLinesEx(panel, 0.05f, 8, 2.0f, LIGHTGRAY);
  UiFont::Draw("INVENTORY [I]", (int)panel.x + 40, (int)panel.y + 20, 24,
               WHITE);

  for (int i = 0; i < MAX_SLOTS; ++i) {
    const Rectangle slot = Slot(panel, i);
    const bool selected = (i == _selected);
    DrawRectangleRec(slot, selected ? Color{70, 90, 130, 255}
                                    : Color{45, 48, 58, 255});
    DrawRectangleLinesEx(slot, selected ? 3.0f : 1.5f,
                         selected ? YELLOW : GRAY);
    if (i >= static_cast<int>(_items.size())) {
      continue;
    }
    const ItemMeta *meta = _manager->getItemMeta(_items[i]);
    if (meta != nullptr && meta->texture.id != 0) {
      const Texture2D tex = meta->texture;
      const Rectangle src = {0.0f, 0.0f, (float)tex.width, (float)tex.height};
      const Rectangle dst = {slot.x + 10.0f, slot.y + 10.0f, slot.width - 20.0f,
                             slot.height - 20.0f};
      DrawTexturePro(tex, src, dst, {0.0f, 0.0f}, 0.0f, WHITE);
    } else {
      UiFont::Draw(_items[i].substr(0, 9).c_str(), (int)slot.x + 8,
                   (int)slot.y + 35, 16, WHITE);
    }
  }

  if (_items.empty()) {
    UiFont::Draw("Empty: pick up items with [E]", (int)panel.x + 40,
                 (int)(panel.y + panel.height) - 50, 18, LIGHTGRAY);
  } else if (_selected >= 0) {
    const ItemMeta *meta = _manager->getItemMeta(_items[_selected]);
    const std::string name = meta ? meta->name : _items[_selected];
    const Rectangle drop = DropButton(panel);
    DrawRectangleRec(drop, MAROON);
    DrawRectangleLinesEx(drop, 1.5f, WHITE);
    UiFont::Draw("DROP", (int)drop.x + 40, (int)drop.y + 10, 20, WHITE);
    UiFont::Draw(name.c_str(), (int)drop.x + 170, (int)drop.y + 10, 18, YELLOW);
  }
}
