#pragma once

#include <vector>

#include "sim/fleet/battle.hpp"

namespace sim {

enum class Plan {
  kGuard,  // Protect the station, and hunt any intruder that comes close.
  kRaid,   // Disable the station, then leave.
};

// A simple AI that runs one side. It sees the same battle as the player and acts only through
// commands. Running the raid plan lets battles be tested without a player.
class Commander {
 public:
  Commander(Side side, Plan plan, const CommanderRules& rules)
      : side_(side), plan_(plan), rules_(rules) {}

  // Call once per tick. Gives new orders every few seconds.
  void update(Battle& battle);

 private:
  void command_ship(Battle& battle, ShipId id);
  void command_fighters(Battle& battle, ShipId id) const;
  // Resting pays off while two others hold the line. A side with more ships should press on
  // instead.
  bool can_rest(const Battle& battle, ShipId id) const;
  void leave(Battle& battle, ShipId id) const;
  void withdraw(Battle& battle, ShipId id) const;

  Side side_;
  Plan plan_;
  // Its own copy, so that two commanders can fight in different ways.
  CommanderRules rules_;
  // Per ship: whether it is pulling back to regain power.
  std::vector<bool> withdrawing_;
};

}  // namespace sim
