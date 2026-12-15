#include "gui/game_app.hpp"
#include "gui/hud_renderer.hpp"
#include "gui/json_parser.hpp"
#include "gui/ui_font.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>

namespace {

// The first word of a command, in upper case ("take whey" -> "TAKE")
std::string commandKeyword(const std::string &command) {
  std::string keyword = command.substr(0, command.find(' '));
  for (char &c : keyword)
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return keyword;
}

// What follows the first word ("take Whey Protein" -> "Whey Protein")
std::string commandArgument(const std::string &command) {
  const size_t space = command.find(' ');
  return (space == std::string::npos) ? "" : command.substr(space + 1);
}

bool sameText(const std::string &a, const std::string &b) {
  return std::ranges::equal(a, b, [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) ==
           std::tolower(static_cast<unsigned char>(y));
  });
}

std::string joined(const std::vector<std::string> &parts) {
  std::string out;
  for (const auto &part : parts)
    out += (out.empty() ? "" : ", ") + part;
  return out.empty() ? "-" : out;
}

// A reply too long for one line of the chat box (LOOK)
std::string clipped(const std::string &text, size_t size = 60) {
  return (text.size() > size) ? text.substr(0, size - 3) + "..." : text;
}

} // namespace

bool GameApp::Init(const std::string &ip, int port,
                   const std::string &username) {
  _cli = std::make_unique<Cli>(ip, port);
  if (!_cli->isConnected()) {
    std::cerr << "Error: cannot connect to server " << ip << ":" << port
              << "\n";
    return false;
  }

  // The greeting, then CONNECT, before the window opens: a refused name is
  // reported in the terminal.
  std::string line;
  if (!waitForReply(line, 3.0) || !line.starts_with("OK")) {
    std::cerr << "Error: no greeting from the server " << ip << ":" << port
              << "\n";
    return false;
  }
  pushServerLog("<- " + line);
  pushServerLog("-> CONNECT " + username);
  _cli->sendToServer("CONNECT " + username);
  if (!waitForReply(line, 3.0)) {
    std::cerr << "Error: the server did not answer CONNECT\n";
    return false;
  }
  if (!line.starts_with("OK")) {
    std::cerr << "Error: the server refused the name '" << username
              << "': " << line << "\n";
    return false;
  }
  pushServerLog("<- " + line);

  _player = Player(username, 100);
  _chatBox.SetUsername(username);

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
  _inventory = std::make_unique<Inventory>();
  _miniGames.Init(_manager);
  _world.Init(_manager, _screenWidth, _screenHeight);

  // Everything shown comes from the server
  sendCommand("LOOK");
  sendCommand("WHO");
  sendCommand("INVENTORY");
  sendCommand("STATUS");
  sendCommand("QUESTS");

  std::string connMsg =
      "Connecte au serveur " + ip + ":" + std::to_string(port);
  pushServerLog(connMsg);
  _chatBox.AddSystemMessage(connMsg);
  return true;
}

// The next OK or ERR line, waiting at most `seconds`. Events received
// meanwhile are kept for pollServerMessages().
bool GameApp::waitForReply(std::string &line, double seconds) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
  while (std::chrono::steady_clock::now() < deadline && _cli->isConnected()) {
    while (_cli->popReceivedMessage(line)) {
      if (!line.starts_with("EVT "))
        return true;
      _earlyEvents.push_back(line);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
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
  updateViewport(windowWidth, windowHeight);
}

void GameApp::updateViewport(int windowWidth, int windowHeight) {
  if (windowWidth <= 0 || windowHeight <= 0) {
    return;
  }
  if (windowWidth != _windowWidth || windowHeight != _windowHeight) {
    _windowWidth = windowWidth;
    _windowHeight = windowHeight;
    _canvasScale = std::min(static_cast<float>(windowWidth) / VIRTUAL_WIDTH,
                            static_cast<float>(windowHeight) / VIRTUAL_HEIGHT);
    const float width = VIRTUAL_WIDTH * _canvasScale;
    const float height = VIRTUAL_HEIGHT * _canvasScale;
    _canvasDest = {.x = (static_cast<float>(windowWidth) - width) / 2.0f,
                   .y = (static_cast<float>(windowHeight) - height) / 2.0f,
                   .width = width,
                   .height = height};
  }
  // Raylib's FramebufferSizeCallback / WindowContentScaleCallback resets
  // Mouse.scale after ToggleFullscreen(), so re-apply every frame.
  SetMouseOffset(-static_cast<int>(_canvasDest.x),
                 -static_cast<int>(_canvasDest.y));
  SetMouseScale(1.0f / _canvasScale, 1.0f / _canvasScale);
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

void GameApp::sendCommand(const std::string &cmd, bool fromUser) {
  if (!_cli || !_cli->isConnected())
    return;
  pushServerLog("-> " + cmd);
  _pending.push_back({cmd, fromUser});
  _cli->sendToServer(cmd);
}

// An action of the player, in the GUI's words ("take Whey Protein", "move
// muscu"...) or as typed in the chat after "/": sent as an RFC command.
void GameApp::sendNetworkCommand(const std::string &cmd) {
  if (cmd.empty())
    return;

  std::string serverCmd = cmd;
  const std::string keyword = commandKeyword(cmd);
  const std::string argument = commandArgument(cmd);

  if (cmd.starts_with("say ")) {
    std::string msg = cmd.substr(4);
    const std::string channel = _chatBox.GetChatChannel();
    ChatTab tab = (channel == "ROOM")    ? ChatTab::ROOM
                  : (channel == "GROUP") ? ChatTab::GROUP
                                         : ChatTab::GLOBAL;
    _chatBox.AddMessage(tab, _player.getName(), msg, WHITE);
    serverCmd = "CHAT " + channel + " " + msg;
  } else if (cmd.starts_with("whisper ")) {
    serverCmd = "CHAT GROUP " + cmd.substr(8);
  } else if (keyword == "MOVE" && !argument.empty()) {
    // The GUI names the room it walks into; the RFC moves by direction
    const std::string direction = directionTo(argument);
    serverCmd = "MOVE " + direction;
    // Where the player is going, for the direction of a next MOVE sent
    // before LOOK answers (a LOOK sets it again)
    const auto exits = _knownExits.find(_serverRoom);
    _serverRoom =
        (exits != _knownExits.end() && exits->second.contains(direction))
            ? exits->second.at(direction)
            : argument;
  } else if (keyword == "TAKE" || keyword == "DROP" || keyword == "USE" ||
             keyword == "BUY") {
    serverCmd = keyword + " " + argument;
  } else if (cmd == "QUIT") {
    _showQuitConfirm = true;
    return;
  } else if (cmd == "GROUP") {
    // GROUP needs a sub-command: the player types it
    _chatBox.StartInput("/GROUP ");
    return;
  } else if (cmd == "QUESTS") {
    _questLog.SetOpen(true);
  }

  sendCommand(serverCmd, true);
}

// The direction of the exit of the server's current room that leads to
// `roomId` (from its LOOK), or `roomId` itself if it is not an exit there.
std::string GameApp::directionTo(const std::string &roomId) const {
  const auto exits = _knownExits.find(_serverRoom);
  if (exits != _knownExits.end()) {
    for (const auto &[direction, room] : exits->second) {
      if (room == roomId)
        return direction;
    }
  }
  return roomId;
}

bool GameApp::isMovePending() const {
  return std::ranges::any_of(_pending, [](const PendingCommand &c) {
    return commandKeyword(c.text) == "MOVE";
  });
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

// A room this GUI has a screen for
bool GameApp::isKnownRoom(const std::string &roomName) {
  return roomToProtocolName(parseProtocolRoom(roomName)) == roomName;
}

// The NPC id for what was typed after TALK (an id or a display name)
std::string GameApp::npcIdFor(const std::string &target) const {
  for (const auto &id : _roomNpcIds) {
    if (sameText(id, target) || sameText(_manager.getNpcName(id), target))
      return id;
  }
  return target;
}

void GameApp::pollServerMessages() {
  if (!_cli)
    return;

  std::string line;
  while (!_earlyEvents.empty()) {
    line = _earlyEvents.front();
    _earlyEvents.pop_front();
    pushServerLog("<- " + line);
    handleEvent(line);
  }
  while (_cli->popReceivedMessage(line)) {
    pushServerLog("<- " + line);
    if (line.starts_with("EVT ")) {
      handleEvent(line);
    } else if (line.starts_with("OK") || line.starts_with("ERR")) {
      PendingCommand command;
      if (!_pending.empty()) {
        command = _pending.front();
        _pending.pop_front();
      }
      handleReply(command, line);
    }
  }
}

void GameApp::handleReply(const PendingCommand &command,
                          const std::string &line) {
  const std::string keyword = commandKeyword(command.text);
  const std::string argument = commandArgument(command.text);
  if (!line.starts_with("OK")) {
    handleError(keyword, line);
    return;
  }
  if (command.fromUser && keyword != "CHAT")
    _chatBox.AddSystemMessage(clipped(command.text + " -> " + line));

  const std::string payload = (line.size() > 3) ? line.substr(3) : "";
  JsonValue j;
  if (!payload.empty() && (payload[0] == '{' || payload[0] == '[')) {
    try {
      j = JsonValue::parse(payload);
    } catch (const std::exception &e) {
      pushServerLog(std::string("Unreadable server reply: ") + e.what());
    }
  }

  if (keyword == "LOOK") {
    handleLook(j);
  } else if (keyword == "WHO") {
    // RFC: OK players=<n>; also the subject's {"room": [...], "server": n}
    if (payload.starts_with("players=")) {
      _serverPlayersCount = std::atoi(payload.c_str() + 8);
    } else if (j.isObject() && j.contains("server")) {
      _serverPlayersCount = j["server"].asInt(_serverPlayersCount);
    }
  } else if (keyword == "INVENTORY") {
    handleInventory(j);
  } else if (keyword == "STATUS") {
    handleStatus(j);
  } else if (keyword == "QUESTS") {
    handleQuests(j);
  } else if (keyword == "QUEST") {
    if (j.isObject())
      _questLog.SetDescription(j["quest_id"].asString(),
                               j["description"].asString());
    sendCommand("QUESTS");
  } else if (keyword == "TALK") {
    handleTalk(argument, payload);
    sendCommand("QUESTS"); // TALK can complete a quest...
    sendCommand("STATUS"); // ...which gives XP
  } else if (keyword == "MOVE") {
    sendCommand("LOOK");
    sendCommand("WHO");
  } else if (keyword == "TAKE" || keyword == "DROP") {
    sendCommand("LOOK");
    sendCommand("INVENTORY");
    if (keyword == "TAKE") {
      sendCommand("QUESTS");
      sendCommand("STATUS");
    }
  } else if (keyword == "BUY" || keyword == "USE") {
    if (keyword == "BUY") {
      std::string bought =
          payload.starts_with("bought=") ? payload.substr(7) : argument;
      const ItemMeta *meta = _manager.getItemMeta(bought);
      _miniGames.OnShopReply(true,
                             "Bought " + (meta ? meta->name : bought) + "!");
      sendCommand("LOOK");
      sendCommand("QUESTS");
    }
    sendCommand("INVENTORY");
    sendCommand("STATUS");
  } else if (keyword == "TRAIN" || keyword == "REST") {
    sendCommand("STATUS");
    sendCommand("QUESTS");
  } else if (keyword == "ATTACK" || keyword == "DEFEND" || keyword == "FLEE") {
    handleCombat(j);
  } else if (keyword == "GROUP") {
    _chatBox.AddMessage(ChatTab::GROUP, "GROUP",
                        payload.empty() ? "OK" : payload, GREEN);
  }
}

void GameApp::handleError(const std::string &keyword, const std::string &line) {
  // QUEST is sent at each talk with a quest giver: having no quest left is
  // not worth a message
  if (keyword == "BUY" && line.starts_with("ERR 404")) {
    _chatBox.AddSystemMessage("The vendor has none left (" + line + ")");
    _miniGames.OnShopReply(false, "Out of stock!");
  } else if (keyword == "BUY") {
    _chatBox.AddSystemMessage("Erreur serveur : " + line);
    _miniGames.OnShopReply(false, line);
  } else if (!(keyword == "QUEST" && line.starts_with("ERR 406"))) {
    _chatBox.AddSystemMessage("Erreur serveur : " + line);
  }

  if (keyword == "ATTACK" || keyword == "DEFEND" || keyword == "FLEE") {
    _miniGames.OnCombatRefused();
  } else if (keyword == "TRAIN") {
    _miniGames.CancelExercise();
    if (line.starts_with("ERR 409"))
      _lowEnergyTimer = 2.5f;
  } else if (keyword == "TAKE" || keyword == "DROP" || keyword == "BUY" ||
             keyword == "USE") {
    // Undo what the screen did at once (item picked up, dropped, used)
    sendCommand("LOOK");
    sendCommand("INVENTORY");
    sendCommand("STATUS");
  } else if (keyword == "MOVE") {
    sendCommand("LOOK"); // the player goes back to the server's room
  }
}

// RFC 6.2 events
void GameApp::handleEvent(const std::string &line) {
  std::istringstream iss(line.substr(4));
  std::string scope;
  std::string type;
  iss >> scope >> type;
  std::string rest;
  std::getline(iss >> std::ws, rest);
  const std::string sender = rest.substr(0, rest.find(' '));
  const std::string message = commandArgument(rest);

  if (type == "CHAT") {
    if (sender == _player.getName())
      return; // already shown when sent
    if (scope == "GLOBAL")
      _chatBox.AddMessage(ChatTab::GLOBAL, sender, message, WHITE);
    else if (scope == "ROOM")
      _chatBox.AddMessage(ChatTab::ROOM, sender, message, SKYBLUE);
    else if (scope == "GROUP")
      _chatBox.AddMessage(ChatTab::GROUP, sender, message, GREEN);
  } else if (scope == "ROOM" && type == "PRESENCE") {
    std::istringstream presence(rest);
    std::string action;
    std::string user;
    presence >> action >> user;
    if (user.empty() || user == _player.getName())
      return;
    if (action == "ENTER") {
      const float x =
          500.0f + (80.0f * static_cast<float>(_otherPlayers.size()));
      upsertRemotePlayer(user, _world.GetCurrentRoom(), {x, 450.0f});
    } else if (action == "LEAVE") {
      removeRemotePlayer(user);
    }
    _roomPlayersCount = static_cast<int>(_otherPlayers.size()) + 1;
  } else if (scope == "STATS" && type.starts_with("players=")) {
    _serverPlayersCount = std::atoi(type.c_str() + 8);
  } else if (scope == "GROUP" && type == "INVITE") {
    _chatBox.AddMessage(ChatTab::GROUP, "GROUP",
                        sender + " invites you: /GROUP JOIN " + sender, GOLD);
  } else if (scope == "GROUP" && (type == "JOIN" || type == "LEAVE")) {
    _chatBox.AddMessage(ChatTab::GROUP, "GROUP",
                        sender + (type == "JOIN" ? " joined" : " left"), GOLD);
  } else {
    _chatBox.AddSystemMessage(clipped(line));
  }
}

// LOOK: the room's name, description, exits, items, NPCs and players
void GameApp::handleLook(const JsonValue &j) {
  if (!j.isObject() || !j.contains("room") || !j["room"].isObject())
    return;
  const JsonValue &rObj = j["room"];
  const std::string roomId = rObj["id"].asString();
  const bool known = isKnownRoom(roomId);
  const Rooms room =
      known ? parseProtocolRoom(roomId) : _world.GetCurrentRoom();

  // The screen follows the server, unless a MOVE is on its way
  if (!isMovePending()) {
    if (known)
      _world.SyncRoom(room);
    if (!roomId.empty())
      _serverRoom = roomId;
  }

  _roomTitle = rObj["name"].asString(roomId);
  _roomDesc = rObj["description"].asString();
  _roomExits.clear();
  if (rObj.contains("exits") && rObj["exits"].isObject()) {
    auto &exits = _knownExits[roomId];
    exits.clear();
    for (const auto &[direction, target] : rObj["exits"].asObject()) {
      exits[direction] = target.asString();
      _roomExits.push_back(direction);
    }
  }

  std::vector<std::string> itemNames;
  if (j.contains("items") && j["items"].isArray()) {
    // Keep the drop coordinates of items already on the floor in this room,
    // and only spawn items on the floor outside the reception shop unless they
    // were explicitly dropped there.
    std::vector<WorldItem> existing;
    for (auto it = _droppedItems.begin(); it != _droppedItems.end();) {
      if (it->room == room) {
        existing.push_back(std::move(*it));
        it = _droppedItems.erase(it);
      } else {
        ++it;
      }
    }
    float offsetX = 0.0f;
    for (const auto &itemEntry : j["items"].asArray()) {
      std::string itemId = itemEntry.isString()
                               ? itemEntry.asString()
                               : itemEntry["id"].asString("whey");
      const ItemMeta *meta = _manager.getItemMeta(itemId);
      std::string displayName = meta ? meta->name : itemId;
      itemNames.push_back(displayName);
      auto prev = std::ranges::find(existing, displayName, &WorldItem::name);
      if (prev != existing.end()) {
        _droppedItems.push_back(std::move(*prev));
        existing.erase(prev);
      } else if (roomId != "reception") {
        spawnDroppedItem(displayName, room, {420.0f + offsetX, 520.0f});
        offsetX += 90.0f;
      }
    }
  }

  std::vector<std::string> npcNames;
  if (j.contains("npcs") && j["npcs"].isArray()) {
    _roomNpcIds.clear();
    for (const auto &npcEntry : j["npcs"].asArray()) {
      _roomNpcIds.push_back(npcEntry.isString() ? npcEntry.asString()
                                                : npcEntry["id"].asString());
      npcNames.push_back(_manager.getNpcName(_roomNpcIds.back()));
    }
  }

  if (j.contains("players") && j["players"].isArray()) {
    _otherPlayers.clear();
    for (const auto &entry : j["players"].asArray()) {
      const std::string user = entry.asString();
      if (user.empty() || user == _player.getName())
        continue;
      const float x =
          500.0f + (80.0f * static_cast<float>(_otherPlayers.size()));
      _otherPlayers.push_back({user, room, {x, 450.0f}});
    }
    _roomPlayersCount = static_cast<int>(_otherPlayers.size()) + 1;
  }

  _roomInfoLines = {"Exits: " + joined(_roomExits), "NPCs: " + joined(npcNames),
                    "Items: " + joined(itemNames)};

  // The receptionist greets newcomers with the first quest
  if (!_askedFirstQuest &&
      std::ranges::find(_roomNpcIds, "receptionist") != _roomNpcIds.end()) {
    _askedFirstQuest = true;
    sendCommand("QUEST receptionist");
  }
}

void GameApp::handleInventory(const JsonValue &j) {
  if (!j.isArray())
    return;
  _inventory->Clear();
  for (const auto &entry : j.asArray()) {
    std::string raw =
        entry.isString() ? entry.asString() : entry["id"].asString("whey");
    const ItemMeta *meta = _manager.getItemMeta(raw);
    if (meta) {
      ItemType t =
          (meta->type == "BOOSTER") ? ItemType::BOOSTER : ItemType::CONSUMABLE;
      _inventory->AddItem(Item(meta->name, t, meta->texture, meta->value, 1));
    } else {
      _inventory->AddItem(
          Item(raw, ItemType::CONSUMABLE, _manager.getWheyTexture(), 20, 1));
    }
  }
}

// STATUS: HP, and this server's level and XP (kept if a server has none)
void GameApp::handleStatus(const JsonValue &j) {
  if (!j.isObject() || !j.contains("hp"))
    return;
  _player.setStats(j["hp"].asInt(), j["max_hp"].asInt(_player.getMaxEnergy()),
                   j["level"].asInt(_player.getLevel()),
                   j["xp"].asInt(_player.getXp()));
}

// QUESTS: [{"quest_id", "status": "active"|"completed", "progress": "a/b"}]
void GameApp::handleQuests(const JsonValue &j) {
  if (!j.isArray())
    return;
  std::vector<ServerQuest> quests;
  for (const auto &entry : j.asArray()) {
    if (!entry.isObject())
      continue;
    ServerQuest quest;
    quest.id = entry["quest_id"].asString();
    quest.status = (entry["status"].asString() == "completed")
                       ? QuestStatus::COMPLETED
                       : QuestStatus::IN_PROGRESS;
    const std::string progress = entry["progress"].asString();
    const size_t slash = progress.find('/');
    if (slash != std::string::npos) {
      quest.progress = std::atoi(progress.c_str());
      quest.goal = std::atoi(progress.c_str() + slash + 1);
    }
    if (quest.status == QuestStatus::COMPLETED)
      quest.progress = quest.goal;
    quests.push_back(quest);
  }
  _questLog.Sync(quests);
}

// ATTACK, DEFEND, FLEE: {"attacker_hp", "target_hp", "damage",
// "damage_taken", "status"[, "respawn_hp"]}
void GameApp::handleCombat(const JsonValue &j) {
  if (!j.isObject()) {
    _miniGames.OnCombatRefused();
    return;
  }
  CombatReply reply;
  reply.attackerHp = j["attacker_hp"].asInt(_player.getEnergy());
  reply.targetHp = j["target_hp"].asInt();
  reply.damage = j["damage"].asInt();
  reply.taken = j["damage_taken"].asInt();
  reply.status = j["status"].asString("combat");
  if (reply.status == "combat" && reply.targetHp <= 0)
    reply.status = "victory";
  reply.respawnHp = j["respawn_hp"].asInt(-1);
  _miniGames.OnCombatReply(reply);

  if (reply.status != "combat") { // the fight is over: XP, quests, HP
    sendCommand("STATUS");
    sendCommand("QUESTS");
  }
  if (reply.status == "defeat") { // respawned in the reception
    sendCommand("LOOK");
    sendCommand("WHO");
  }
}

// TALK: "OK <dialogue>" (RFC), or the subject's {"npc", "dialogue"}
void GameApp::handleTalk(const std::string &npc, const std::string &payload) {
  std::string dialogue = payload;
  if (payload.starts_with("{")) {
    try {
      dialogue = JsonValue::parse(payload)["dialogue"].asString(payload);
    } catch (const std::exception &) {
      dialogue = payload;
    }
  }
  const std::string npcId = npcIdFor(npc);
  if (!_world.ShowNpcDialogue(npcId, dialogue)) {
    _activeNpcDialogue = _manager.getNpcName(npcId) + " : " + dialogue;
  }
}

void GameApp::spawnDroppedItem(const std::string &rawName, Rooms room,
                               Vector2 dropPos) {
  ItemType type = ItemType::CONSUMABLE;
  Texture2D tex = _manager.getWheyTexture();
  int val = 25;
  std::string cleanName = rawName;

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
  updateViewport(GetScreenWidth(), GetScreenHeight());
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
      _chatBox.CycleChatTab();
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
    _miniGames.Update(dt, _player, sendCb);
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
                _miniGames, _droppedItems, _lowEnergyTimer, sendCb);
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
  HudRenderer::DrawRoomInfo(_screenHeight, _roomTitle, _roomDesc,
                            _roomInfoLines);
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
                               _serverPlayersCount, _chatBox.GetChatChannel());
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
}
