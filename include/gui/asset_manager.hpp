#pragma once

#include "raylib.h"
#include <unordered_map>
#include <string>
#include <vector>

struct ItemMeta {
    std::string id;
    std::string name;
    std::string type;
    int value{0};
    Texture2D texture{};
};

class AssetManager {
public:
    void LoadAll(const std::string& jsonPath = "data/world.json");
    void UnloadAll();

    const std::unordered_map<std::string, Texture2D>& getPlayerTextures() const { return player_textures; }

    const std::unordered_map<std::string, Texture2D>& getReceptionTextures() const { return reception_textures; }
    const std::unordered_map<std::string, Vector2>& getReceptionTexturesPositions() const { return reception_tpositions; }
    const std::vector<Rectangle>& getReceptionHitboxes() const { return reception_hitboxes; }

    const std::unordered_map<std::string, Texture2D>& getLockerRoomTextures() const { return lockerroom_textures; }
    const std::unordered_map<std::string, Vector2>& getLockerRoomTexturesPositions() const { return lockerroom_tpositions; }
    const std::vector<Rectangle>& getLockerRoomHitboxes() const { return lockerroom_hitboxes; }

    const std::unordered_map<std::string, Texture2D>& getMuscuTextures() const { return muscu_textures; }
    const std::unordered_map<std::string, Vector2>& getMuscuTexturesPositions() const { return muscu_tpositions; }
    const std::vector<Rectangle>& getMuscuHitboxes() const { return muscu_hitboxes; }

    const std::unordered_map<std::string, Texture2D>& getCardioTextures() const { return cardio_textures; }
    const std::unordered_map<std::string, Vector2>& getCardioTexturesPositions() const { return cardio_tpositions; }
    const std::vector<Rectangle>& getCardioHitboxes() const { return cardio_hitboxes; }

    Texture2D getButtonsTextures() const { return buttonsTexture; }
    Texture2D getShopTexture() const { return shop_texture; }
    Texture2D getFightTexture() const { return fightTexture; }
    Texture2D getLeftFightTexture() const { return left_fightTexture; }
    Texture2D getRightFightTexture() const { return right_fightTexture; }

    Texture2D getWheyTexture() const { return wheyTexture; }
    Texture2D getCreatineTexture() const { return creatineTexture; }
    Texture2D getTestoTexture() const { return testoTexture; }
    Texture2D getSupplementsTexture() const { return supplementsTexture; }

    Texture2D getbenchPositionsTexture() const { return benchPositionsTexture; }
    Texture2D getsquatsPositionsTexture() const { return squatsPositionsTexture; }
    Texture2D getsprintPositionsTexture() const { return sprintPositionsTexture; }

    const std::unordered_map<std::string, Texture2D>& getPoolTexture() const { return poolTexture; }
    const std::unordered_map<std::string, Texture2D>& getClimbingTexture() const { return climbingTexture; }
    const std::unordered_map<std::string, Texture2D>& getSaunaTexture() const { return saunaTexture; }
    const std::unordered_map<std::string, Texture2D>& getMassageTexture() const { return massageTexture; }
    const std::unordered_map<std::string, Texture2D>& getParkingTexture() const { return parkingTexture; }

    // Accès dynamique par ID JSON (utilisé pour synchroniser les réponses serveur LOOK / INVENTORY)
    const ItemMeta* getItemMeta(const std::string& idOrName) const;
    const std::vector<Rectangle>& getHitboxesForRoom(const std::string& roomId) const;

private:
    std::unordered_map<std::string, Texture2D> player_textures{};

    Texture2D buttonsTexture{};
    Texture2D shop_texture{};
    Texture2D fightTexture{};
    Texture2D left_fightTexture{};
    Texture2D right_fightTexture{};

    Texture2D benchPositionsTexture{};
    Texture2D squatsPositionsTexture{};
    Texture2D sprintPositionsTexture{};

    Texture2D wheyTexture{};
    Texture2D testoTexture{};
    Texture2D supplementsTexture{};
    Texture2D creatineTexture{};

    std::unordered_map<std::string, Texture2D> poolTexture{};
    std::unordered_map<std::string, Texture2D> climbingTexture{};
    std::unordered_map<std::string, Texture2D> saunaTexture{};
    std::unordered_map<std::string, Texture2D> massageTexture{};
    std::unordered_map<std::string, Texture2D> parkingTexture{};

    std::unordered_map<std::string, Texture2D> reception_textures{};
    std::unordered_map<std::string, Vector2> reception_tpositions{};
    std::vector<Rectangle> reception_hitboxes{};

    std::unordered_map<std::string, Texture2D> lockerroom_textures{};
    std::unordered_map<std::string, Vector2> lockerroom_tpositions{};
    std::vector<Rectangle> lockerroom_hitboxes{};

    std::unordered_map<std::string, Texture2D> muscu_textures{};
    std::unordered_map<std::string, Vector2> muscu_tpositions{};
    std::vector<Rectangle> muscu_hitboxes{};

    std::unordered_map<std::string, Texture2D> cardio_textures{};
    std::unordered_map<std::string, Vector2> cardio_tpositions{};
    std::vector<Rectangle> cardio_hitboxes{};

    std::unordered_map<std::string, ItemMeta> _itemsById{};
    std::unordered_map<std::string, std::vector<Rectangle>> _roomHitboxes{};
    std::vector<Rectangle> _emptyHitboxes{};
};