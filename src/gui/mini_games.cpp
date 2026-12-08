#include "gui/mini_games.hpp"
#include "gui/ui_font.hpp"

void MiniGames::Init(AssetManager &manager) {
  _benchTex = manager.getBenchTexture();
  _squatsTex = manager.getSquatsTexture();
  _sprintTex = manager.getSprintTexture();
  SetTextureFilter(_benchTex, TEXTURE_FILTER_POINT);
  SetTextureFilter(_squatsTex, TEXTURE_FILTER_POINT);
  SetTextureFilter(_sprintTex, TEXTURE_FILTER_POINT);

  _fightBgTex = manager.getFightTexture();
  _leftFightTex = manager.getLeftFightTexture();
  _rightFightTex = manager.getRightFightTexture();
  SetTextureFilter(_leftFightTex, TEXTURE_FILTER_POINT);
  SetTextureFilter(_rightFightTex, TEXTURE_FILTER_POINT);
}

void MiniGames::StartExercise(ExerciseType type) {
  _activeExercise = type;
  _exerciseDuration = 0.0f;
  _exerciseSwap = 0.0f;
  _exerciseFrame = 0;
}

void MiniGames::OpenFight(const EnemyMeta &enemy, int playerHp) {
  _isFighting = true;
  _enemy = enemy;
  _phase = Phase::CHOOSE;
  _started = false;
  _action.clear();
  _status.clear();
  _playerHp = playerHp;
  _enemyHp = enemy.hp;
  _damage = 0;
  _taken = 0;
}

void MiniGames::OnFightReply(const std::string &action,
                             const JsonValue &reply) {
  _action = action;
  _playerHp = reply["attacker_hp"].asInt(_playerHp);
  _enemyHp = reply["target_hp"].asInt(_enemyHp);
  _damage = reply["damage"].asInt();
  _taken = reply["damage_taken"].asInt();
  _status = reply["status"].asString("combat");
  _started = (_status == "combat");
  _phase = Phase::ROUND;
  _timer = ROUND_TIME;
}

std::string MiniGames::Update(float dt) {
  if (IsExercising()) {
    _exerciseDuration += dt;
    _exerciseSwap += dt;
    if (_exerciseSwap >= 0.5f) {
      _exerciseSwap -= 0.5f;
      _exerciseFrame = 1 - _exerciseFrame;
    }
    if (_exerciseDuration >= EXERCISE_TIME) {
      _activeExercise = ExerciseType::NONE;
    }
    return "";
  }
  if (!_isFighting) {
    return "";
  }

  switch (_phase) {
  case Phase::CHOOSE:
    if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1)) {
      _phase = Phase::WAITING;
      return "ATTACK " + _enemy.id;
    }
    if (_started && (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_KP_2))) {
      _phase = Phase::WAITING;
      return "DEFEND";
    }
    if (_started && (IsKeyPressed(KEY_THREE) || IsKeyPressed(KEY_KP_3))) {
      _phase = Phase::WAITING;
      return "FLEE";
    }
    // Before the first attack the player can still walk away
    if (!_started && IsKeyPressed(KEY_ESCAPE)) {
      _isFighting = false;
    }
    break;
  case Phase::WAITING:
    break;
  case Phase::ROUND:
    _timer -= dt;
    if (_timer <= 0.0f) {
      _phase = (_status == "combat") ? Phase::CHOOSE : Phase::OVER;
    }
    break;
  case Phase::OVER:
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE)) {
      _isFighting = false;
    }
    break;
  }
  return "";
}

void MiniGames::Draw(int screenWidth, int screenHeight) const {
  if (IsExercising()) {
    DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.7f));
    Texture2D tex = _benchTex;
    const char *label = "BENCH PRESS";
    if (_activeExercise == ExerciseType::SQUATS) {
      tex = _squatsTex;
      label = "SQUATS / LEG PRESS";
    } else if (_activeExercise == ExerciseType::SPRINT) {
      tex = _sprintTex;
      label = "CARDIO SPRINT";
    }
    const float frameW = tex.width / 2.0f;
    const float frameH = (float)tex.height;
    const float scale = 1.5f;
    const Rectangle src = {_exerciseFrame * frameW, 0.0f, frameW, frameH};
    const Rectangle dest = {(screenWidth - frameW * scale) / 2.0f,
                            (screenHeight - frameH * scale) / 2.0f,
                            frameW * scale, frameH * scale};
    DrawTexturePro(tex, src, dest, {0.0f, 0.0f}, 0.0f, WHITE);
    UiFont::Draw(label, screenWidth / 2 - UiFont::Measure(label, 30) / 2, 80,
                 30, YELLOW);

    const float progress = _exerciseDuration / EXERCISE_TIME;
    DrawRectangle(screenWidth / 2 - 150, screenHeight - 100, 300, 20, DARKGRAY);
    DrawRectangle(screenWidth / 2 - 150, screenHeight - 100,
                  (int)(300 * progress), 20, GREEN);
    DrawRectangleLines(screenWidth / 2 - 150, screenHeight - 100, 300, 20,
                       WHITE);
    return;
  }
  if (!_isFighting) {
    return;
  }

  DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.8f));
  const Vector2 bgPos = {
      (screenWidth - _fightBgTex.width * _fightBgScale) / 2.0f,
      (screenHeight - _fightBgTex.height * _fightBgScale) / 2.0f};
  DrawTextureEx(_fightBgTex, bgPos, 0.0f, _fightBgScale, WHITE);

  // Sprite frames: 0 idle, 1 punching (player) / 0 hit (enemy), 3 hit
  // (player) / 2 punching (enemy)
  int pFrame = 0;
  int nFrame = 3;
  if (_phase == Phase::ROUND && !InEnemyTurn() && _action == "ATTACK") {
    pFrame = 1;
    nFrame = 0;
  } else if (InEnemyTurn() && _taken > 0) {
    pFrame = 3;
    nFrame = 2;
  } else if (_phase == Phase::OVER) {
    pFrame = (_status == "defeat") ? 3 : 0;
    nFrame = (_status == "victory") ? 0 : 3;
  }
  const float pW = _leftFightTex.width / 4.0f;
  const float pH = _leftFightTex.height / 2.0f;
  const float nW = _rightFightTex.width / 4.0f;
  const float nH = _rightFightTex.height / 2.0f;
  const Rectangle pSrc = {pFrame * pW, 0.0f, pW, pH};
  const Rectangle pDest = {screenWidth / 4.0f + 150.0f - pW * _spriteScale / 2,
                           screenHeight / 2.0f - pH * _spriteScale / 2 + 50,
                           pW * _spriteScale, pH * _spriteScale};
  DrawTexturePro(_leftFightTex, pSrc, pDest, {0, 0}, 0.0f, WHITE);
  const Rectangle nSrc = {nFrame * nW, nH, nW, nH};
  const Rectangle nDest = {3.0f * screenWidth / 4.0f - 50.0f -
                               nW * _spriteScale / 2,
                           screenHeight / 2.0f - nH * _spriteScale / 2 + 50,
                           nW * _spriteScale, nH * _spriteScale};
  DrawTexturePro(_rightFightTex, nSrc, nDest, {0, 0}, 0.0f, WHITE);

  UiFont::Draw(TextFormat("YOUR HP: %d", _playerHp), screenWidth / 4 - 120, 50,
               30, GOLD);
  UiFont::Draw(
      TextFormat("%s: %d / %d", _enemy.name.c_str(), _enemyHp, _enemy.hp),
      3 * screenWidth / 4 - 160, 50, 30, RED);

  const int cx = screenWidth / 2;
  const int cy = screenHeight / 2;
  switch (_phase) {
  case Phase::CHOOSE:
    if (!_started) {
      UiFont::Draw("[1] ATTACK   [ESC] Leave", cx - 180, cy - 150, 30, WHITE);
    } else {
      UiFont::Draw("[1] ATTACK   [2] DEFEND   [3] FLEE", cx - 250, cy - 150, 30,
                   WHITE);
      if (_action == "DEFEND")
        UiFont::Draw("Riposte ready: next hit x1.5", cx - 170, cy - 100, 24,
                     GREEN);
    }
    break;
  case Phase::WAITING:
    UiFont::Draw("...", cx - 20, cy - 150, 40, WHITE);
    break;
  case Phase::ROUND:
    if (!InEnemyTurn()) {
      if (_action == "ATTACK")
        UiFont::Draw(TextFormat("HIT! -%d", _damage), cx - 80, cy - 100, 50,
                     GREEN);
      else if (_action == "DEFEND")
        UiFont::Draw("GUARD UP!", cx - 110, cy - 100, 50, SKYBLUE);
      else
        UiFont::Draw("RUNNING AWAY...", cx - 170, cy - 100, 50, ORANGE);
    } else if (_taken > 0) {
      UiFont::Draw(TextFormat("%s hits you: -%d", _enemy.name.c_str(), _taken),
                   cx - 200, cy - 100, 40, RED);
    }
    break;
  case Phase::OVER:
    if (_status == "victory") {
      UiFont::Draw("WIN !", cx - 60, cy - 100, 50, GREEN);
    } else if (_status == "fled") {
      UiFont::Draw("FLED !", cx - 70, cy - 100, 50, ORANGE);
    } else {
      UiFont::Draw("KO !", cx - 50, cy - 100, 50, RED);
      UiFont::Draw("You wake up at the reception with half your HP", cx - 290,
                   cy - 40, 24, WHITE);
    }
    UiFont::Draw("Press ENTER or ESC to exit", cx - 140, cy + 20, 20, WHITE);
    break;
  }
}
