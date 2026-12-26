#pragma once

#include <cstddef>
#include <variant>

#include "sim/physics/orbit.hpp"

namespace sim {

// Position of a ship in Battle::ships(). It stays valid for the whole battle.
struct ShipId {
  std::size_t index = 0;
};

// Orders a ship to change its velocity by a set amount, as fast as its engines allow. A new burn
// replaces any burn still in progress.
struct Burn {
  ShipId ship;
  Vec2 velocity_change;
};

// Every action by the player, the AI or a script is one of these. Add new kinds to the variant;
// the compiler then points out each place that must handle them.
using Command = std::variant<Burn>;

enum class CommandResult { kAccepted, kUnknownShip, kShipDestroyed, kInvalidValue };

}  // namespace sim
