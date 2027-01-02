#pragma once

#include <optional>
#include <vector>

#include "sim/fleet/battle.hpp"

namespace sim {

enum class Plan {
  kGuard,  // Protect the target, and hunt any intruder that comes close.
  kRaid,   // Fight the guards, deal with the target, then leave.
  kHunt,   // Go after enemy ships wherever they are.
  kRush,   // Go straight for the station and ignore the guards. Shows whether raw speed is enough.
};

// Ways for raiders to play, used to check that good tactics beat brute force.
enum class Tactic {
  kStandard,    // Lure the guards away from the station, and rotate worn ships.
  kNoRotation,  // The same, but tired ships fight on.
  kBrawl,       // Follow the guards under the station's guns.
  kRush,        // Ignore the guards and close in on the station.
};

// A simple AI that runs one side. It sees the same battle as the player and acts only through
// commands. Running the raid plan lets battles be tested without a player.
// `rules` replaces the scenario's commander rules for this side alone, to compare ways of playing.
class Commander {
 public:
  Commander(Side side, Plan plan, std::optional<CommanderRules> rules = std::nullopt)
      : side_(side), plan_(plan), rules_(rules) {}

  // Gives one ship a plan of its own.
  void assign(ShipId id, Plan plan);

  // Call once per tick. Gives new orders every few seconds.
  void update(Battle& battle);

 private:
  void command_ship(Battle& battle, ShipId id);
  void command_fighters(Battle& battle, ShipId id) const;
  // Resting pays off while another ship with working shields holds the line.
  bool can_rest(const Battle& battle, ShipId id) const;
  bool mission_over(const Battle& battle, Plan plan) const;
  Plan plan_for(ShipId id) const;
  void leave(Battle& battle, ShipId id) const;
  void withdraw(Battle& battle, ShipId id) const;
  const CommanderRules& rules_for(const Battle& battle) const {
    return rules_ ? *rules_ : battle.rules().commander;
  }

  Side side_;
  Plan plan_;
  std::optional<CommanderRules> rules_;
  // Per ship, where it differs from the plan for the side.
  std::vector<std::optional<Plan>> own_plans_;
  // Per ship: whether it is pulling back to regain power.
  std::vector<bool> withdrawing_;
};

// A commander for the player's side. `rules` are the scenario's.
Commander make_raider(Tactic tactic, CommanderRules rules);

}  // namespace sim
