#pragma once

#include "raylib.h"
#include <string>
#include <unordered_map>
#include <vector>

struct ItemMeta {
  std::string id;
  std::string name;
  std::string type;
  int value{0};
  Texture2D texture{};
};

// An NPC with role "enemy" in world.json (same stats as the server uses)
struct EnemyMeta {
  std::string id;
  std::string name;
  int hp{1};
  int damage{0};
};

class AssetManager {
public:
  void LoadAll(const std::string &jsonPath = "data/world.json");
  void UnloadAll();

  const std::unordered_map<std::string, Texture2D> &getPlayerTextures() const {
    return player_textures;
  }

  const std::unordered_map<std::string, Texture2D> &
  getReceptionTextures() const {
    return reception_textures;
  }
  const std::vector<Rectangle> &getReceptionHitboxes() const {
    return reception_hitboxes;
  }

  const std::unordered_map<std::string, Texture2D> &
  getLockerRoomTextures() const {
    return lockerroom_textures;
  }
  const std::vector<Rectangle> &getLockerRoomHitboxes() const {
    return lockerroom_hitboxes;
  }

  const std::unordered_map<std::string, Texture2D> &getMuscuTextures() const {
    return muscu_textures;
  }
  const std::vector<Rectangle> &getMuscuHitboxes() const {
    return muscu_hitboxes;
  }

  const std::unordered_map<std::string, Texture2D> &getCardioTextures() const {
    return cardio_textures;
  }
  const std::vector<Rectangle> &getCardioHitboxes() const {
    return cardio_hitboxes;
  }

  const std::vector<Rectangle> &getPoolHitboxes() const {
    return pool_hitboxes;
  }
  const std::vector<Rectangle> &getClimbingHitboxes() const {
    return climbing_hitboxes;
  }
  const std::vector<Rectangle> &getSaunaHitboxes() const {
    return sauna_hitboxes;
  }
  const std::vector<Rectangle> &getMassageHitboxes() const {
    return massage_hitboxes;
  }
  const std::vector<Rectangle> &getParkingHitboxes() const {
    return parking_hitboxes;
  }

  Texture2D getButtonsTextures() const { return buttonsTexture; }
  Texture2D getShopTexture() const { return shop_texture; }
  Texture2D getFightTexture() const { return fightTexture; }
  Texture2D getLeftFightTexture() const { return left_fightTexture; }
  Texture2D getRightFightTexture() const { return right_fightTexture; }
  Texture2D getBenchTexture() const { return benchTexture; }
  Texture2D getSquatsTexture() const { return squatsTexture; }
  Texture2D getSprintTexture() const { return sprintTexture; }

  Texture2D getWheyTexture() const { return wheyTexture; }
  Texture2D getCreatineTexture() const { return creatineTexture; }
  Texture2D getTestoTexture() const { return testoTexture; }
  Texture2D getSupplementsTexture() const { return supplementsTexture; }

  const std::unordered_map<std::string, Texture2D> &getPoolTexture() const {
    return poolTexture;
  }
  const std::unordered_map<std::string, Texture2D> &getClimbingTexture() const {
    return climbingTexture;
  }
  const std::unordered_map<std::string, Texture2D> &getSaunaTexture() const {
    return saunaTexture;
  }
  const std::unordered_map<std::string, Texture2D> &getMassageTexture() const {
    return massageTexture;
  }
  const std::unordered_map<std::string, Texture2D> &getParkingTexture() const {
    return parkingTexture;
  }

  const ItemMeta *getItemMeta(const std::string &idOrName) const;
  const std::vector<Rectangle> &
  getHitboxesForRoom(const std::string &roomId) const;
  const EnemyMeta *getEnemyMeta(const std::string &id) const;
  std::string getNpcName(const std::string &id) const;

private:
  std::unordered_map<std::string, Texture2D> player_textures{};

  Texture2D buttonsTexture{};
  Texture2D shop_texture{};
  Texture2D fightTexture{};
  Texture2D left_fightTexture{};
  Texture2D right_fightTexture{};
  Texture2D benchTexture{};
  Texture2D squatsTexture{};
  Texture2D sprintTexture{};

  Texture2D wheyTexture{};
  Texture2D testoTexture{};
  Texture2D supplementsTexture{};
  Texture2D creatineTexture{};

  std::unordered_map<std::string, Texture2D> reception_textures{};
  std::vector<Rectangle> reception_hitboxes{};

  std::unordered_map<std::string, Texture2D> lockerroom_textures{};
  std::vector<Rectangle> lockerroom_hitboxes{};

  std::unordered_map<std::string, Texture2D> muscu_textures{};
  std::vector<Rectangle> muscu_hitboxes{};

  std::unordered_map<std::string, Texture2D> cardio_textures{};
  std::vector<Rectangle> cardio_hitboxes{};

  std::unordered_map<std::string, Texture2D> poolTexture{};
  std::vector<Rectangle> pool_hitboxes{};

  std::unordered_map<std::string, Texture2D> climbingTexture{};
  std::vector<Rectangle> climbing_hitboxes{};

  std::unordered_map<std::string, Texture2D> saunaTexture{};
  std::vector<Rectangle> sauna_hitboxes{};

  std::unordered_map<std::string, Texture2D> massageTexture{};
  std::vector<Rectangle> massage_hitboxes{};

  std::unordered_map<std::string, Texture2D> parkingTexture{};
  std::vector<Rectangle> parking_hitboxes{};

  std::unordered_map<std::string, ItemMeta> _itemsById{};
  std::unordered_map<std::string, EnemyMeta> _enemiesById{};
  std::unordered_map<std::string, std::string> _npcNames{};
  std::unordered_map<std::string, std::vector<Rectangle>> _roomHitboxes{};
  std::vector<Rectangle> _emptyHitboxes{};
};