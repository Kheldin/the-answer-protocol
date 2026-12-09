#include "gui/game_app.hpp"
#include "gui/hud_renderer.hpp"
#include "gui/json_parser.hpp"
#include "gui/ui_font.hpp"
#include <algorithm>
#include <iostream>
#include <sstream>

bool GameApp::Init(const std::string &ip, int port,
                   const std::string &username) {
  _cli = std::make_unique<Cli>(ip, port);
  if (!_cli->isConnected()) {
    std::cerr << "Error: cannot connect to server " << ip << ":" << port
              << "\n";
    return false;
  }

  _player = Player(username, 100);

  SetConfigFlags(FLAG_WINDOW_TOPMOST | FLAG_WINDOW_UNDECORATED);
  InitWindow(800, 450, "TAP - Gym Adventure");
  UiFont::Init();
  SetExitKey(KEY_NULL);

  const int monitor = GetCurrentMonitor();
  const int windowWidth = GetMonitorWidth(monitor);
  const int windowHeight = GetMonitorHeight(monitor);
  SetWindowSize(windowWidth, windowHeight);
  ToggleFullscreen();
  SetTargetFPS(60);
  setupCanvas(windowWidth, windowHeight);

  _manager.LoadAll();
  _inventory = std::make_unique<Inventory>(_manager);
  _miniGames.Init(_manager);
  _world.Init(_manager, _screenWidth, _screenHeight);

  _cli->sendToServer("CONNECT " + username);
  _cli->sendToServer("LOOK");
  _cli->sendToServer("WHO");
  _cli->sendToServer("INVENTORY");

  std::string connMsg =
      "Connecte au serveur " + ip + ":" + std::to_string(port);
  pushServerLog(connMsg);
  _chatBox.AddSystemMessage(connMsg);
  return true;
}

void GameApp::Shutdown() {
  if (_cli && _cli->isConnected()) {
    _cli->sendToServer("QUIT");
  }
  _cli.reset();
  _manager.UnloadAll();
  UiFont::Unload();
  UnloadRenderTexture(_canvas);
  CloseWindow();
}

// The canvas keeps the 1920x1080 proportions: it fills the screen as much as
// it can, centred, with black bars on a screen of another shape. The mouse
// is mapped back to canvas pixels, so clicks match what is drawn.
void GameApp::setupCanvas(int windowWidth, int windowHeight) {
  _canvas = LoadRenderTexture(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
  SetTextureFilter(_canvas.texture, TEXTURE_FILTER_BILINEAR);

  const float scale =
      std::min(static_cast<float>(windowWidth) / VIRTUAL_WIDTH,
               static_cast<float>(windowHeight) / VIRTUAL_HEIGHT);
  const float width = VIRTUAL_WIDTH * scale;
  const float height = VIRTUAL_HEIGHT * scale;
  _canvasDest = {.x = (static_cast<float>(windowWidth) - width) / 2.0f,
                 .y = (static_cast<float>(windowHeight) - height) / 2.0f,
                 .width = width,
                 .height = height};
  SetMouseOffset(-static_cast<int>(_canvasDest.x),
                 -static_cast<int>(_canvasDest.y));
  SetMouseScale(1.0f / scale, 1.0f / scale);
}

void GameApp::Draw() {
  BeginTextureMode(_canvas);
  ClearBackground(WHITE);
  drawScene();
  EndTextureMode();

  ClearBackground(BLACK); // the bars around the canvas
  // A render texture is stored upside down: flip it with a negative height
  DrawTexturePro(_canvas.texture,
                 {0.0f, 0.0f, static_cast<float>(VIRTUAL_WIDTH),
                  -static_cast<float>(VIRTUAL_HEIGHT)},
                 _canvasDest, {0.0f, 0.0f}, 0.0f, WHITE);
}

void GameApp::pushServerLog(const std::string &msg) {
  _serverLogs.push_back(msg);
  if (_serverLogs.size() > 6) {
    _serverLogs.pop_front();
  }
}

void GameApp::sendNetworkCommand(const std::string &cmd) {
  if (cmd.empty())
    return;

  std::string serverCmd = cmd;

  if (cmd.starts_with("say ")) {
    std::string msg = cmd.substr(4);
    ChatTab tab = (_chatChannel == "ROOM")    ? ChatTab::ROOM
                  : (_chatChannel == "GROUP") ? ChatTab::GROUP
                                              : ChatTab::GLOBAL;
    _chatBox.AddMessage(tab, _player.getName(), msg, WHITE);
    serverCmd = "CHAT " + _chatChannel + " " + msg;
  } else if (cmd.starts_with("whisper ")) {
    serverCmd = "CHAT GROUP " + cmd.substr(8);
  } else if (cmd.starts_with("move ")) {
    serverCmd = "MOVE " + cmd.substr(5);
  } else if (cmd.starts_with("take ")) {
    serverCmd = "TAKE " + cmd.substr(5);
  } else if (cmd.starts_with("drop ")) {
    serverCmd = "DROP " + cmd.substr(5);
  } else if (cmd.starts_with("use ")) {
    serverCmd = "STATUS";
  } else if (cmd.starts_with("quest complete ")) {
    serverCmd = "QUEST " + cmd.substr(15);
  } else if (cmd == "QUIT") {
    _showQuitConfirm = true;
    return;
  }

  pushServerLog("-> " + serverCmd);

  if (_cli && _cli->isConnected()) {
    _cli->sendToServer(serverCmd);
    if (serverCmd.starts_with("TAKE ") || serverCmd.starts_with("DROP ")) {
      _cli->sendToServer("LOOK");
      _cli->sendToServer("INVENTORY");
    } else if (serverCmd.starts_with("MOVE ")) {
      _cli->sendToServer("LOOK");
      _cli->sendToServer("WHO");
    }
  }
}

Rooms GameApp::parseProtocolRoom(const std::string &roomName) {
  if (roomName == "locker_room")
    return Rooms::LockerRoom;
  if (roomName == "muscu")
    return Rooms::Muscu;
  if (roomName == "cardio")
    return Rooms::Cardio;
  if (roomName == "pool")
    return Rooms::Pool;
  if (roomName == "climbing")
    return Rooms::Climbing;
  if (roomName == "sauna")
    return Rooms::Sauna;
  if (roomName == "massage")
    return Rooms::Massage;
  if (roomName == "parking")
    return Rooms::Parking;
  return Rooms::Reception;
}

void GameApp::handleJsonResponse(const std::string &jsonStr) {
  try {
    JsonValue j = JsonValue::parse(jsonStr);

    if (j.isArray()) {
      _inventory->Clear();
      for (const auto &entry : j.asArray()) {
        std::string raw =
            entry.isString() ? entry.asString() : entry["id"].asString("whey");
        const ItemMeta *meta = _manager.getItemMeta(raw);
        if (meta) {
          ItemType t = (meta->type == "BOOSTER") ? ItemType::BOOSTER
                                                 : ItemType::CONSUMABLE;
          _inventory->AddItem(
              Item(meta->name, t, meta->texture, meta->value, 1));
        } else {
          _inventory->AddItem(Item(raw, ItemType::CONSUMABLE,
                                   _manager.getWheyTexture(), 20, 1));
        }
      }
      return;
    }

    if (!j.isObject())
      return;

    if (j.contains("room") && j["room"].isObject()) {
      Rooms curRoom = _world.GetCurrentRoom();
      const JsonValue &rObj = j["room"];

      if (rObj.contains("name") && rObj["name"].isString()) {
        _roomTitle = rObj["name"].asString();
      }
      if (rObj.contains("description") && rObj["description"].isString()) {
        _roomDesc = rObj["description"].asString();
      }
      if (rObj.contains("exits")) {
        _roomExits.clear();
        if (rObj["exits"].isArray()) {
          for (const auto &ex : rObj["exits"].asArray()) {
            if (ex.isString())
              _roomExits.push_back(ex.asString());
          }
        } else if (rObj["exits"].isObject()) {
          const char *dirs[] = {"north", "south", "east", "west", "up", "down"};
          for (const char *d : dirs) {
            if (rObj["exits"].contains(d))
              _roomExits.emplace_back(d);
          }
        }
      }

      if (j.contains("items") && j["items"].isArray()) {
        std::erase_if(_droppedItems, [curRoom](const WorldItem &wi) {
          return wi.room == curRoom;
        });

        float offsetX = 0.0f;
        for (const auto &itemEntry : j["items"].asArray()) {
          std::string itemId = itemEntry.isString()
                                   ? itemEntry.asString()
                                   : itemEntry["id"].asString("whey");
          const ItemMeta *meta = _manager.getItemMeta(itemId);
          std::string displayName = meta ? meta->name : itemId;
          spawnDroppedItem(displayName, curRoom, {420.0f + offsetX, 520.0f});
          offsetX += 90.0f;
        }
      }

      if (j.contains("npcs") && j["npcs"].isArray()) {
        _roomNpcIds.clear();
        for (const auto &npcEntry : j["npcs"].asArray()) {
          _roomNpcIds.push_back(npcEntry.isString()
                                    ? npcEntry.asString()
                                    : npcEntry["id"].asString());
        }
      }

      if (j.contains("players") && j["players"].isArray()) {
        _roomPlayersCount = static_cast<int>(j["players"].asArray().size());
      }
    }

    if (j.contains("server") && j["server"].isNumber()) {
      _serverPlayersCount = j["server"].asInt();
      if (j.contains("room") && j["room"].isArray()) {
        _roomPlayersCount = static_cast<int>(j["room"].asArray().size());
      }
    }

    if (j.contains("dialogue") && j["dialogue"].isString()) {
      std::string npcName = j["npc"].asString("NPC");
      _activeNpcDialogue = npcName + " : " + j["dialogue"].asString();
      pushServerLog(_activeNpcDialogue);
    }

    if (j.contains("hp") && j["hp"].isNumber()) {
      _player.energyRef() = j["hp"].asInt();
    }
  } catch (const std::exception &e) {
    pushServerLog(std::string("Unreadable server reply: ") + e.what());
  }
}

void GameApp::pollServerMessages() {
  if (!_cli)
    return;

  std::string line;
  while (_cli->popReceivedMessage(line)) {
    pushServerLog("<- " + line);

    std::istringstream iss(line);
    std::string tag;
    iss >> tag;

    if (tag == "PLAYER") {
      std::string user;
      std::string roomStr;
      float x = 0.0f;
      float y = 0.0f;
      if (iss >> user >> roomStr >> x >> y && user != _player.getName()) {
        upsertRemotePlayer(user, parseProtocolRoom(roomStr), {x, y});
      }
    } else if (tag == "QUIT") {
      std::string user;
      if (iss >> user) {
        removeRemotePlayer(user);
      }
    } else if (line.starts_with("OK ")) {
      std::string payload = line.substr(3);
      if (!payload.empty() && (payload[0] == '{' || payload[0] == '[')) {
        handleJsonResponse(payload);
      } else if (payload.starts_with("taken=") ||
                 payload.starts_with("dropped=")) {
        _cli->sendToServer("LOOK");
        _cli->sendToServer("INVENTORY");
      }
    } else if (line.starts_with("ERR ")) {
      _chatBox.AddSystemMessage("Erreur serveur : " + line);
    } else if (line.starts_with("EVT GLOBAL CHAT ")) {
      std::string rest = line.substr(16);
      size_t sp = rest.find(' ');
      if (sp != std::string::npos)
        _chatBox.AddMessage(ChatTab::GLOBAL, rest.substr(0, sp),
                            rest.substr(sp + 1), WHITE);
      else
        _chatBox.AddMessage(ChatTab::GLOBAL, "GLOBAL", rest, WHITE);
    } else if (line.starts_with("EVT ROOM CHAT ")) {
      std::string rest = line.substr(14);
      size_t sp = rest.find(' ');
      if (sp != std::string::npos)
        _chatBox.AddMessage(ChatTab::ROOM, rest.substr(0, sp),
                            rest.substr(sp + 1), SKYBLUE);
      else
        _chatBox.AddMessage(ChatTab::ROOM, "ROOM", rest, SKYBLUE);
    } else if (line.starts_with("EVT GROUP CHAT ")) {
      std::string rest = line.substr(15);
      size_t sp = rest.find(' ');
      if (sp != std::string::npos)
        _chatBox.AddMessage(ChatTab::GROUP, rest.substr(0, sp),
                            rest.substr(sp + 1), GREEN);
      else
        _chatBox.AddMessage(ChatTab::GROUP, "GROUP", rest, GREEN);
    } else if (line.starts_with("EVT ROOM PRESENCE ENTER ")) {
      std::string user = line.substr(24);
      if (user != _player.getName()) {
        upsertRemotePlayer(user, _world.GetCurrentRoom(), {500.0f, 450.0f});
        _roomPlayersCount++;
      }
    } else if (line.starts_with("EVT ROOM PRESENCE LEAVE ")) {
      std::string user = line.substr(24);
      removeRemotePlayer(user);
      if (_roomPlayersCount > 1) {
        _roomPlayersCount--;
      }
    }
  }
}

void GameApp::spawnDroppedItem(const std::string &rawName, Rooms room,
                               Vector2 dropPos) {
  ItemType type = ItemType::CONSUMABLE;
  Texture2D tex = _manager.getWheyTexture();
  int val = 25;
  std::string cleanName = "Whey Protein";

  const ItemMeta *meta = _manager.getItemMeta(rawName);
  if (meta) {
    cleanName = meta->name;
    tex = meta->texture;
    val = meta->value;
    type = (meta->type == "BOOSTER") ? ItemType::BOOSTER : ItemType::CONSUMABLE;
  } else if (rawName.find("Creatine") != std::string::npos ||
             rawName.find("creatine") != std::string::npos) {
    cleanName = "Creatine";
    tex = _manager.getCreatineTexture();
    val = 15;
  } else if (rawName.find("Testo") != std::string::npos ||
             rawName.find("testo") != std::string::npos) {
    cleanName = "Testo";
    type = ItemType::BOOSTER;
    tex = _manager.getTestoTexture();
    val = 25;
  } else if (rawName.find("Supplements") != std::string::npos ||
             rawName.find("supplements") != std::string::npos) {
    cleanName = "Supplements";
    tex = _manager.getSupplementsTexture();
    val = 20;
  }

  Rectangle btnPos = {dropPos.x + 15.0f, dropPos.y - 45.0f,
                      _world.GetButtonFrameWidth() * 0.2f,
                      _world.GetButtonFrameHeight() * 0.2f};
  Rectangle btnZone = {dropPos.x - 60.0f, dropPos.y - 60.0f, 180.0f, 180.0f};

  _droppedItems.push_back({room, cleanName, type, tex, val, dropPos,
                           InteractiveButton(btnPos, btnZone, "")});
}

void GameApp::upsertRemotePlayer(const std::string &username, Rooms room,
                                 Vector2 pos) {
  for (auto &rp : _otherPlayers) {
    if (rp.username == username) {
      rp.room = room;
      rp.pos = pos;
      return;
    }
  }
  _otherPlayers.push_back({username, room, pos});
}

void GameApp::removeRemotePlayer(const std::string &username) {
  for (size_t i = 0; i < _otherPlayers.size(); ++i) {
    if (_otherPlayers[i].username == username) {
      _otherPlayers.erase(_otherPlayers.begin() +
                          static_cast<std::ptrdiff_t>(i));
      return;
    }
  }
}

void GameApp::Update(float dt) {
  pollServerMessages();

  if (_lowEnergyTimer > 0.0f)
    _lowEnergyTimer -= dt;

  if (_showQuitConfirm) {
    if (IsKeyPressed(KEY_ESCAPE)) {
      _showQuitConfirm = false;
      return;
    }

    const float panelW = 420.0f;
    const float panelH = 180.0f;
    const float panelX = (static_cast<float>(_screenWidth) - panelW) / 2.0f;
    const float panelY = (static_cast<float>(_screenHeight) - panelH) / 2.0f;

    Rectangle yesBtn = {panelX + 40.0f, panelY + panelH - 60.0f, 150.0f, 40.0f};
    Rectangle noBtn = {panelX + 230.0f, panelY + panelH - 60.0f, 150.0f, 40.0f};

    if (IsKeyPressed(KEY_ENTER) ||
        (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
         CheckCollisionPointRec(GetMousePosition(), yesBtn))) {
      _shouldQuit = true;
      return;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(GetMousePosition(), noBtn)) {
      _showQuitConfirm = false;
      return;
    }
    return;
  }

  if (!_activeNpcDialogue.empty() &&
      (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER))) {
    _activeNpcDialogue.clear();
    return;
  }

  auto sendCb = [this](const std::string &c) { sendNetworkCommand(c); };

  bool canInteractUi = !_miniGames.IsAnyActive() && !_inventory->IsOpen() &&
                       !_questLog.IsOpen() && !_world.IsTalking();
  if (canInteractUi || _chatBox.IsFocused()) {
    _chatBox.Update(sendCb);
  }

  bool isChatFocused = _chatBox.IsFocused();
  if (!isChatFocused && canInteractUi) {
    if (IsKeyPressed(KEY_L)) {
      _showLogs = !_showLogs;
    }
    if (IsKeyPressed(KEY_TAB)) {
      if (_chatChannel == "GLOBAL")
        _chatChannel = "ROOM";
      else if (_chatChannel == "ROOM")
        _chatChannel = "GROUP";
      else
        _chatChannel = "GLOBAL";
    }
  }

  bool canToggleMenu =
      !_miniGames.IsAnyActive() && !isChatFocused && !_world.IsTalking();

  if (canToggleMenu && !_questLog.IsOpen() && IsKeyPressed(KEY_I))
    _inventory->Toggle();
  if (canToggleMenu && !_inventory->IsOpen() && IsKeyPressed(KEY_Q))
    _questLog.Toggle();

  if (_inventory->IsOpen()) {
    std::string cmd =
        _inventory->Update(GetMousePosition(), _screenWidth, _screenHeight,
                           _player.energyRef(), _player.getMaxEnergy());
    if (!cmd.empty()) {
      if (cmd.starts_with("use ")) {
        _lowEnergyTimer = 0.0f;
      } else if (cmd.starts_with("drop ")) {
        Vector2 pPos = _world.GetPlayerPos();
        spawnDroppedItem(cmd.substr(5), _world.GetCurrentRoom(),
                         {pPos.x + 20.0f, pPos.y + 130.0f});
      }
      sendNetworkCommand(cmd);
    }
    return;
  }

  if (_questLog.IsOpen()) {
    std::string qCmd =
        _questLog.Update(GetMousePosition(), _screenWidth, _screenHeight);
    if (!qCmd.empty())
      sendNetworkCommand(qCmd);
    return;
  }

  if (_miniGames.IsAnyActive()) {
    _miniGames.Update(dt, _player, *_inventory, _questLog, _manager, sendCb);
    return;
  }

  if (!isChatFocused && !_world.IsTalking() && IsKeyPressed(KEY_ESCAPE)) {
    if (_showLogs) {
      _showLogs = false;
      return;
    }
    _showQuitConfirm = true;
    return;
  }

  bool canMoveInWorld = !isChatFocused;
  _world.Update(_screenWidth, _screenHeight, canMoveInWorld, _player,
                *_inventory, _questLog, _miniGames, _droppedItems,
                _lowEnergyTimer, sendCb);
}

void GameApp::drawScene() {
  Rooms currentRoom = _world.GetCurrentRoom();
  Texture2D buttonTexture = _manager.getButtonsTextures();

  _world.DrawRoom(_screenWidth, _screenHeight);

  for (auto &wItem : _droppedItems) {
    if (wItem.room == currentRoom) {
      DrawTextureEx(wItem.texture, wItem.pos, 0.0f, 0.25f, WHITE);
      wItem.pickupButton.Draw(buttonTexture, _world.GetButtonFrameWidth(),
                              _world.GetButtonFrameHeight(),
                              _world.GetCropOffset());
    }
  }

  HudRenderer::DrawControlsBox(_screenHeight);
  const auto &pTextures = _manager.getPlayerTextures();
  auto it = pTextures.find("guy_front");
  if (it != pTextures.end() && !_miniGames.IsAnyActive()) {
    HudRenderer::DrawRemotePlayers(_otherPlayers, currentRoom, it->second,
                                   _world.GetPlayerScale());
  }

  _miniGames.Draw(_screenWidth, _screenHeight, _player);

  HudRenderer::DrawLowEnergyWarning(_screenWidth, _lowEnergyTimer);
  HudRenderer::DrawPlayerHud(_player);

  // Barre des commandes globales RFC (les actions en jeu envoient MOVE, TALK,
  // TAKE, DROP, ATTACK, QUEST)
  {
    const char *actions[] = {"LOOK", "STATUS", "QUESTS",
                             "WHO",  "GROUP",  "QUIT"};
    const float btnW = 78.0f;
    const float btnH = 30.0f;
    const float gap = 6.0f;
    float startX =
        (static_cast<float>(_screenWidth) - (6 * btnW + 5 * gap)) / 2.0f;
    Vector2 mouse = GetMousePosition();

    for (int i = 0; i < 6; ++i) {
      Rectangle r = {startX + i * (btnW + gap), 14.0f, btnW, btnH};
      bool hover = CheckCollisionPointRec(mouse, r);
      bool isQuit = (i == 5);
      Color bg = isQuit ? (hover ? RED : MAROON)
                        : (hover ? DARKBLUE : Fade(BLACK, 0.78f));

      DrawRectangleRounded(r, 0.2f, 6, bg);
      DrawRectangleRoundedLinesEx(r, 0.2f, 6, 1.0f, Fade(WHITE, 0.4f));
      int tw = UiFont::Measure(actions[i], 14);
      UiFont::Draw(actions[i], static_cast<int>(r.x + (btnW - tw) / 2.0f),
                   static_cast<int>(r.y + 8), 14, WHITE);

      if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        sendNetworkCommand(actions[i]);
      }
    }
  }

  _questLog.DrawTracker(_screenWidth);
  HudRenderer::DrawServerStats(_screenWidth, _roomPlayersCount,
                               _serverPlayersCount, _chatChannel);
  if (_showLogs) {
    HudRenderer::DrawServerLogs(_screenWidth, _screenHeight, _serverLogs,
                                _chatBox.IsFocused());
  }
  _chatBox.Draw(_screenWidth, _screenHeight);

  if (!_miniGames.IsAnyActive()) {
    _world.DrawPlayerAndDialogs(_screenWidth, _screenHeight,
                                _miniGames.IsExercising(), true);
  }

  if (!_activeNpcDialogue.empty()) {
    DrawRectangle(50, _screenHeight - 175, _screenWidth - 100, 95,
                  Fade(DARKBLUE, 0.92f));
    DrawRectangleLines(50, _screenHeight - 175, _screenWidth - 100, 95, GOLD);
    UiFont::Draw(_activeNpcDialogue.c_str(), 70, _screenHeight - 150, 20,
                 WHITE);
    UiFont::Draw("[ENTER / ESC] Close", _screenWidth - 260, _screenHeight - 105,
                 14, LIGHTGRAY);
  }

  _inventory->Draw(_screenWidth, _screenHeight);
  _questLog.DrawJournal(_screenWidth, _screenHeight);

  if (_showQuitConfirm) {
    DrawRectangle(0, 0, _screenWidth, _screenHeight, Fade(BLACK, 0.65f));

    const float panelW = 420.0f;
    const float panelH = 180.0f;
    const float panelX = (static_cast<float>(_screenWidth) - panelW) / 2.0f;
    const float panelY = (static_cast<float>(_screenHeight) - panelH) / 2.0f;

    DrawRectangleRounded({panelX, panelY, panelW, panelH}, 0.08f, 8,
                         {30, 32, 40, 250});
    DrawRectangleRoundedLinesEx({panelX, panelY, panelW, panelH}, 0.08f, 8,
                                2.0f, LIGHTGRAY);

    const char *title = "Quitter la partie ?";
    int titleW = UiFont::Measure(title, 24);
    UiFont::Draw(title, static_cast<int>(panelX + (panelW - titleW) / 2.0f),
                 static_cast<int>(panelY + 35), 24, WHITE);

    Rectangle yesBtn = {panelX + 40.0f, panelY + panelH - 60.0f, 150.0f, 40.0f};
    Rectangle noBtn = {panelX + 230.0f, panelY + panelH - 60.0f, 150.0f, 40.0f};

    DrawRectangleRec(yesBtn, MAROON);
    DrawRectangleLinesEx(yesBtn, 1.5f, WHITE);
    UiFont::Draw("OUI [Enter]", static_cast<int>(yesBtn.x + 22),
                 static_cast<int>(yesBtn.y + 10), 18, WHITE);

    DrawRectangleRec(noBtn, DARKGRAY);
    DrawRectangleLinesEx(noBtn, 1.5f, WHITE);
    UiFont::Draw("NON [Esc]", static_cast<int>(noBtn.x + 30),
                 static_cast<int>(noBtn.y + 10), 18, WHITE);
  }
  Vector2 m = GetMousePosition();
  std::string mouseTxt = "X: " + std::to_string(static_cast<int>(m.x)) +
                         " | Y: " + std::to_string(static_cast<int>(m.y));
  int boxX = std::min(static_cast<int>(m.x) + 15, _screenWidth - 145);
  int boxY = std::min(static_cast<int>(m.y) + 15, _screenHeight - 35);
  DrawRectangle(boxX, boxY, 500, 26, Fade(BLACK, 0.85f));
  UiFont::Draw(mouseTxt.c_str(), boxX + 8, boxY + 5, 16, WHITE);
}
