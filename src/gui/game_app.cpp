#include "gui/game_app.hpp"
#include "gui/ui_font.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace {

// "a b c" -> {"a", "b c"}
std::pair<std::string, std::string> Split(const std::string &text) {
  const size_t space = text.find(' ');
  if (space == std::string::npos)
    return {text, ""};
  return {text.substr(0, space), text.substr(space + 1)};
}

std::string Upper(std::string text) {
  for (char &c : text)
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return text;
}

// "players=3" -> "3"
std::string ValueOf(const std::string &text) {
  const size_t equal = text.find('=');
  return equal == std::string::npos ? "" : text.substr(equal + 1);
}

std::vector<std::string> Strings(const JsonValue &array) {
  std::vector<std::string> strings;
  for (const JsonValue &value : array.asArray())
    strings.push_back(value.asString());
  return strings;
}

ExerciseType Exercise(const std::string &machine) {
  if (machine == "bench")
    return ExerciseType::BENCH;
  if (machine == "press")
    return ExerciseType::SQUATS;
  return ExerciseType::SPRINT;
}

// Button `i` of the action bar (top centre)
Rectangle ActionRect(size_t i, size_t count) {
  const float w = 110.0f;
  const float gap = 6.0f;
  const float x = (VIRTUAL_WIDTH - (count * w + (count - 1) * gap)) / 2.0f;
  return {x + i * (w + gap), 14.0f, w, 30.0f};
}

} // namespace

bool GameApp::Init(const std::string &ip, int port,
                   const std::string &username) {
  _cli = std::make_unique<Cli>(ip, port);
  if (!_cli->isConnected()) {
    return false; // Cli printed the error
  }
  _username = username;
  _chatBox.SetUsername(username);

  SetConfigFlags(FLAG_WINDOW_TOPMOST | FLAG_WINDOW_UNDECORATED);
  InitWindow(_screenWidth, _screenHeight, "TAP - Gym Adventure");
  UiFont::Init();
  SetExitKey(KEY_NULL);

  const int monitor = GetCurrentMonitor();
  const int realWidth = GetMonitorWidth(monitor);
  const int realHeight = GetMonitorHeight(monitor);
  SetWindowSize(realWidth, realHeight);
  ToggleFullscreen();
  SetTargetFPS(60);

  // The game keeps its 1920x1080 coordinates; only the final image is
  // scaled to the monitor, keeping the aspect ratio.
  _frame = LoadRenderTexture(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
  SetTextureFilter(_frame.texture, TEXTURE_FILTER_BILINEAR);
  _frameScale = std::min(static_cast<float>(realWidth) / VIRTUAL_WIDTH,
                         static_cast<float>(realHeight) / VIRTUAL_HEIGHT);
  _frameOffset = {(realWidth - VIRTUAL_WIDTH * _frameScale) / 2.0f,
                  (realHeight - VIRTUAL_HEIGHT * _frameScale) / 2.0f};
  // GetMousePosition() then returns game coordinates
  SetMouseOffset(static_cast<int>(-_frameOffset.x),
                 static_cast<int>(-_frameOffset.y));
  SetMouseScale(1.0f / _frameScale, 1.0f / _frameScale);

  _manager.LoadAll();
  _inventory = std::make_unique<Inventory>(_manager);
  _miniGames.Init(_manager);
  _world.Init(_manager);

  // Log in, then ask for everything the screen shows
  Send("CONNECT " + username);
  for (const char *command : {"LOOK", "INVENTORY", "QUESTS", "STATUS", "WHO"})
    Send(command);
  _chatBox.AddSystemMessage("Connected to " + ip + ":" + std::to_string(port));
  return true;
}

void GameApp::Shutdown() {
  if (_cli && _cli->isConnected()) {
    _cli->sendToServer("QUIT");
  }
  _cli.reset();
  UnloadRenderTexture(_frame);
  _manager.UnloadAll();
  UiFont::Unload();
  CloseWindow();
}

// ---------------------------------------------------------------- network

void GameApp::Send(const std::string &command) {
  if (!_cli->isConnected())
    return;
  _cli->sendToServer(command);
  _pending.push_back(command);
  Log("-> " + command);
}

void GameApp::PollServer() {
  std::string line;
  while (_cli->popReceivedMessage(line)) {
    Log("<- " + line);
    try {
      OnLine(line);
    } catch (const std::exception &) {
      // A reply the GUI cannot read must not stop the game
      _chatBox.AddSystemMessage("Unreadable message: " + line);
    }
  }
  if (!_cli->isConnected() && _fatal.empty()) {
    _fatal = "Connection to the server lost";
  }
}

void GameApp::OnLine(const std::string &line) {
  if (line.rfind("EVT ", 0) == 0) {
    OnEvent(line);
    return;
  }
  if (!_greeted && line.rfind("OK hello", 0) == 0) {
    _greeted = true; // sent once, when the connection opens
    return;
  }
  if (_pending.empty()) {
    _chatBox.AddSystemMessage(line); // not expected: just show it
    return;
  }
  const std::string command = _pending.front();
  _pending.pop_front();
  OnReply(command, line);
}

void GameApp::OnReply(const std::string &command, const std::string &line) {
  const auto [first, arg] = Split(command);
  const std::string name = Upper(first);
  if (line.rfind("ERR", 0) == 0) {
    OnError(name, arg, line);
    return;
  }
  const std::string payload = line.size() > 3 ? line.substr(3) : "";

  if (name == "CONNECT") {
    _loggedIn = true;
    Notice("Welcome to the gym, " + _username + "!");
  } else if (name == "LOOK") {
    OnLook(JsonValue::parse(payload));
  } else if (name == "MOVE") { // room=<id>
    _world.EnterRoom(roomFromProtocolName(ValueOf(payload)));
    Send("LOOK");
  } else if (name == "TAKE") { // taken=<id>; may complete a quest
    for (const char *refresh : {"LOOK", "INVENTORY", "QUESTS", "STATUS"})
      Send(refresh);
  } else if (name == "DROP") { // dropped=<id>
    Send("LOOK");
    Send("INVENTORY");
  } else if (name == "INVENTORY") { // ["whey", ...]
    _inventory->SetItems(Strings(JsonValue::parse(payload)));
  } else if (name == "TALK") { // the NPC's line; may complete a quest
    _dialogueNpc = arg;
    _dialogue = payload;
    Send("QUESTS");
    Send("STATUS");
  } else if (name == "QUEST") { // {"quest_id","description","reward","status"}
    const JsonValue quest = JsonValue::parse(payload);
    _questLog.OnQuest(quest);
    _dialogueNpc = arg;
    _dialogue = "Quest: " + quest["description"].asString() +
                " (reward: " + quest["reward"].asString() + ")";
    Send("QUESTS");
  } else if (name == "QUESTS") {
    _questLog.OnQuests(JsonValue::parse(payload));
  } else if (name == "STATUS") {
    OnStatus(JsonValue::parse(payload));
  } else if (name == "ATTACK" || name == "DEFEND" || name == "FLEE") {
    OnFight(name, JsonValue::parse(payload));
  } else if (name == "WHO") { // players=<count>
    _serverPlayers = std::atoi(ValueOf(payload).c_str());
    Notice(std::to_string(_serverPlayers) + " player(s) online");
  } else if (name == "GROUP") { // group=<id> (CREATE, JOIN) or nothing
    const std::string action = Upper(Split(arg).first);
    if (action == "CREATE" || action == "JOIN") {
      _group = ValueOf(payload);
      Notice("You are in group " + _group);
    } else if (action == "LEAVE") {
      _group.clear();
      Notice("You left the group");
    } else {
      Notice("Invitation sent");
    }
  } else if (name == "QUIT") {
    _shouldQuit = true;
  }
  // CHAT: plain OK, the message is already in the chat box
}

void GameApp::OnError(const std::string &name, const std::string &arg,
                      const std::string &line) {
  // "ERR 301 NO_EXIT" -> "NO_EXIT"
  const std::string error = line.size() > 8 ? line.substr(8) : line;
  if (name == "CONNECT" && !_loggedIn) {
    _fatal = "Login refused: " + error + " (start again with another name)";
    return;
  }
  if (!_fatal.empty())
    return;
  if (name == "TAKE" || name == "DROP") {
    Send("LOOK"); // show the server's state again
    Send("INVENTORY");
  }
  if (name == "ATTACK" || name == "DEFEND" || name == "FLEE") {
    _miniGames.CloseFight();
  }
  Notice(name + (arg.empty() ? "" : " " + arg) + ": " + error);
}

void GameApp::OnEvent(const std::string &line) {
  const auto [scope, afterScope] = Split(line.substr(4));
  const auto [type, rest] = Split(afterScope);

  if (scope == "STATS") { // EVT STATS players=<count>
    _serverPlayers = std::atoi(ValueOf(type).c_str());
  } else if (type == "CHAT") { // EVT GLOBAL|ROOM|GROUP CHAT <user> <text>
    const auto [user, text] = Split(rest);
    if (scope == "ROOM")
      _chatBox.AddMessage(ChatTab::ROOM, user, text, SKYBLUE);
    else if (scope == "GROUP")
      _chatBox.AddMessage(ChatTab::GROUP, user, text, GREEN);
    else
      _chatBox.AddMessage(ChatTab::GLOBAL, user, text, WHITE);
  } else if (type == "PRESENCE") { // EVT ROOM PRESENCE ENTER|LEAVE <user>
    const auto [what, user] = Split(rest);
    std::erase(_room.players, user);
    if (what == "ENTER") {
      _room.players.push_back(user);
      _world.AddPlayer(user);
    } else {
      _world.RemovePlayer(user);
    }
  } else if (scope == "GROUP") { // EVT GROUP INVITE|JOIN|LEAVE <user>
    if (type == "INVITE") {
      _invitedBy = rest;
      Notice(rest + " invites you to a group: press J to join");
    } else {
      _chatBox.AddMessage(ChatTab::GROUP, "GROUP",
                          rest + (type == "JOIN" ? " joined" : " left"), GREEN);
    }
  } else if (type == "COMBAT") { // EVT ROOM COMBAT <user> <npc> <status> ...
    _chatBox.AddMessage(ChatTab::ROOM, "FIGHT", rest, ORANGE);
  } else {
    _chatBox.AddSystemMessage(line);
  }
}

// {"room": {id, name, description, exits}, "players", "items", "npcs"}
void GameApp::OnLook(const JsonValue &look) {
  const JsonValue &room = look["room"];
  const Rooms here = roomFromProtocolName(room["id"].asString());
  if (here != _world.GetCurrentRoom()) {
    _world.EnterRoom(here); // the server moved us: respawn after a defeat
  }
  _room.name = room["name"].asString();
  _room.description = room["description"].asString();
  _room.exits.clear();
  for (const auto &[direction, target] : room["exits"].asObject())
    _room.exits.push_back(direction);
  _room.items.clear();
  for (const std::string &id : Strings(look["items"])) {
    const ItemMeta *meta = _manager.getItemMeta(id);
    _room.items.push_back({id, meta ? meta->name : id});
  }
  _room.npcs.clear();
  for (const std::string &id : Strings(look["npcs"])) {
    const bool enemy = _manager.getEnemyMeta(id) != nullptr;
    _room.npcs.push_back({id, _manager.getNpcName(id), enemy});
  }
  _room.players = Strings(look["players"]);
  std::erase(_room.players, _username);
  _world.SetItems(Strings(look["items"]));
  _world.SetPlayers(_room.players);
}

void GameApp::OnStatus(const JsonValue &status) {
  _stats.hp = status["hp"].asInt(_stats.hp);
  _stats.maxHp = status["max_hp"].asInt(_stats.maxHp);
  _stats.status = status["status"].asString(_stats.status);
  // level, xp and xp_next: extra fields of this server (README)
  _stats.level = status["level"].asInt(_stats.level);
  _stats.xp = status["xp"].asInt(_stats.xp);
  _stats.xpNext = status["xp_next"].asInt(_stats.xpNext);
}

void GameApp::OnFight(const std::string &action, const JsonValue &reply) {
  _miniGames.OnFightReply(action, reply);
  _stats.hp = reply["attacker_hp"].asInt(_stats.hp);
  if (reply["status"].asString() == "combat")
    return;
  // Over: XP and quests changed. After a defeat the server moved the
  // player to the reception: LOOK shows it.
  Send("STATUS");
  Send("QUESTS");
  if (reply.contains("respawn"))
    Send("LOOK");
}

// ------------------------------------------------------------ player input

void GameApp::OnWorldEvent(const WorldEvent &event) {
  using Kind = WorldEvent::Kind;
  switch (event.kind) {
  case Kind::Door:
    Send("MOVE " + event.target);
    break;
  case Kind::Npc:
    Send("TALK " + event.target);
    break;
  case Kind::Item:
    Send("TAKE " + event.target);
    break;
  case Kind::Enemy:
    if (const EnemyMeta *enemy = _manager.getEnemyMeta(event.target))
      _miniGames.OpenFight(*enemy, _stats.hp);
    break;
  case Kind::Machine: // cosmetic: no RFC command
    _miniGames.StartExercise(Exercise(event.target));
    break;
  case Kind::Shower: // cosmetic: no RFC command
    Notice("Ahh, a fresh shower!");
    break;
  case Kind::None:
    break;
  }
}

void GameApp::Update(float dt) {
  PollServer();
  if (_noticeTimer > 0.0f)
    _noticeTimer -= dt;

  // Each open screen takes the keyboard, from the most important one
  if (!_fatal.empty()) {
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER))
      _shouldQuit = true;
    return;
  }
  if (_showQuitConfirm) {
    if (IsKeyPressed(KEY_ENTER))
      _shouldQuit = true; // Shutdown() sends QUIT
    else if (IsKeyPressed(KEY_ESCAPE))
      _showQuitConfirm = false;
    return;
  }
  if (!_dialogue.empty()) {
    if (IsKeyPressed(KEY_F))
      Send("QUEST " + _dialogueNpc);
    else if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE))
      _dialogue.clear();
    return;
  }
  if (_miniGames.IsAnyActive()) {
    const std::string command = _miniGames.Update(dt);
    if (!command.empty())
      Send(command);
    return;
  }
  if (_inventory->IsOpen()) {
    if (IsKeyPressed(KEY_I)) {
      _inventory->SetOpen(false);
      return;
    }
    const std::string command =
        _inventory->Update(GetMousePosition(), _screenWidth, _screenHeight);
    if (!command.empty())
      Send(command);
    return;
  }
  if (_questLog.IsOpen()) {
    if (IsKeyPressed(KEY_Q))
      _questLog.SetOpen(false);
    else
      _questLog.Update(GetMousePosition(), _screenWidth, _screenHeight);
    return;
  }

  // The chat takes the keyboard while it is open
  const bool wasTyping = _chatBox.IsFocused();
  _chatBox.Update([this](const std::string &command) { Send(command); });
  if (wasTyping || _chatBox.IsFocused())
    return;

  if (IsKeyPressed(KEY_ESCAPE)) {
    if (_showLogs)
      _showLogs = false;
    else
      _showQuitConfirm = true;
    return;
  }
  if (IsKeyPressed(KEY_I))
    _inventory->Toggle();
  if (IsKeyPressed(KEY_Q))
    _questLog.Toggle();
  if (IsKeyPressed(KEY_L))
    _showLogs = !_showLogs;
  if (IsKeyPressed(KEY_TAB))
    _chatBox.NextChannel();
  if (IsKeyPressed(KEY_J) && !_invitedBy.empty()) {
    Send("GROUP JOIN " + _invitedBy);
    _invitedBy.clear();
  }
  UpdateActionBar();
  UpdateRoomPanel();
  OnWorldEvent(_world.Update(true));
}

// A click on a button of the room panel: the same actions as in the room
void GameApp::UpdateRoomPanel() {
  if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    return;
  for (const PanelWidget &widget : HudRenderer::RoomPanel(_room)) {
    if (widget.command.empty() ||
        !CheckCollisionPointRec(GetMousePosition(), widget.rect))
      continue;
    const auto [name, target] = Split(widget.command);
    if (name == "FIGHT")
      OnWorldEvent({WorldEvent::Kind::Enemy, target});
    else
      Send(widget.command);
    return;
  }
}

std::vector<GameApp::Action> GameApp::Actions() const {
  return {{"LOOK", "LOOK"},
          {"STATUS", "STATUS"},
          {"QUESTS", "QUESTS"},
          {"WHO", "WHO"},
          _group.empty() ? Action{"NEW GROUP", "GROUP CREATE"}
                         : Action{"LEAVE GROUP", "GROUP LEAVE"},
          {"QUIT", "QUIT"}};
}

void GameApp::UpdateActionBar() {
  if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    return;
  const std::vector<Action> actions = Actions();
  for (size_t i = 0; i < actions.size(); ++i) {
    if (!CheckCollisionPointRec(GetMousePosition(),
                                ActionRect(i, actions.size())))
      continue;
    if (actions[i].command == "QUIT") {
      _showQuitConfirm = true;
      return;
    }
    Send(actions[i].command);
    if (actions[i].command == "QUESTS")
      _questLog.SetOpen(true);
  }
}

void GameApp::Notice(const std::string &text) {
  _notice = text;
  _noticeTimer = 3.0f;
}

void GameApp::Log(const std::string &line) {
  _serverLogs.push_back(line);
  if (_serverLogs.size() > 6)
    _serverLogs.pop_front();
}

// ------------------------------------------------------------------ drawing

void GameApp::Present() {
  BeginTextureMode(_frame);
  ClearBackground(WHITE);
  Draw();
  EndTextureMode();

  BeginDrawing();
  ClearBackground(BLACK);
  // A render texture is stored upside down: flip it with a negative height
  const Rectangle src = {0.0f, 0.0f, static_cast<float>(VIRTUAL_WIDTH),
                         -static_cast<float>(VIRTUAL_HEIGHT)};
  const Rectangle dest = {_frameOffset.x, _frameOffset.y,
                          VIRTUAL_WIDTH * _frameScale,
                          VIRTUAL_HEIGHT * _frameScale};
  DrawTexturePro(_frame.texture, src, dest, {0.0f, 0.0f}, 0.0f, WHITE);
  EndDrawing();
}

void GameApp::Draw() {
  // [L] also shows the walls (hitboxes), to check them
  _world.Draw(_showLogs, _miniGames.IsAnyActive());
  HudRenderer::DrawRoomPanel(HudRenderer::RoomPanel(_room));
  HudRenderer::DrawControlsBox(_screenHeight);
  _miniGames.Draw(_screenWidth, _screenHeight);

  HudRenderer::DrawPlayerHud(_username, _stats);
  _questLog.DrawTracker(_screenWidth);
  // The room count includes the player
  HudRenderer::DrawServerStats(_screenWidth, (int)_room.players.size() + 1,
                               _serverPlayers, _chatBox.Channel(), _group);
  DrawActionBar();
  if (_showLogs) {
    HudRenderer::DrawServerLogs(_screenWidth, _screenHeight, _serverLogs,
                                _chatBox.IsFocused());
  }
  _chatBox.Draw(_screenWidth, _screenHeight);

  if (!_dialogue.empty())
    DrawDialogue();
  _inventory->Draw(_screenWidth, _screenHeight);
  _questLog.DrawJournal(_screenWidth, _screenHeight);
  if (_noticeTimer > 0.0f)
    HudRenderer::DrawNotice(_screenWidth, _notice);
  if (_showQuitConfirm)
    DrawModal("Quit the game?", "[ENTER] Quit     [ESC] Stay");
  if (!_fatal.empty())
    DrawModal(_fatal, "[ESC] Quit");
}

void GameApp::DrawActionBar() const {
  const std::vector<Action> actions = Actions();
  const Vector2 mouse = GetMousePosition();
  for (size_t i = 0; i < actions.size(); ++i) {
    const Rectangle r = ActionRect(i, actions.size());
    const bool hover = CheckCollisionPointRec(mouse, r);
    const bool quit = actions[i].command == "QUIT";
    const Color bg =
        quit ? (hover ? RED : MAROON) : (hover ? DARKBLUE : Fade(BLACK, 0.78f));
    DrawRectangleRounded(r, 0.2f, 6, bg);
    DrawRectangleRoundedLinesEx(r, 0.2f, 6, 1.0f, Fade(WHITE, 0.4f));
    const char *label = actions[i].label.c_str();
    const int textW = UiFont::Measure(label, 14);
    UiFont::Draw(label, (int)(r.x + (r.width - textW) / 2), (int)r.y + 8, 14,
                 WHITE);
  }
}

void GameApp::DrawDialogue() const {
  const int x = 50;
  const int w = _screenWidth - 100;
  const int h = 120;
  const int y = _screenHeight - h - 60;
  DrawRectangle(x, y, w, h, Fade(DARKBLUE, 0.92f));
  DrawRectangleLines(x, y, w, h, GOLD);
  UiFont::Draw(_manager.getNpcName(_dialogueNpc).c_str(), x + 20, y + 12, 22,
               GOLD);
  UiFont::Draw(UiFont::Wrap(_dialogue, 20, w - 40).c_str(), x + 20, y + 44, 20,
               WHITE);
  const char *hint = "[F] Ask for a quest     [ENTER / ESC] Close";
  UiFont::Draw(hint, x + w - UiFont::Measure(hint, 16) - 20, y + h - 28, 16,
               LIGHTGRAY);
}

void GameApp::DrawModal(const std::string &title, const char *hint) const {
  DrawRectangle(0, 0, _screenWidth, _screenHeight, Fade(BLACK, 0.65f));
  const float w = 720.0f;
  const float h = 160.0f;
  const Rectangle r = {(_screenWidth - w) / 2.0f, (_screenHeight - h) / 2.0f, w,
                       h};
  DrawRectangleRounded(r, 0.08f, 8, {30, 32, 40, 250});
  DrawRectangleRoundedLinesEx(r, 0.08f, 8, 2.0f, LIGHTGRAY);
  const int titleW = UiFont::Measure(title.c_str(), 24);
  UiFont::Draw(title.c_str(), (int)(r.x + (w - titleW) / 2), (int)r.y + 40, 24,
               WHITE);
  const int hintW = UiFont::Measure(hint, 18);
  UiFont::Draw(hint, (int)(r.x + (w - hintW) / 2), (int)r.y + 100, 18,
               LIGHTGRAY);
}
