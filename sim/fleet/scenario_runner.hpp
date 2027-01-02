#pragma once

#include <cstddef>
#include <optional>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/commander.hpp"
#include "sim/fleet/scenario.hpp"

namespace sim {

enum class PlayerControl { kHuman, kAutomatic };

// Runs a battle together with its scripted commands and AI commanders. `enemy_rules` sets how well
// the enemy plays; without them it uses the scenario's.
class ScenarioRunner {
 public:
  ScenarioRunner(const Scenario& scenario, Random random,
                 PlayerControl control = PlayerControl::kAutomatic,
                 Tactic tactic = Tactic::kStandard,
                 std::optional<CommanderRules> enemy_rules = std::nullopt);

  // True when the battle is over, or when a run without a player reaches its time limit.
  bool finished() const;

  // Issues the commands due now, then advances the battle by one tick. Throws std::runtime_error
  // if a scripted command is rejected, because that means the script itself is wrong.
  void step();

  // Announces an enemy ship that the scenario did not know about, and what it is to do. Needs a
  // scenario with an objective, because others have no enemy commander.
  void send_enemy(const ShipSetup& setup, Plan plan);

  Battle& battle() { return battle_; }
  const Battle& battle() const { return battle_; }

 private:
  Scenario scenario_;
  Battle battle_;
  PlayerControl control_;
  // Scenarios with an objective have an enemy AI. Others are driven by their script alone.
  std::optional<Commander> enemy_;
  std::optional<Commander> automatic_player_;
  std::size_t next_command_ = 0;
};

}  // namespace sim
