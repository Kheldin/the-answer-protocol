#pragma once
#include "raylib.h"
#include <string>

// Item category matching data/world.json "type" values.
enum class ItemType { CONSUMABLE, BOOSTER, KEY_ITEM };

// Stackable inventory item displayed in the GUI.
class Item {
public:
  Item(std::string name, ItemType type, Texture2D texture, int value = 0,
       int quantity = 1);

  bool use(int &playerHP, int maxHP);

  void addQuantity(int amount);
  void removeQuantity(int amount);

  const std::string &getName() const { return _name; }
  ItemType getType() const { return _type; }
  Texture2D getTexture() const { return _texture; }
  int getValue() const { return _value; }
  int getQuantity() const { return _quantity; }
  bool isUsable() const {
    return _type == ItemType::CONSUMABLE || _type == ItemType::BOOSTER;
  }

private:
  std::string _name;
  ItemType _type;
  Texture2D _texture;
  int _value;
  int _quantity;
};