#include "gui/mini_games.hpp"
#include "gui/ui_font.hpp"
#include <algorithm>

void MiniGames::Init(AssetManager &manager) {
  _shopTex = manager.getShopTexture();
  _benchTex = manager.getBenchTexture();
  _squatsTex = manager.getSquatsTexture();
  _sprintTex = manager.getSprintTexture();

  if (_benchTex.id != 0)
    SetTextureFilter(_benchTex, TEXTURE_FILTER_POINT);
  if (_squatsTex.id != 0)
    SetTextureFilter(_squatsTex, TEXTURE_FILTER_POINT);
  if (_sprintTex.id != 0)
    SetTextureFilter(_sprintTex, TEXTURE_FILTER_POINT);

  _fightBgTex = manager.getFightTexture();
  _leftFightTex = manager.getLeftFightTexture();
  _rightFightTex = manager.getRightFightTexture();
  if (_leftFightTex.id != 0)
    SetTextureFilter(_leftFightTex, TEXTURE_FILTER_POINT);
  if (_rightFightTex.id != 0)
    SetTextureFilter(_rightFightTex, TEXTURE_FILTER_POINT);
}

// The animation only: the server checks and spends the energy (TRAIN)
bool MiniGames::TryStartExercise(ExerciseType type) {
  if (IsAnyActive())
    return false;

  _activeExercise = type;
  _exerciseDuration = 0.0f;
  _exerciseSwap = 0.0f;
  _exerciseFrame = 0;
  return true;
}

// The enemy's HP shown at the start comes from world.json; once the fight
// begins, every number comes from the server's replies.
bool MiniGames::TryStartFight(const Player &player, const EnemyMeta &enemy) {
  if (IsAnyActive() || !player.hasEnergy(1))
    return false;

  _isFighting = true;
  _enemy = enemy;
  _npcEnergy = enemy.hp;
  _riposte = false;
  _fleeing = false;
  _engaged = false;
  _awaiting = Action::NONE;
  _reply = {};
  _lastDamage = 0;
  _lastTaken = 0;
  _result = FightResult::NONE;
  _fState = FightState::PLAYER_WAIT;
  _fightTimer = 1.0f;
  _pFrame = 0;
  _nFrame = 3;
  return true;
}

void MiniGames::Send(Action action, const CommandCallback &sendCmd) {
  _awaiting = action;
  _reply = {};
  switch (action) {
  case Action::ATTACK:
    sendCmd("ATTACK " + _enemy.id);
    _engaged = true;
    _riposte = false; // the server uses it up on this ATTACK
    break;
  case Action::DEFEND:
    sendCmd("DEFEND");
    break;
  case Action::FLEE:
    sendCmd("FLEE");
    break;
  case Action::NONE:
    break;
  }
}

void MiniGames::OnCombatReply(const CombatReply &reply) {
  if (!_isFighting || _awaiting == Action::NONE) {
    // A FLEE sent when the fight screen was closed: only a defeat matters
    if (reply.status == "defeat")
      _respawnPending = true;
    return;
  }
  if (_awaiting == Action::DEFEND && reply.status == "combat")
    _riposte = true;
  _awaiting = Action::NONE;
  _reply = reply;
  _npcEnergy = reply.targetHp;
  _lastDamage = reply.damage;
  if (reply.status != "combat")
    _engaged = false;
}

// ERR: ATTACK refused (the enemy is not here) ends the fight; DEFEND or FLEE
// before any ATTACK (ERR 407 NOT_IN_COMBAT) cost nothing.
void MiniGames::OnCombatRefused() {
  if (!_isFighting || _awaiting == Action::NONE)
    return;
  const Action refused{_awaiting};
  _awaiting = Action::NONE;
  _reply = {};
  _reply.targetHp = _npcEnergy;
  if (refused == Action::ATTACK) {
    _isFighting = false;
    _engaged = false;
  } else {
    _reply.status = (refused == Action::FLEE) ? "fled" : "combat";
  }
}

void MiniGames::Update(float dt, Player &player,
                       const CommandCallback &sendCmd) {
  if (_isShopOpen) {
    for (float &_shopClickTimer : _shopClickTimers) {
      if (_shopClickTimer > 0.0f)
        _shopClickTimer -= dt;
    }
    if (_shopFeedbackTimer > 0.0f)
      _shopFeedbackTimer -= dt;

    // The vendor's stock is on the server (BUY): INVENTORY shows the result
    Vector2 mousePos = GetMousePosition();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
      if (CheckCollisionPointRec(mousePos, _shopClose)) {
        _isShopOpen = false;
        return;
      }
      if (CheckCollisionPointRec(mousePos, _item1)) {
        sendCmd("buy whey");
        _shopClickTimers[0] = 0.5f;
      } else if (CheckCollisionPointRec(mousePos, _item2)) {
        sendCmd("buy testo");
        _shopClickTimers[1] = 0.5f;
      } else if (CheckCollisionPointRec(mousePos, _item3)) {
        sendCmd("buy creatine");
        _shopClickTimers[2] = 0.5f;
      } else if (CheckCollisionPointRec(mousePos, _item4)) {
        sendCmd("buy supplements");
        _shopClickTimers[3] = 0.5f;
      }
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
      _isShopOpen = false;
    }
    return;
  }

  if (_activeExercise != ExerciseType::NONE) {
    _exerciseDuration += dt;
    _exerciseSwap += dt;

    if (_exerciseSwap >= 0.5f) {
      _exerciseSwap -= 0.5f;
      _exerciseFrame = 1 - _exerciseFrame;
    }

    if (_exerciseDuration >= 6.0f) {
      _exerciseDuration = 0.0f;
      _activeExercise = ExerciseType::NONE;
    }
    return;
  }

  if (_isFighting) {
    const bool replied{_awaiting == Action::NONE};
    switch (_fState) {
    case FightState::PLAYER_WAIT:
      _fightTimer -= dt;
      _pFrame = 0;
      _nFrame = 3;
      if (_fightTimer <= 0.0f)
        _fState = FightState::PLAYER_CHOICE;
      break;
    case FightState::PLAYER_CHOICE:
      _pFrame = 0;
      _nFrame = 3;
      if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1)) { // ATTACK
        while (GetKeyPressed() != 0) {
        }
        _qteKey = GetRandomValue(KEY_A, KEY_Z);
        _fightTimer = 1.5f;
        _fState = FightState::PLAYER_QTE;
      } else if (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_KP_2)) { // DEFEND
        _lastDamage = 0;
        Send(Action::DEFEND, sendCmd);
        _fightTimer = 1.0f;
        _fState = FightState::PLAYER_DEFEND;
      } else if (IsKeyPressed(KEY_THREE) || IsKeyPressed(KEY_KP_3)) { // FLEE
        _lastDamage = 0;
        _fleeing = true;
        if (_engaged) {
          Send(Action::FLEE, sendCmd);
        } else { // the server has no fight to flee: it costs nothing
          _reply = {};
          _reply.targetHp = _npcEnergy;
          _reply.status = "fled";
        }
        _fightTimer = 1.0f;
        _fState = FightState::NPC_ATTACK;
      }
      break;
    case FightState::PLAYER_QTE:
      _fightTimer -= dt;
      if (_fightTimer <= 0.0f) {
        _lastDamage = 0;
        _fightTimer = 1.0f;
        _fState = FightState::PLAYER_ATTACK;
        _qteKey = 0;
      } else {
        int key = GetKeyPressed();
        if (key >= KEY_A && key <= KEY_Z) {
          _lastDamage = 0;
          if (key == _qteKey) {
            Send(Action::ATTACK, sendCmd);
            _qteKey = 1;
          } else {
            _qteKey = 0; // a miss: no ATTACK, the riposte is kept
          }
          _fightTimer = 1.0f;
          _fState = FightState::PLAYER_ATTACK;
        }
      }
      break;
    case FightState::PLAYER_ATTACK:
      _fightTimer -= dt;
      if (_qteKey == 1) {
        _pFrame = 1;
        _nFrame = 0;
      } else {
        _pFrame = 0;
        _nFrame = 3;
      }

      if (!replied && _fightTimer <= -3.0f) {
        OnCombatRefused();
        break;
      }
      if (_fightTimer <= 0.0f && replied) {
        if (_qteKey != 1) { // missed: nothing was sent, the round is over
          _fightTimer = 1.0f;
          _fState = FightState::PLAYER_WAIT;
        } else if (_reply.status == "victory") {
          _result = FightResult::VICTORY;
          _fState = FightState::END;
        } else {
          _fightTimer = 1.0f;
          _fState = FightState::NPC_WAIT;
        }
      }
      break;
    case FightState::PLAYER_DEFEND: // same wait as NPC_WAIT
    case FightState::NPC_WAIT:
      _fightTimer -= dt;
      _pFrame = 0;
      _nFrame = 3;
      if (!replied && _fightTimer <= -3.0f) {
        OnCombatRefused();
        break;
      }
      if (_fightTimer <= 0.0f && replied) {
        _fightTimer = 1.0f;
        _fState = FightState::NPC_ATTACK;
      }
      break;
    case FightState::NPC_ATTACK:
      _fightTimer -= dt;
      _pFrame = 3;
      _nFrame = 2;
      if (!replied && _fightTimer <= -3.0f) {
        OnCombatRefused();
        break;
      }
      if (_fightTimer <= 0.0f && replied) {
        // The enemy's counter-attack, as the server played it
        _lastTaken = _reply.taken;
        if (_reply.attackerHp >= 0)
          player.energyRef() = _reply.attackerHp;
        if (_reply.status == "defeat") {
          _result = FightResult::DEFEAT;
          _fState = FightState::END;
        } else if (_reply.status == "fled") {
          _result = FightResult::FLED;
          _fState = FightState::END;
        } else {
          _fightTimer = 1.0f;
          _fState = FightState::PLAYER_WAIT;
        }
      }
      break;
    case FightState::END:
      _pFrame = (_result == FightResult::DEFEAT) ? 3 : 0;
      _nFrame = (_result == FightResult::VICTORY) ? 0 : 3;
      if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) {
        _isFighting = false;
      }
      break;
    }

    // ESC during a fight works as leaving it: the server's fight ends too
    if (_isFighting && _fState != FightState::END && IsKeyPressed(KEY_ESCAPE)) {
      if (_engaged)
        Send(Action::FLEE, sendCmd);
      _awaiting = Action::NONE; // the reply comes after the screen is closed
      _isFighting = false;
    }
    // Defeat: the server respawned the player in the reception
    if (!_isFighting && _result == FightResult::DEFEAT) {
      if (_reply.respawnHp >= 0)
        player.energyRef() = _reply.respawnHp;
      _respawnPending = true;
      _result = FightResult::NONE;
    }
  }
}

void MiniGames::Draw(int screenWidth, int screenHeight,
                     const Player &player) const {
  if (_isShopOpen) {
    DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.5f));
    Vector2 shopPos = {
        (screenWidth / 2.0f) - ((_shopTex.width * _shopScale) / 2.0f),
        (screenHeight / 2.0f) - ((_shopTex.height * _shopScale) / 2.0f)};
    DrawTextureEx(_shopTex, shopPos, 0.0f, _shopScale, WHITE);

    Vector2 mouse = GetMousePosition();
    const Rectangle *boxes[4] = {&_item1, &_item2, &_item3, &_item4};
    for (int i = 0; i < 4; ++i) {
      bool hover = CheckCollisionPointRec(mouse, *boxes[i]);
      Color border = (_shopClickTimers[i] > 0.0f) ? GREEN
                     : hover                      ? YELLOW
                                                  : Fade(WHITE, 0.5f);
      DrawRectangleLinesEx(*boxes[i], hover ? 3.0f : 1.5f, border);
    }

    if (CheckCollisionPointRec(mouse, _shopClose)) {
      DrawRectangleLinesEx(_shopClose, 2.5f, YELLOW);
    }

    if (_shopFeedbackTimer > 0.0f && !_shopFeedback.empty()) {
      int tw = UiFont::Measure(_shopFeedback.c_str(), 22);
      DrawRectangle(screenWidth / 2 - tw / 2 - 16, 78, tw + 32, 40,
                    Fade(_shopFeedbackOk ? DARKGREEN : MAROON, 0.9f));
      UiFont::Draw(_shopFeedback.c_str(), screenWidth / 2 - tw / 2, 87, 22,
                   WHITE);
    }
    UiFont::Draw("Click an item to buy  |  [ESC] Close", screenWidth / 2 - 175,
                 screenHeight - 60, 18, WHITE);
    return;
  }

  if (_activeExercise != ExerciseType::NONE) {
    DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.7f));

    Texture2D activeTex = _benchTex;
    const char *label = "BENCH PRESS";
    if (_activeExercise == ExerciseType::SQUATS) {
      activeTex = _squatsTex;
      label = "SQUATS / LEG PRESS";
    } else if (_activeExercise == ExerciseType::SPRINT) {
      activeTex = _sprintTex;
      label = "CARDIO SPRINT";
    }

    if (activeTex.id != 0) {
      float exFrameW = activeTex.width / 2.0f;
      auto exFrameH = (float)activeTex.height;
      float exScale = 1.5f;

      Rectangle exSrc = {_exerciseFrame * exFrameW, 0.0f, exFrameW, exFrameH};
      Rectangle exDest = {(screenWidth / 2.0f) - ((exFrameW * exScale) / 2.0f),
                          (screenHeight / 2.0f) - ((exFrameH * exScale) / 2.0f),
                          exFrameW * exScale, exFrameH * exScale};

      DrawTexturePro(activeTex, exSrc, exDest, {0.0f, 0.0f}, 0.0f, WHITE);
    }
    UiFont::Draw(label, screenWidth / 2 - MeasureText(label, 30) / 2, 80, 30,
                 YELLOW);

    float progress = _exerciseDuration / 6.0f;
    DrawRectangle(screenWidth / 2 - 150, screenHeight - 100, 300, 20, DARKGRAY);
    DrawRectangle(screenWidth / 2 - 150, screenHeight - 100,
                  (int)(300 * progress), 20, GREEN);
    DrawRectangleLines(screenWidth / 2 - 150, screenHeight - 100, 300, 20,
                       WHITE);
    return;
  }

  if (_isFighting) {
    DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.8f));

    Vector2 fightpos = {
        (screenWidth / 2.0f) - ((_fightBgTex.width * _fightBgScale) / 2.0f),
        (screenHeight / 2.0f) - ((_fightBgTex.height * _fightBgScale) / 2.0f)};
    DrawTextureEx(_fightBgTex, fightpos, 0.0f, _fightBgScale, WHITE);

    float pFrameW = _leftFightTex.width / 4.0f;
    float pFrameH = _leftFightTex.height / 2.0f;
    float nFrameW = _rightFightTex.width / 4.0f;
    float nFrameH = _rightFightTex.height / 2.0f;

    Rectangle pSrc = {_pFrame * pFrameW, 0.0f, pFrameW, pFrameH};
    Rectangle pDest = {
        screenWidth / 4.0f + 150.0f - (pFrameW * _spriteScale) / 2.0f,
        screenHeight / 2.0f - (pFrameH * _spriteScale) / 2.0f + 50,
        pFrameW * _spriteScale, pFrameH * _spriteScale};
    DrawTexturePro(_leftFightTex, pSrc, pDest, {0, 0}, 0.0f, WHITE);

    Rectangle nSrc = {_nFrame * nFrameW, nFrameH, nFrameW, nFrameH};
    Rectangle nDest = {
        3.0f * screenWidth / 4.0f - 50.0f - (nFrameW * _spriteScale) / 2.0f,
        screenHeight / 2.0f - (nFrameH * _spriteScale) / 2.0f + 50,
        nFrameW * _spriteScale, nFrameH * _spriteScale};
    DrawTexturePro(_rightFightTex, nSrc, nDest, {0, 0}, 0.0f, WHITE);

    UiFont::Draw(TextFormat("YOUR ENERGY: %d", player.getEnergy()),
                 screenWidth / 4 - 120, 50, 30, GOLD);
    UiFont::Draw(
        TextFormat("%s: %d / %d", _enemy.name.c_str(), _npcEnergy, _enemy.hp),
        3 * screenWidth / 4 - 160, 50, 30, RED);

    if (_fState == FightState::PLAYER_CHOICE) {
      UiFont::Draw("[1] ATTACK   [2] DEFEND   [3] FLEE", screenWidth / 2 - 250,
                   screenHeight / 2 - 150, 30, WHITE);
      if (_riposte)
        UiFont::Draw("Riposte ready: next hit x1.5", screenWidth / 2 - 170,
                     screenHeight / 2 - 100, 24, GREEN);
    } else if (_fState == FightState::PLAYER_QTE) {
      UiFont::Draw("QTE! PRESS:", screenWidth / 2 - 100, screenHeight / 2 - 150,
                   30, WHITE);
      UiFont::Draw(TextFormat("%c", _qteKey), screenWidth / 2 - 30,
                   screenHeight / 2 - 100, 70, YELLOW);
      DrawRectangle(screenWidth / 2 - 100, screenHeight / 2,
                    200 * (_fightTimer / 1.5f), 15, ORANGE);
    } else if (_fState == FightState::PLAYER_ATTACK) {
      if (_qteKey == 1) {
        if (_awaiting == Action::NONE) // the damage is the server's
          UiFont::Draw(TextFormat("HIT! -%d", _lastDamage),
                       screenWidth / 2 - 80, screenHeight / 2 - 100, 50, GREEN);
      } else
        UiFont::Draw("MISS!", screenWidth / 2 - 60, screenHeight / 2 - 100, 50,
                     RED);
    } else if (_fState == FightState::PLAYER_DEFEND) {
      UiFont::Draw("GUARD UP!", screenWidth / 2 - 110, screenHeight / 2 - 100,
                   50, SKYBLUE);
    } else if (_fState == FightState::NPC_ATTACK && _fleeing) {
      UiFont::Draw("RUNNING AWAY...", screenWidth / 2 - 170,
                   screenHeight / 2 - 100, 50, ORANGE);
    } else if (_fState == FightState::END) {
      switch (_result) {
      case FightResult::VICTORY:
        UiFont::Draw("WIN !", screenWidth / 2 - 60, screenHeight / 2 - 100, 50,
                     GREEN);
        UiFont::Draw(TextFormat("+%d XP", _enemy.hp), screenWidth / 2 - 50,
                     screenHeight / 2 - 40, 30, GOLD);
        break;
      case FightResult::FLED:
        UiFont::Draw(TextFormat("FLED ! (-%d)", _lastTaken),
                     screenWidth / 2 - 130, screenHeight / 2 - 100, 50, ORANGE);
        break;
      default:
        UiFont::Draw("KO !", screenWidth / 2 - 50, screenHeight / 2 - 100, 50,
                     RED);
        UiFont::Draw("You wake up at the reception with half your energy",
                     screenWidth / 2 - 300, screenHeight / 2 - 40, 24, WHITE);
        break;
      }
      UiFont::Draw("Press ENTER or ESC to exit", screenWidth / 2 - 140,
                   screenHeight / 2 + 20, 20, WHITE);
    }
  }
}