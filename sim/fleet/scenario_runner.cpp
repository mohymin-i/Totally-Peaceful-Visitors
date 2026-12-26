#include "sim/fleet/scenario_runner.hpp"

#include <stdexcept>
#include <string>

namespace sim {

ScenarioRunner::ScenarioRunner(const Scenario& scenario, Random random, PlayerControl control)
    : scenario_(scenario), battle_(scenario, random), control_(control) {
  if (!scenario.objective) return;
  enemy_.emplace(Side::kEnemy, Plan::kGuard, scenario.rules.commander);
  if (control == PlayerControl::kAutomatic)
    automatic_player_.emplace(Side::kPlayer, Plan::kRaid, scenario.rules.commander);
}

bool ScenarioRunner::finished() const {
  return battle_.finished() ||
         (control_ == PlayerControl::kAutomatic && battle_.tick() >= scenario_.duration_ticks);
}

void ScenarioRunner::step() {
  while (next_command_ < scenario_.script.size() &&
         scenario_.script[next_command_].tick <= battle_.tick()) {
    const CommandResult result = battle_.submit(scenario_.script[next_command_].command);
    if (result != CommandResult::kAccepted) {
      throw std::runtime_error("scripted command " + std::to_string(next_command_) +
                               " was rejected at tick " + std::to_string(battle_.tick()) + ": " +
                               describe(result));
    }
    ++next_command_;
  }
  if (automatic_player_) automatic_player_->update(battle_);
  if (enemy_) enemy_->update(battle_);
  battle_.step();
}

}  // namespace sim
