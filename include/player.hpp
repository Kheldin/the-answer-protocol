#pragma once

#include <string>
#include <vector>

class Player {
public:
  Player() = default;
  Player(std::string name, int maxEnergy = 100);

  std::string username{};
  std::string group{};

  std::string room{"reception"};
  std::vector<std::string> inventory{};

  const std::string &getName() const { return username; }
  void setName(const std::string &name) { username = name; }
  int getEnergy() const { return _energy; }
  int getMaxEnergy() const { return _maxEnergy; }
  int getLevel() const { return _level; }
  int getXp() const { return _xp; }
  int getBonusDamage() const { return _bonusDamage; }
  bool hasEnergy(int cost = 1) const { return _energy >= cost; }
  void setBonusDamage(int bonus) { _bonusDamage = bonus; }

  int &energyRef() { return _energy; }
  int &bonusDamageRef() { return _bonusDamage; }

  void consumeEnergy(int amount);
  void restoreEnergy(int amount);
  void addXp(int amount);
  // XP needed to reach the next level (getXp() restarts at 0 on level up)
  int xpForNextLevel() const { return _level * 100; }
  // The GUI shows the server's numbers (STATUS)
  void setStats(int energy, int maxEnergy, int level, int xp) {
    _energy = energy;
    _maxEnergy = maxEnergy;
    _level = level;
    _xp = xp;
  }

private:
  int _energy{100};
  int _maxEnergy{100};
  int _level{1};
  int _xp{0};
  int _bonusDamage{0};
};
