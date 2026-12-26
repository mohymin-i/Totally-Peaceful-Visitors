#pragma once

#include <cstddef>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/scenario.hpp"

namespace sim {

// Feeds a scenario's scripted commands into a battle at the right ticks.
class ScenarioRunner {
 public:
  ScenarioRunner(const Scenario& scenario, Random& random);

  bool finished() const { return battle_.tick() >= scenario_.duration_ticks; }

  // Issues the commands due now, then advances the battle by one tick. Throws std::runtime_error
  // if a scripted command is rejected, because that means the script itself is wrong.
  void step();

  const Battle& battle() const { return battle_; }

 private:
  Scenario scenario_;
  Battle battle_;
  std::size_t next_command_ = 0;
};

}  // namespace sim
