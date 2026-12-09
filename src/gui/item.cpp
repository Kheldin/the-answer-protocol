#include "gui/item.hpp"
#include <algorithm>
#include <utility>

Item::Item(std::string name, ItemType type, Texture2D texture, int value,
           int quantity)
    : _name(std::move(name)), _type(type), _texture(texture), _value(value),
      _quantity(quantity) {}

bool Item::use(int &playerHP, int maxHP) {
  if (_quantity <= 0 || !isUsable()) {
    return false;
  }

  if (_type == ItemType::CONSUMABLE) {
    playerHP = std::min(maxHP, playerHP + _value);
  }
  _quantity--;
  return true;
}

void Item::addQuantity(int amount) { _quantity += amount; }

void Item::removeQuantity(int amount) {
  _quantity = std::max(0, _quantity - amount);
}