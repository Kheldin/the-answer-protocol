#include "gui/game_app.hpp"
#include "gui/hud_renderer.hpp"
#include <iostream>
#include <sstream>

bool GameApp::Init(const std::string& ip, int port, const std::string& username) {
    _cli = std::make_unique<Cli>(ip, port);
    if (!_cli->isConnected()) {
        std::cerr << "Error: cannot connect to server " << ip << ":" << port << "\n";
        return false;
    }

    _player = Player(username, 100);

    SetConfigFlags(FLAG_WINDOW_TOPMOST | FLAG_WINDOW_UNDECORATED);
    InitWindow(_screenWidth, _screenHeight, "TAP - Gym Adventure");
    SetExitKey(KEY_NULL);

    int monitor = GetCurrentMonitor();
    _screenWidth = GetMonitorWidth(monitor);
    _screenHeight = GetMonitorHeight(monitor);
    SetWindowSize(_screenWidth, _screenHeight);
    ToggleFullscreen();
    SetTargetFPS(60);

    _manager.LoadAll();
    _inventory = std::make_unique<Inventory>(_manager);
    _miniGames.Init(_manager);
    _world.Init(_manager, _screenWidth, _screenHeight);

    _cli->sendToServer("CONNECT " + username);
    _cli->sendToServer("LOOK");
    _chatBox.AddSystemMessage("Connecte au serveur " + ip + ":" + std::to_string(port));
    return true;
}

void GameApp::Shutdown() {
    if (_cli && _cli->isConnected()) {
        _cli->sendToServer("QUIT");
    }
    _cli.reset();
    _manager.UnloadAll();
    CloseWindow();
}

void GameApp::sendNetworkCommand(const std::string& cmd) {
    if (cmd.empty()) return;

    std::string serverCmd = cmd;

    // ChatBox émet "say <msg>", le serveur attend "chat <msg>"
    if (cmd.rfind("say ", 0) == 0) {
        std::string msg = cmd.substr(4);
        _chatBox.AddMessage(_player.getName(), msg, WHITE);
        serverCmd = "chat " + msg;
    } else if (cmd.rfind("whisper ", 0) == 0) {
        serverCmd = "chat " + cmd;
    } else {
        _chatBox.AddSystemMessage("CMD -> " + serverCmd);
    }

    if (_cli && _cli->isConnected()) {
        _cli->sendToServer(serverCmd);
    }
}

Rooms GameApp::parseProtocolRoom(const std::string& roomName) {
    if (roomName == "locker_room") return Rooms::LockerRoom;
    if (roomName == "muscu")       return Rooms::Muscu;
    if (roomName == "cardio")      return Rooms::Cardio;
    if (roomName == "pool")        return Rooms::Pool;
    if (roomName == "climbing")    return Rooms::Climbing;
    if (roomName == "sauna")       return Rooms::Sauna;
    if (roomName == "massage")     return Rooms::Masage;
    return Rooms::Reception;
}

void GameApp::pollServerMessages() {
    if (!_cli) return;

    std::string line;
    while (_cli->popReceivedMessage(line)) {
        std::istringstream iss(line);
        std::string tag;
        iss >> tag;

        if (tag == "PLAYER") {
            std::string user, roomStr;
            float x = 0.0f, y = 0.0f;
            if (iss >> user >> roomStr >> x >> y && user != _player.getName()) {
                upsertRemotePlayer(user, parseProtocolRoom(roomStr), { x, y });
            }
        } else if (tag == "QUIT") {
            std::string user;
            if (iss >> user) {
                removeRemotePlayer(user);
            }
        } else if (line.rfind("OK ", 0) == 0) {
            _chatBox.AddSystemMessage(line.substr(3));
        } else if (line.rfind("ERR ", 0) == 0) {
            _chatBox.AddSystemMessage("Erreur serveur : " + line);
        } else {
            _chatBox.AddSystemMessage(line);
        }
    }
}

void GameApp::spawnDroppedItem(const std::string& rawName, Rooms room, Vector2 dropPos) {
    ItemType type = ItemType::CONSUMABLE;
    Texture2D tex = _manager.getWheyTexture();
    int val = 25;
    std::string cleanName = "Whey Protein";

    if (rawName.find("Creatine") != std::string::npos || rawName.find("creatine") != std::string::npos) {
        cleanName = "Creatine";
        tex = _manager.getCreatineTexture();
        val = 15;
    } else if (rawName.find("Testo") != std::string::npos || rawName.find("testo") != std::string::npos) {
        cleanName = "Testo";
        type = ItemType::BOOSTER;
        tex = _manager.getTestoTexture();
        val = 25;
    } else if (rawName.find("Supplements") != std::string::npos || rawName.find("supplements") != std::string::npos) {
        cleanName = "Supplements";
        tex = _manager.getSupplementsTexture();
        val = 20;
    }

    Rectangle btnPos = { dropPos.x + 15.0f, dropPos.y - 45.0f, _world.GetButtonFrameWidth() * 0.2f, _world.GetButtonFrameHeight() * 0.2f };
    Rectangle btnZone = { dropPos.x - 60.0f, dropPos.y - 60.0f, 180.0f, 180.0f };

    _droppedItems.push_back({
        room, cleanName, type, tex, val, dropPos,
        InteractiveButton(btnPos, btnZone, "")
    });
}

void GameApp::upsertRemotePlayer(const std::string& username, Rooms room, Vector2 pos) {
    for (auto& rp : _otherPlayers) {
        if (rp.username == username) {
            rp.room = room;
            rp.pos = pos;
            return;
        }
    }
    _otherPlayers.push_back({ username, room, pos });
}

void GameApp::removeRemotePlayer(const std::string& username) {
    for (size_t i = 0; i < _otherPlayers.size(); ++i) {
        if (_otherPlayers[i].username == username) {
            _otherPlayers.erase(_otherPlayers.begin() + i);
            return;
        }
    }
}

void GameApp::Update(float dt) {
    pollServerMessages();

    if (_lowEnergyTimer > 0.0f) _lowEnergyTimer -= dt;

    // 1. Gestion de la modale de confirmation de sortie
    if (_showQuitConfirm) {
        if (IsKeyPressed(KEY_ESCAPE)) {
            _showQuitConfirm = false;
            return;
        }

        const float panelW = 420.0f;
        const float panelH = 180.0f;
        const float panelX = (static_cast<float>(_screenWidth) - panelW) / 2.0f;
        const float panelY = (static_cast<float>(_screenHeight) - panelH) / 2.0f;

        Rectangle yesBtn = { panelX + 40.0f,  panelY + panelH - 60.0f, 150.0f, 40.0f };
        Rectangle noBtn  = { panelX + 230.0f, panelY + panelH - 60.0f, 150.0f, 40.0f };

        if (IsKeyPressed(KEY_ENTER) || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), yesBtn))) {
            _shouldQuit = true;
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), noBtn)) {
            _showQuitConfirm = false;
            return;
        }
        return;
    }

    auto sendCb = [this](const std::string& c) { sendNetworkCommand(c); };

    bool canOpenChat = !_miniGames.IsAnyActive() && !_inventory->IsOpen() && !_questLog.IsOpen();
    std::string chatCmd = _chatBox.Update(canOpenChat);
    if (!chatCmd.empty()) sendNetworkCommand(chatCmd);

    bool isChatFocused = _chatBox.IsFocused();
    bool canToggleMenu = !_miniGames.IsAnyActive() && !isChatFocused && !_world.IsTalking();

    if (canToggleMenu && !_questLog.IsOpen() && IsKeyPressed(KEY_I)) _inventory->Toggle();
    if (canToggleMenu && !_inventory->IsOpen() && IsKeyPressed(KEY_Q)) _questLog.Toggle();

    if (_inventory->IsOpen()) {
        std::string cmd = _inventory->Update(
            GetMousePosition(),
            _screenWidth,
            _screenHeight,
            _player.energyRef(),
            _player.getMaxEnergy()
        );
        if (!cmd.empty()) {
            if (cmd.rfind("use ", 0) == 0) {
                _lowEnergyTimer = 0.0f;
            } else if (cmd.rfind("drop ", 0) == 0) {
                Vector2 pPos = _world.GetPlayerPos();
                spawnDroppedItem(cmd.substr(5), _world.GetCurrentRoom(), { pPos.x + 20.0f, pPos.y + 130.0f });
            }
            sendNetworkCommand(cmd);
        }
        return;
    }

    if (_questLog.IsOpen()) {
        std::string qCmd = _questLog.Update(GetMousePosition(), _screenWidth, _screenHeight);
        if (!qCmd.empty()) sendNetworkCommand(qCmd);
        return;
    }

    if (_miniGames.IsAnyActive()) {
        _miniGames.Update(dt, _player, *_inventory, _questLog, _manager, sendCb);
        return;
    }

    // 2. Ouverture de la confirmation de sortie si rien n'est actif
    if (!isChatFocused && !_world.IsTalking() && IsKeyPressed(KEY_ESCAPE)) {
        _showQuitConfirm = true;
        return;
    }

    bool canMoveInWorld = !isChatFocused;
    _world.Update(_screenWidth, _screenHeight, canMoveInWorld, _player, *_inventory, _questLog, _miniGames, _droppedItems, _lowEnergyTimer, sendCb);
}

void GameApp::Draw() {
    Rooms currentRoom = _world.GetCurrentRoom();
    Texture2D buttonTexture = _manager.getButtonsTextures();

    _world.DrawRoom(_screenWidth, _screenHeight);

    for (auto& wItem : _droppedItems) {
        if (wItem.room == currentRoom) {
            DrawTextureEx(wItem.texture, wItem.pos, 0.0f, 0.25f, WHITE);
            wItem.pickupButton.Draw(buttonTexture, _world.GetButtonFrameWidth(), _world.GetButtonFrameHeight(), _world.GetCropOffset());
        }
    }

    const auto& pTextures = _manager.getPlayerTextures();
    auto it = pTextures.find("guy_front");
    if (it != pTextures.end() && !_miniGames.IsAnyActive()) {
        HudRenderer::DrawRemotePlayers(_otherPlayers, currentRoom, it->second, _world.GetPlayerScale());
    }

    _miniGames.Draw(_screenWidth, _screenHeight, _player);

    // N'affiche plus le joueur pendant le fight / les exercices / le shop
    if (!_miniGames.IsAnyActive()) {
        _world.DrawPlayerAndDialogs(_screenWidth, _screenHeight, _miniGames.IsExercising(), true);
    }

    HudRenderer::DrawLowEnergyWarning(_screenWidth, _lowEnergyTimer);
    HudRenderer::DrawPlayerHud(_player);
    HudRenderer::DrawControlsBox(_screenHeight);

    _questLog.DrawTracker(_screenWidth);
    _chatBox.Draw(_screenWidth, _screenHeight);
    _inventory->Draw(_screenWidth, _screenHeight);
    _questLog.DrawJournal(_screenWidth, _screenHeight);

    // Modale de confirmation de sortie au premier plan
    if (_showQuitConfirm) {
        DrawRectangle(0, 0, _screenWidth, _screenHeight, Fade(BLACK, 0.65f));

        const float panelW = 420.0f;
        const float panelH = 180.0f;
        const float panelX = (_screenWidth - panelW) / 2.0f;
        const float panelY = (_screenHeight - panelH) / 2.0f;

        DrawRectangleRounded({ panelX, panelY, panelW, panelH }, 0.08f, 8, { 30, 32, 40, 250 });
        DrawRectangleRoundedLinesEx({ panelX, panelY, panelW, panelH }, 0.08f, 8, 2.0f, LIGHTGRAY);

        const char* title = "Quitter la partie ?";
        int titleW = MeasureText(title, 24);
        DrawText(title, static_cast<int>(panelX + (panelW - titleW) / 2.0f), static_cast<int>(panelY + 35), 24, WHITE);

        Rectangle yesBtn = { panelX + 40.0f,  panelY + panelH - 60.0f, 150.0f, 40.0f };
        Rectangle noBtn  = { panelX + 230.0f, panelY + panelH - 60.0f, 150.0f, 40.0f };

        DrawRectangleRec(yesBtn, MAROON);
        DrawRectangleLinesEx(yesBtn, 1.5f, WHITE);
        DrawText("OUI [Enter]", static_cast<int>(yesBtn.x + 22), static_cast<int>(yesBtn.y + 10), 18, WHITE);

        DrawRectangleRec(noBtn, DARKGRAY);
        DrawRectangleLinesEx(noBtn, 1.5f, WHITE);
        DrawText("NON [Esc]", static_cast<int>(noBtn.x + 30), static_cast<int>(noBtn.y + 10), 18, WHITE);
    }
}