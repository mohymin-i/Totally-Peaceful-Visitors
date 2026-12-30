#pragma once

#include <optional>
#include <string>
#include <vector>

#include "sim/fleet/battle.hpp"

namespace sim {

// What became of a ship once a battle was over.
struct ShipResult {
  std::string name;
  Side side = Side::kPlayer;
  std::string ship_class;
  ShipStatus status = ShipStatus::kActive;
  // Fighters still in flight are back aboard if the ship could take them.
  ShipCondition condition;
  // Whether it can leave under its own power: engines and air work, and someone is at the helm.
  bool can_sail = false;
  // Only its vital crew is left, so it is lost even if it gets home.
  bool air_lost = false;
  // Lost to a mutiny for good.
  bool deserted = false;
  // Crew taken alive when the ship was seized.
  double captives = 0.0;
};

// Everything a campaign needs to know about a battle.
struct BattleResult {
  double score = 0.0;
  ObjectiveStatus objective = ObjectiveStatus::kPending;
  // The side with more points left in working ships, wherever they are now. It can come back for
  // wrecks and disabled ships. Nobody if neither has any left.
  std::optional<Side> holds_field;
  // What the enemy thinks of the player after what it saw.
  double opinion = 0.0;
  // In the order of Battle::ships().
  std::vector<ShipResult> ships;
};

BattleResult battle_result(const Battle& battle);

}  // namespace sim
