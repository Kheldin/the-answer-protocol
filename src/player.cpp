#include "player.hpp"
#include <algorithm>
#include <utility>

Player::Player(std::string name, int maxEnergy)
    : username(std::move(name)), _energy(maxEnergy), _maxEnergy(maxEnergy) {}

void Player::consumeEnergy(int amount) {
  if (amount <= 0)
    return;
  _energy = std::max(0, _energy - amount);
}

void Player::restoreEnergy(int amount) {
  if (amount < 0)
    return;
  _energy = std::min(_maxEnergy, _energy + amount);
}

// Adds XP and processes any resulting level-ups; each level adds +10 max
// energy and carries remaining XP into the next level.
void Player::addXp(int amount) {
  if (amount <= 0)
    return;
  _xp += amount;

  while (_xp >= xpForNextLevel()) {
    _xp -= xpForNextLevel();
    _level++;
    _maxEnergy += 10;
  }
}