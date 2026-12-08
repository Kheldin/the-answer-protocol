#pragma once

#include "gui/asset_manager.hpp"
#include "gui/json_parser.hpp"
#include "raylib.h"
#include <string>

enum class ExerciseType { NONE, BENCH, SQUATS, SPRINT };

// Full-screen scenes drawn over the room:
// - exercises: a short animation, for fun only. The RFC has no command for
//   them, so they change nothing on the server.
// - fights: the server plays them (README "Combat system"). The screen
//   sends the player's choice (ATTACK <npc>, DEFEND, FLEE) and shows the
//   server's answer.
class MiniGames {
public:
  void Init(AssetManager &manager);

  bool IsAnyActive() const { return _isFighting || IsExercising(); }
  bool IsExercising() const { return _activeExercise != ExerciseType::NONE; }

  void StartExercise(ExerciseType type);

  void OpenFight(const EnemyMeta &enemy, int playerHp);
  // The server's reply to the command Update() returned (ATTACK, DEFEND or
  // FLEE): {"attacker_hp", "target_hp", "damage", "damage_taken", "status"}
  void OnFightReply(const std::string &action, const JsonValue &reply);
  void CloseFight() { _isFighting = false; }

  // Returns the command to send to the server, or ""
  std::string Update(float dt);
  void Draw(int screenWidth, int screenHeight) const;

private:
  // CHOOSE: waiting for a key; WAITING: for the server's reply; ROUND:
  // showing the reply (the player's move, then the enemy's hit); OVER:
  // victory, defeat or fled.
  enum class Phase { CHOOSE, WAITING, ROUND, OVER };
  static constexpr float ROUND_TIME = 1.6f;
  static constexpr float EXERCISE_TIME = 6.0f;

  bool InEnemyTurn() const {
    return _phase == Phase::ROUND && _timer < ROUND_TIME / 2;
  }

  // Exercises
  Texture2D _benchTex{};
  Texture2D _squatsTex{};
  Texture2D _sprintTex{};
  ExerciseType _activeExercise{ExerciseType::NONE};
  float _exerciseDuration{0.0f};
  float _exerciseSwap{0.0f};
  int _exerciseFrame{0};

  // Fight
  Texture2D _fightBgTex{};
  Texture2D _leftFightTex{};
  Texture2D _rightFightTex{};
  float _fightBgScale{1.5f};
  float _spriteScale{0.8f};
  bool _isFighting{false};
  EnemyMeta _enemy{};
  Phase _phase{Phase::CHOOSE};
  float _timer{0.0f};
  bool _started{false};  // after the first ATTACK: DEFEND and FLEE work
  std::string _action{}; // the last command: ATTACK, DEFEND or FLEE
  std::string _status{}; // the server's: combat, victory, defeat, fled
  int _playerHp{0};
  int _enemyHp{0};
  int _damage{0};
  int _taken{0};
};
