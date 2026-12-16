#include "gui/asset_manager.hpp"
#include "gui/json_parser.hpp"
#include <iostream>

// Loads player/UI/item/room textures, item and enemy metadata, and room wall
// hitboxes from data/world.json.
void AssetManager::LoadAll(const std::string &jsonPath) {
  JsonValue data;
  try {
    data = JsonValue::parseFile(jsonPath);
  } catch (const std::exception &e) {
    std::cerr << "Error loading JSON " << jsonPath << ": " << e.what() << "\n";
    return;
  }

  if (data.contains("assets") && data["assets"].contains("player")) {
    for (const auto &[key, pathVal] : data["assets"]["player"].asObject()) {
      player_textures[key] = LoadTexture(pathVal.asString().c_str());
    }
  }

  if (data.contains("assets") && data["assets"].contains("ui")) {
    const auto &ui = data["assets"]["ui"];
    if (ui.contains("buttons"))
      buttonsTexture = LoadTexture(ui["buttons"].asString().c_str());
    if (ui.contains("shop"))
      shop_texture = LoadTexture(ui["shop"].asString().c_str());
    if (ui.contains("fight_bg"))
      fightTexture = LoadTexture(ui["fight_bg"].asString().c_str());
    if (ui.contains("fight_left"))
      left_fightTexture = LoadTexture(ui["fight_left"].asString().c_str());
    if (ui.contains("fight_right"))
      right_fightTexture = LoadTexture(ui["fight_right"].asString().c_str());
    if (ui.contains("bench"))
      benchTexture = LoadTexture(ui["bench"].asString().c_str());
    if (ui.contains("squats"))
      squatsTexture = LoadTexture(ui["squats"].asString().c_str());
    if (ui.contains("sprint"))
      sprintTexture = LoadTexture(ui["sprint"].asString().c_str());
  }

  if (data.contains("items")) {
    for (const auto &[id, itemJson] : data["items"].asObject()) {
      std::string texPath = itemJson["texture"].asString();
      Texture2D tex =
          texPath.empty() ? Texture2D{} : LoadTexture(texPath.c_str());

      ItemMeta meta{.id = id,
                    .name = itemJson["name"].asString(id),
                    .type = itemJson["type"].asString("CONSUMABLE"),
                    .value = itemJson["value"].asInt(10),
                    .texture = tex};
      _itemsById[id] = meta;

      if (id == "whey")
        wheyTexture = tex;
      else if (id == "creatine")
        creatineTexture = tex;
      else if (id == "testo")
        testoTexture = tex;
      else if (id == "supplements")
        supplementsTexture = tex;
    }
  }

  if (data.contains("npcs")) {
    for (const auto &[id, npcJson] : data["npcs"].asObject()) {
      _npcNames[id] = npcJson["name"].asString(id);
      if (npcJson["role"].asString() != "enemy")
        continue;
      _enemiesById[id] =
          EnemyMeta{.id = id,
                    .name = npcJson["name"].asString(id),
                    .hp = npcJson["stats"]["hp"].asInt(1),
                    .damage = npcJson["stats"]["damage"].asInt(0)};
    }
  }

  if (data.contains("rooms")) {
    for (const auto &[roomId, roomJson] : data["rooms"].asObject()) {
      std::string bgPath = roomJson["background"].asString();
      Texture2D bgTex =
          bgPath.empty() ? Texture2D{} : LoadTexture(bgPath.c_str());

      std::vector<Rectangle> boxes;
      if (roomJson.contains("hitboxes")) {
        for (const auto &hb : roomJson["hitboxes"].asArray()) {
          if (hb.isArray() && hb.asArray().size() == 4) {
            boxes.push_back({hb[0].asFloat(), hb[1].asFloat(), hb[2].asFloat(),
                             hb[3].asFloat()});
          }
        }
      }
      _roomHitboxes[roomId] = boxes;

      if (roomId == "reception") {
        reception_textures["background"] = bgTex;
        reception_hitboxes = boxes;
      } else if (roomId == "locker_room") {
        lockerroom_textures["background"] = bgTex;
        lockerroom_hitboxes = boxes;
      } else if (roomId == "muscu") {
        muscu_textures["background"] = bgTex;
        muscu_hitboxes = boxes;
      } else if (roomId == "cardio") {
        cardio_textures["background"] = bgTex;
        cardio_hitboxes = boxes;
      } else if (roomId == "pool") {
        poolTexture["background"] = bgTex;
        pool_hitboxes = boxes;
      } else if (roomId == "climbing") {
        climbingTexture["background"] = bgTex;
        climbing_hitboxes = boxes;
      } else if (roomId == "sauna") {
        saunaTexture["background"] = bgTex;
        sauna_hitboxes = boxes;
      } else if (roomId == "massage") {
        massageTexture["background"] = bgTex;
        massage_hitboxes = boxes;
      } else if (roomId == "parking") {
        parkingTexture["background"] = bgTex;
        parking_hitboxes = boxes;
      }
    }
  }
}

// Looks up item metadata by raw id, "item.<id>" prefix, or display name.
const ItemMeta *AssetManager::getItemMeta(const std::string &idOrName) const {
  auto it = _itemsById.find(idOrName);
  if (it != _itemsById.end())
    return &it->second;

  std::string clean = idOrName;
  if (clean.starts_with("item."))
    clean = clean.substr(5);
  it = _itemsById.find(clean);
  if (it != _itemsById.end())
    return &it->second;

  for (const auto &[id, meta] : _itemsById) {
    if (meta.name == idOrName)
      return &meta;
  }
  return nullptr;
}

// The display name of an NPC of world.json, or its id if it is unknown
std::string AssetManager::getNpcName(const std::string &id) const {
  auto it = _npcNames.find(id);
  return (it != _npcNames.end()) ? it->second : id;
}

const EnemyMeta *AssetManager::getEnemyMeta(const std::string &id) const {
  auto it = _enemiesById.find(id);
  return (it != _enemiesById.end()) ? &it->second : nullptr;
}

const std::vector<Rectangle> &
AssetManager::getHitboxesForRoom(const std::string &roomId) const {
  auto it = _roomHitboxes.find(roomId);
  return (it != _roomHitboxes.end()) ? it->second : _emptyHitboxes;
}

// Releases every loaded GPU texture before closing the Raylib window.
void AssetManager::UnloadAll() {
  for (const auto &[_, tex] : player_textures)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : reception_textures)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : lockerroom_textures)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : muscu_textures)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : cardio_textures)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : poolTexture)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : climbingTexture)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : saunaTexture)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : massageTexture)
    if (tex.id != 0)
      UnloadTexture(tex);
  for (const auto &[_, tex] : parkingTexture)
    if (tex.id != 0)
      UnloadTexture(tex);

  auto safeUnload = [](Texture2D &t) {
    if (t.id != 0) {
      UnloadTexture(t);
      t.id = 0;
    }
  };
  safeUnload(buttonsTexture);
  safeUnload(shop_texture);
  safeUnload(fightTexture);
  safeUnload(left_fightTexture);
  safeUnload(right_fightTexture);
  safeUnload(benchTexture);
  safeUnload(squatsTexture);
  safeUnload(sprintTexture);
  safeUnload(wheyTexture);
  safeUnload(creatineTexture);
  safeUnload(testoTexture);
  safeUnload(supplementsTexture);
}