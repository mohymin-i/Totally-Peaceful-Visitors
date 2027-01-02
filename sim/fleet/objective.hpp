#pragma once

#include <optional>

#include "sim/fleet/command.hpp"

namespace sim {

// What the player's side must achieve. The enemy's objective is always to prevent it.
enum class ObjectiveKind {
  kDestroy,  // Destroy or seize the target. It counts even if nobody gets home.
  kProtect,  // Keep the target working until a set time.
  kDefeat,   // Put every enemy ship out of action.
  kWound,    // Cost the enemy a share of its points.
  kTake,     // Disable or seize the target, then hold it. Needs at least one surviving ship.
};

struct Objective {
  ObjectiveKind kind = ObjectiveKind::kTake;
  // The ship or station to destroy, protect or take.
  std::optional<ShipId> target;
  double until_seconds = 0.0;  // For kProtect.
  double share = 0.0;          // For kWound.
  double hold_seconds = 0.0;   // For kTake.
  double hold_radius = 0.0;    // For kTake.
  // Whether the fleet has to get away afterward. Otherwise the player may end the battle as soon as
  // the objective is decided.
  bool must_withdraw = false;
};

enum class ObjectiveStatus { kPending, kMet, kFailed };

}  // namespace sim
