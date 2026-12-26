#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "sim/core/random.hpp"
#include "sim/fleet/command.hpp"
#include "sim/fleet/scenario.hpp"

namespace sim {

struct Ship {
  std::string name;
  ShipClass ship_class;
  Motion motion;
  // Velocity change still to be delivered by the current burn.
  Vec2 burn_remaining;
  bool destroyed = false;
};

class Battle {
 public:
  // Uses `random` to vary the starting positions.
  Battle(const Scenario& scenario, Random& random);

  // The only way to act on the battle. A rejected command changes nothing.
  CommandResult submit(const Command& command);

  // Advances the battle by one fixed timestep.
  void step();

  std::int64_t tick() const { return tick_; }
  std::span<const Ship> ships() const { return ships_; }

  // Fingerprint of the full state. Two runs match if their fingerprints match on every tick.
  std::uint64_t state_hash() const;

 private:
  CommandResult apply(const Burn& burn);
  void step_ship(Ship& ship) const;

  double tick_seconds_;
  std::int64_t tick_ = 0;
  std::vector<Body> bodies_;
  std::vector<Ship> ships_;
};

}  // namespace sim
