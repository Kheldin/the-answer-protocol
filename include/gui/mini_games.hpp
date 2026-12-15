#pragma once

#include "gui/asset_manager.hpp"
#include "gui/inventory.hpp"
#include "gui/quest_log.hpp"
#include "player.hpp"
#include "raylib.h"
#include <functional>
#include <string>

enum class ExerciseType { NONE, BENCH, SQUATS, SPRINT };

// The server's reply to ATTACK, DEFEND or FLEE
struct CombatReply {
  int attackerHp{-1}; // -1: unchanged (the server refused the command)
  int targetHp{0};
  int damage{0};
  int taken{0};
  std::string status; // "combat", "victory", "fled" or "defeat"
  int respawnHp{-1};  // after a defeat
};

class MiniGames {
public:
  using CommandCallback = std::function<void(const std::string &)>;

  void Init(AssetManager &manager);

  bool IsAnyActive() const {
    return _isShopOpen || _isFighting || _activeExercise != ExerciseType::NONE;
  }
  bool IsShopOpen() const { return _isShopOpen; }
  bool IsFighting() const { return _isFighting; }
  bool IsExercising() const { return _activeExercise != ExerciseType::NONE; }

  void OpenShop() {
    _isShopOpen = true;
    _shopFeedback.clear();
    _shopFeedbackTimer = 0.0f;
  }
  void CloseShop() { _isShopOpen = false; }
  void OnShopReply(bool ok, const std::string &msg) {
    _shopFeedback = msg;
    _shopFeedbackOk = ok;
    _shopFeedbackTimer = 2.5f;
  }

  // The animation of a machine: the caller sends TRAIN, and CancelExercise()
  // stops it if the server refuses.
  bool TryStartExercise(ExerciseType type);
  void CancelExercise() { _activeExercise = ExerciseType::NONE; }
  bool TryStartFight(const Player &player, const EnemyMeta &enemy);
  // Every round is played by the server: these give its reply, or its
  // refusal (ERR), to the fight on screen.
  void OnCombatReply(const CombatReply &reply);
  void OnCombatRefused();
  // True once after a defeat: the player must respawn in the reception
  bool ConsumeRespawn() {
    bool r = _respawnPending;
    _respawnPending = false;
    return r;
  }

  void Update(float dt, Player &player, const CommandCallback &sendCmd);
  void Draw(int screenWidth, int screenHeight, const Player &player) const;

  static constexpr int EXERCISE_ENERGY_COST = 25;
  static constexpr int FIGHT_ENERGY_COST = 20;
  static constexpr int BASE_DAMAGE = 35; // same as the server's ATTACK

private:
  // PLAYER_CHOICE: [1] ATTACK (QTE), [2] DEFEND, [3] FLEE. A hit QTE sends
  // ATTACK, a missed one sends nothing; DEFEND and FLEE are sent as is. The
  // server plays the round (README "Combat"); the screen shows its reply.
  enum class FightState {
    PLAYER_WAIT,
    PLAYER_CHOICE,
    PLAYER_QTE,
    PLAYER_ATTACK,
    PLAYER_DEFEND,
    NPC_WAIT,
    NPC_ATTACK,
    END
  };
  enum class FightResult { NONE, VICTORY, FLED, DEFEAT };

  enum class Action { NONE, ATTACK, DEFEND, FLEE };
  void Send(Action action, const CommandCallback &sendCmd);

  // Shop (aligned to the four BUY buttons and top-right [X] of shop.png)
  Texture2D _shopTex{};
  float _shopScale{0.7f};
  bool _isShopOpen{false};
  Rectangle _item1{615.0f, 491.0f, 310.0f, 55.0f};
  Rectangle _item2{615.0f, 818.0f, 310.0f, 55.0f};
  Rectangle _item3{1165.0f, 491.0f, 310.0f, 55.0f};
  Rectangle _item4{1182.0f, 818.0f, 290.0f, 55.0f};
  Rectangle _shopClose{1480.0f, 152.0f, 64.0f, 52.0f};
  float _shopClickTimers[4]{0.0f, 0.0f, 0.0f, 0.0f};
  std::string _shopFeedback;
  bool _shopFeedbackOk{true};
  float _shopFeedbackTimer{0.0f};

  // Exercices
  Texture2D _benchTex{};
  Texture2D _squatsTex{};
  Texture2D _sprintTex{};
  ExerciseType _activeExercise{ExerciseType::NONE};
  float _exerciseDuration{0.0f};
  float _exerciseSwap{0.0f};
  int _exerciseFrame{0};

  // Fight QTE
  Texture2D _fightBgTex{};
  Texture2D _leftFightTex{};
  Texture2D _rightFightTex{};
  float _fightBgScale{1.5f};
  float _spriteScale{0.8f};
  bool _isFighting{false};
  int _npcEnergy{100};
  EnemyMeta _enemy{};
  bool _riposte{false}; // after DEFEND: next hit deals x1.5
  bool _fleeing{false};
  bool _engaged{false}; // the server has started this fight (first ATTACK)
  Action _awaiting{Action::NONE}; // sent, reply not received yet
  CombatReply _reply{};
  int _lastDamage{0};
  int _lastTaken{0};
  FightResult _result{FightResult::NONE};
  bool _respawnPending{false};
  FightState _fState{FightState::PLAYER_WAIT};
  int _qteKey{0};
  float _fightTimer{0.0f};
  int _pFrame{0};
  int _nFrame{3};
};