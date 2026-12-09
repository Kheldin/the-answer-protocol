#include "gui/world_controller.hpp"
#include "gui/ui_font.hpp"
#include <algorithm>

void WorldController::Init(AssetManager &manager, int screenWidth,
                           int screenHeight) {
  _manager = &manager;
  _playerTextures = manager.getPlayerTextures();
  _currentGuy = _playerTextures.at("guy_front");

  _buttonsTex = manager.getButtonsTextures();
  _bframeWidth = (float)_buttonsTex.width / 1.9f;
  _bframeHeight = (float)_buttonsTex.height / 3.0f;

  auto makeBtn = [&](float x, float y, const std::string &dialog) {
    Rectangle pos = {x, y, _bframeWidth * 0.2f, _bframeHeight * 0.2f};
    Rectangle zone = {pos.x - 250.0f, pos.y - 50.0f, pos.width + 350.0f,
                      pos.height + 280.0f};
    return std::make_unique<InteractiveButton>(pos, zone, dialog);
  };

  _npcButton = makeBtn(
      1650.0f, 570.0f,
      "Welcome at the gym !\nYou're now sign up, go check up the store ?");
  _partnerButton = makeBtn(
      1650.0f, 570.0f, "Hi man, I'm Marco what's up!\n Have a great session.");
  _shopButton = makeBtn(1200.0f, 120.0f, "");
  _fightButton = makeBtn(600.0f, 700.0f, "");        // Iron Challenger (muscu)
  _cardioFightButton = makeBtn(1300.0f, 450.0f, ""); // Cardio Queen
  _poolFightButton = makeBtn(900.0f, 650.0f, "");    // Pool Shark
  _showerButton = makeBtn(50.0f, 440.0f, "Shower taken ! (+30 Energy)");

  _pressButton = makeBtn(680.0f, 110.0f, "");
  _benchButton = makeBtn(200.0f, 130.0f, "");
  _treadmillButton = makeBtn(500.0f, 450.0f, "");

  _reception = std::make_unique<Room>(manager.getReceptionTextures(),
                                      manager.getReceptionHitboxes());
  _lockerRoom = std::make_unique<Room>(manager.getLockerRoomTextures(),
                                       manager.getLockerRoomHitboxes());
  _muscu = std::make_unique<Room>(manager.getMuscuTextures(),
                                  manager.getMuscuHitboxes());
  _cardio = std::make_unique<Room>(manager.getCardioTextures(),
                                   manager.getCardioHitboxes());
  _pool = std::make_unique<Room>(manager.getPoolTexture(),
                                 manager.getPoolHitboxes());
  _climbing = std::make_unique<Room>(manager.getClimbingTexture(),
                                     manager.getClimbingHitboxes());
  _sauna = std::make_unique<Room>(manager.getSaunaTexture(),
                                  manager.getSaunaHitboxes());
  _massage = std::make_unique<Room>(manager.getMassageTexture(),
                                    manager.getMassageHitboxes());
  _parking = std::make_unique<Room>(manager.getParkingTexture(),
                                    manager.getParkingHitboxes());

  float initW = ((float)_currentGuy.width / 2.0f) * _scale;
  float initH = (float)_currentGuy.height * _scale;
  _destRec = {.x = screenWidth / 2.0f,
              .y = screenHeight / 2.0f,
              .width = initW,
              .height = initH};
}

Rectangle WorldController::GetFeetHitbox(float x, float y) {
  return {x + 5.0f, y + 172.0f, 70.0f, 20.0f};
}

void WorldController::Update(int screenWidth, int screenHeight,
                             bool canInteract, Player &player,
                             Inventory &inventory, QuestLog &questLog,
                             MiniGames &miniGames,
                             std::vector<WorldItem> &droppedItems,
                             float &lowEnergyTimer,
                             const MiniGames::CommandCallback &sendCmd) {
  _framesCounter++;
  Rectangle playerHitbox = GetFeetHitbox(_destRec.x, _destRec.y);

  bool inReception = (_currentRoom == Rooms::Reception) && canInteract;
  bool inParking = (_currentRoom == Rooms::Parking) && canInteract;
  bool inLockerRoom = (_currentRoom == Rooms::LockerRoom) && canInteract;
  bool inMuscu = (_currentRoom == Rooms::Muscu) && canInteract;
  bool inCardio = (_currentRoom == Rooms::Cardio) && canInteract;
  bool inPool = (_currentRoom == Rooms::Pool) && canInteract;

  // Defeated in a fight: wake up in the reception (the server does the same)
  if (miniGames.ConsumeRespawn()) {
    Respawn();
  }

  _npcButton->Update(playerHitbox, inReception);
  _shopButton->Update(playerHitbox, inReception);
  _showerButton->Update(playerHitbox, inLockerRoom);
  _fightButton->Update(playerHitbox, inMuscu);
  _pressButton->Update(playerHitbox, inMuscu);
  _benchButton->Update(playerHitbox, inMuscu);
  _treadmillButton->Update(playerHitbox, inCardio);
  _cardioFightButton->Update(playerHitbox, inCardio);
  _poolFightButton->Update(playerHitbox, inPool);
  _partnerButton->Update(playerHitbox, inParking);

  static bool wasNpcTalking = false;
  bool npcTalking = _npcButton->getIsTalking();
  if (npcTalking && !wasNpcTalking) {
    sendCmd("TALK reception");
    if (questLog.AdvanceQuest("register_gym", 1)) {
      player.addXp(25);
      sendCmd("quest complete register_gym");
    }
  }
  wasNpcTalking = npcTalking;

  static bool wasPartnerTalking = false;
  bool partnerTalking = _partnerButton->getIsTalking();
  if (partnerTalking && !wasPartnerTalking) {
    sendCmd("TALK marco");
    if (questLog.AdvanceQuest("talk_with_marco", 1)) {
      player.addXp(10);
      sendCmd("quest complete talk_with_marco");
    }
  }
  wasPartnerTalking = partnerTalking;

  for (size_t i = 0; i < droppedItems.size();) {
    bool sameRoom = (droppedItems[i].room == _currentRoom) && canInteract;
    droppedItems[i].pickupButton.Update(playerHitbox, sameRoom);

    if (sameRoom && droppedItems[i].pickupButton.getIsTalking()) {
      inventory.AddItem(Item(droppedItems[i].name, droppedItems[i].type,
                             droppedItems[i].texture, droppedItems[i].value,
                             1));
      sendCmd("take " + droppedItems[i].name);
      droppedItems.erase(droppedItems.begin() + i);
    } else {
      ++i;
    }
  }

  // Douche
  bool isShowering = _showerButton->getIsTalking();
  if (isShowering && !_wasShowering) {
    player.restoreEnergy(30);
    if (questLog.AdvanceQuest("take_shower", 1)) {
      player.addXp(40);
      sendCmd("quest complete take_shower");
    }
  }
  _wasShowering = isShowering;

  auto checkMachine = [&](InteractiveButton &btn, ExerciseType type,
                          const std::string &questId) {
    if (!btn.getIsTalking())
      return;
    btn.setIsTalking(false);
    if (miniGames.IsAnyActive())
      return;
    if (!player.hasEnergy(MiniGames::EXERCISE_ENERGY_COST)) {
      lowEnergyTimer = 2.5f;
      return;
    }
    miniGames.TryStartExercise(type, questId, player);
  };
  checkMachine(*_pressButton, ExerciseType::SQUATS, "use_press");
  checkMachine(*_benchButton, ExerciseType::BENCH, "use_bench");
  checkMachine(*_treadmillButton, ExerciseType::SPRINT, "use_treadmill");

  // Inscription accueil
  if (_npcButton->getIsTalking()) {
    if (questLog.AdvanceQuest("register_gym", 1)) {
      player.addXp(25);
      sendCmd("quest complete register_gym");
    }
  }
  if (_partnerButton->getIsTalking()) {
    if (questLog.AdvanceQuest("talk_with_marco", 1)) {
      player.addXp(10);
      sendCmd("quest complete talk_with_marco");
    }
  }

  // Ouverture Shop / Combat
  if (_shopButton->getIsTalking()) {
    _shopButton->setIsTalking(false);
    miniGames.OpenShop();
  }
  // Each fight button starts a fight against its room's enemy (world.json)
  auto checkFight = [&](InteractiveButton &btn, const std::string &enemyId) {
    if (!btn.getIsTalking())
      return;
    btn.setIsTalking(false);
    if (miniGames.IsAnyActive())
      return;
    const EnemyMeta *enemy =
        _manager ? _manager->getEnemyMeta(enemyId) : nullptr;
    if (enemy == nullptr)
      return;
    if (!player.hasEnergy(1)) {
      lowEnergyTimer = 2.5f;
      return;
    }
    miniGames.TryStartFight(player, *enemy);
  };
  checkFight(*_fightButton, "sparring_partner");
  checkFight(*_cardioFightButton, "cardio_queen");
  checkFight(*_poolFightButton, "pool_shark");

  // Déplacements & Collisions
  if (canInteract && !IsTalking()) {
    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_DOWN) ||
        IsKeyDown(KEY_UP)) {
      if (_framesCounter % 5 == 0)
        _currentFrame++;
    }

    std::vector<Rectangle> hitboxes;
    switch (_currentRoom) {
    case Rooms::Reception:
      hitboxes = _reception->getHitboxes();
      break;
    case Rooms::LockerRoom:
      hitboxes = _lockerRoom->getHitboxes();
      break;
    case Rooms::Muscu:
      hitboxes = _muscu->getHitboxes();
      break;
    case Rooms::Cardio:
      hitboxes = _cardio->getHitboxes();
      break;
    case Rooms::Pool:
      hitboxes = _pool->getHitboxes();
      break;
    case Rooms::Climbing:
      hitboxes = _climbing->getHitboxes();
      break;
    case Rooms::Sauna:
      hitboxes = _sauna->getHitboxes();
      break;
    case Rooms::Massage:
      hitboxes = _massage->getHitboxes();
      break;
    case Rooms::Parking:
      hitboxes = _parking->getHitboxes();
      break;
    }

    auto checkWall = [&](float nx, float ny) {
      Rectangle future = GetFeetHitbox(nx, ny);
      return std::ranges::any_of(hitboxes, [&](const Rectangle &wall) {
        return CheckCollisionRecs(future, wall);
      });
    };

    if (IsKeyDown(KEY_RIGHT)) {
      if (!checkWall(_destRec.x + _speed, _destRec.y) &&
          _destRec.x < screenWidth - 50)
        _destRec.x += _speed;
      _currentGuy =
          (_currentFrame % 3 == 1)
              ? _playerTextures.at("guy_right1")
              : ((_currentFrame % 3 == 2) ? _playerTextures.at("guy_right2")
                                          : _playerTextures.at("guy_right3"));
      _frameFaces = false;
    }
    if (IsKeyDown(KEY_LEFT)) {
      if (!checkWall(_destRec.x - _speed, _destRec.y) && _destRec.x > 3)
        _destRec.x -= _speed;
      _currentGuy =
          (_currentFrame % 3 == 1)
              ? _playerTextures.at("guy_left1")
              : ((_currentFrame % 3 == 2) ? _playerTextures.at("guy_left2")
                                          : _playerTextures.at("guy_left3"));
      _frameFaces = false;
    }
    if (IsKeyDown(KEY_DOWN)) {
      if (!checkWall(_destRec.x, _destRec.y + _speed) &&
          _destRec.y < screenHeight - 170)
        _destRec.y += _speed;
      _currentGuy = _playerTextures.at("guy_front");
      _frameFaces = true;
    }
    if (IsKeyDown(KEY_UP)) {
      if (!checkWall(_destRec.x, _destRec.y - _speed) && _destRec.y > 10)
        _destRec.y -= _speed;
      _currentGuy = _playerTextures.at("guy_back");
      _frameFaces = true;
    }
  }

  HandleRoomTransitions();

  if (_currentRoom != _previousRoom) {
    sendCmd("MOVE " + roomToProtocolName(_currentRoom));
    sendCmd("LOOK");
    sendCmd("WHO");
    _previousRoom = _currentRoom;
  }

  if (_framesCounter >= (60 / _framesSpeed)) {
    _framesCounter = 0;
    int maxFrames = _frameFaces ? 2 : 3;
    if (_currentFrame >= maxFrames)
      _currentFrame = 0;
  }

  int maxFrames = _frameFaces ? 2 : 1;
  _frameRec.width = (float)_currentGuy.width / maxFrames;
  _frameRec.height = (float)_currentGuy.height;
  _frameRec.x = _frameFaces ? ((float)_currentFrame * _frameRec.width) : 0.0f;
  _destRec.width = _frameRec.width * _scale;
  _destRec.height = _frameRec.height * _scale;
}

// The server moves a defeated player itself, so _previousRoom is set too:
// no MOVE is sent for this jump (reception is not an exit of every room).
void WorldController::Respawn() {
  _currentRoom = Rooms::Reception;
  _previousRoom = Rooms::Reception;
  _destRec.x = 900.0f;
  _destRec.y = 600.0f;
  _scale = 0.6f;
  _currentGuy = _playerTextures.at("guy_front");
  _frameFaces = true;
}

void WorldController::HandleRoomTransitions() {
  switch (_currentRoom) {
  case Rooms::Reception:
    if (_destRec.y < 160 && _destRec.x > 150 && _destRec.x < 270) {
      _currentRoom = Rooms::LockerRoom;
      _destRec.x = 1650;
      _destRec.y = 270;
    }
    if (_destRec.y < 160 && _destRec.x > 1650 && _destRec.x < 1850) {
      _currentRoom = Rooms::Muscu;
      _destRec.x = 100;
      _destRec.y = 170;
    }
    if (_destRec.y > 900 && _destRec.x > 800 && _destRec.x < 1000) {
      _currentRoom = Rooms::Parking;
      _destRec.x = 920;
      _destRec.y = 300;
    }
    _scale = 0.6f;
    break;
  case Rooms::LockerRoom:
    if (_destRec.y < 160 && _destRec.x > 150 && _destRec.x < 270) {
      _currentRoom = Rooms::Pool;
      _destRec.x = 1650;
      _destRec.y = 270;
    }
    if (_destRec.y < 160 && _destRec.x > 1650 && _destRec.x < 1850) {
      _currentRoom = Rooms::Reception;
      _destRec.x = 200; // x = 220 put the feet inside the desk hitbox
      _destRec.y = 250;
    }
    _scale = 0.6f;
    break;
  case Rooms::Pool:
    if (_destRec.y < 160 && _destRec.x > 150 && _destRec.x < 270) {
      _currentRoom = Rooms::Climbing;
      _destRec.x = 1650;
      _destRec.y = 270;
    }
    if (_destRec.y < 160 && _destRec.x > 1650 && _destRec.x < 1850) {
      _currentRoom = Rooms::LockerRoom;
      _destRec.x = 220;
      _destRec.y = 250;
    }
    _scale = 0.6f;
    break;
  case Rooms::Climbing:
    if (_destRec.y < 160 && _destRec.x > 150 && _destRec.x < 270) {
      _currentRoom = Rooms::Sauna;
      _destRec.x = 1650;
      _destRec.y = 270;
    }
    if (_destRec.y < 160 && _destRec.x > 1650 && _destRec.x < 1850) {
      _currentRoom = Rooms::Pool;
      _destRec.x = 250;
      _destRec.y = 180;
    }
    _scale = 0.8f;
    break;
  case Rooms::Sauna:
    if (_destRec.y < 160 && _destRec.x > 150 && _destRec.x < 270) {
      _currentRoom = Rooms::Massage;
      _destRec.x = 1650;
      _destRec.y = 270;
    }
    if (_destRec.y < 160 && _destRec.x > 1550 && _destRec.x < 1750) {
      _currentRoom = Rooms::Climbing;
      _destRec.x = 180;
      _destRec.y = 230;
    }
    _scale = 0.8f;
    break;
  case Rooms::Massage:
    if (_destRec.y < 160 && _destRec.x > 150 && _destRec.x < 270) {
      _currentRoom = Rooms::Cardio;
      _destRec.x = 1650;
      _destRec.y = 240; // y = 270 put the feet on the wall at y = 446
    }
    if (_destRec.y < 160 && _destRec.x > 1550 && _destRec.x < 1750) {
      _currentRoom = Rooms::Sauna;
      _destRec.x = 180;
      _destRec.y = 230;
    }
    _scale = 0.8f;
    break;
  case Rooms::Cardio:
    if (_destRec.y < 160 && _destRec.x > 0 && _destRec.x < 70) {
      _currentRoom = Rooms::Muscu;
      _destRec.x = 1710;
      _destRec.y = 180;
    }
    if (_destRec.y < 160 && _destRec.x > 1650 && _destRec.x < 1850) {
      _currentRoom = Rooms::Massage;
      _destRec.x = 180;
      _destRec.y = 250;
    }
    _scale = 0.6f;
    break;
  case Rooms::Muscu:
    if (_destRec.y < 160 && _destRec.x > 0 && _destRec.x < 70) {
      _currentRoom = Rooms::Reception;
      _destRec.x = 1650;
      _destRec.y = 270;
    }
    if (_destRec.y < 160 && _destRec.x > 1650 && _destRec.x < 1850) {
      _currentRoom = Rooms::Cardio;
      _destRec.x = 80;
      _destRec.y = 200;
    }
    _scale = 0.6f;
    break;
  case Rooms::Parking:
    if (_destRec.y < 260 && _destRec.x > 850 && _destRec.x < 1000) {
      _currentRoom = Rooms::Reception;
      _destRec.x = 900;
      _destRec.y = 850;
    }
    _scale = 0.7f;
    break;
  }
}

void WorldController::DrawRoom(int screenWidth, int screenHeight) const {
  (void)screenHeight;
  (void)screenWidth;
  switch (_currentRoom) {
  case Rooms::Reception:
    _reception->draw();
    _npcButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    _shopButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    break;
  case Rooms::LockerRoom:
    _lockerRoom->draw();
    _showerButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    break;
  case Rooms::Muscu:
    _muscu->draw();
    _fightButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    _pressButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    _benchButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    break;
  case Rooms::Cardio:
    _cardio->draw();
    _treadmillButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight,
                           _cropOffset);
    _cardioFightButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight,
                             _cropOffset);
    break;
  case Rooms::Climbing:
    _climbing->draw();
    break;
  case Rooms::Pool:
    _pool->draw();
    _poolFightButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight,
                           _cropOffset);
    break;
  case Rooms::Sauna:
    _sauna->draw();
    break;
  case Rooms::Massage:
    _massage->draw();
    break;
  case Rooms::Parking:
    _parking->draw();
    _partnerButton->Draw(_buttonsTex, _bframeWidth, _bframeHeight, _cropOffset);
    break;
  }
  Room *activeRoom = nullptr;
  switch (_currentRoom) {
  case Rooms::Reception:
    activeRoom = _reception.get();
    break;
  case Rooms::LockerRoom:
    activeRoom = _lockerRoom.get();
    break;
  case Rooms::Muscu:
    activeRoom = _muscu.get();
    break;
  case Rooms::Cardio:
    activeRoom = _cardio.get();
    break;
  case Rooms::Pool:
    activeRoom = _pool.get();
    break;
  case Rooms::Climbing:
    activeRoom = _climbing.get();
    break;
  case Rooms::Sauna:
    activeRoom = _sauna.get();
    break;
  case Rooms::Massage:
    activeRoom = _massage.get();
    break;
  case Rooms::Parking:
    activeRoom = _parking.get();
    break;
  }
  if (activeRoom) {
    for (Rectangle hb : activeRoom->getHitboxes()) {
      DrawRectangleRec(hb, Fade(RED, 0.35f));
      DrawRectangleLinesEx(hb, 2.0f, RED);
    }
  }
}

void WorldController::DrawPlayerAndDialogs(int screenWidth, int screenHeight,
                                           bool hidePlayer,
                                           bool drawDialogs) const {
  if (!hidePlayer) {
    DrawTexturePro(_currentGuy, _frameRec, _destRec, {0.0f, 0.0f}, 0.0f, WHITE);
  }
  if (drawDialogs) {
    _npcButton->DrawDialog(screenWidth, screenHeight);
    _partnerButton->DrawDialog(screenWidth, screenHeight);
    _showerButton->DrawDialog(screenWidth, screenHeight);
  }
}
