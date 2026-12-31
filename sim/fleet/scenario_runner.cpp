#include "sim/fleet/scenario_runner.hpp"

#include <stdexcept>
#include <string>

namespace sim {

ScenarioRunner::ScenarioRunner(const Scenario& scenario, Random random, PlayerControl control,
                               Tactic tactic, std::optional<CommanderRules> enemy_rules)
    : scenario_(scenario), battle_(scenario, random), control_(control) {
  if (!scenario.objective) return;
  Plan enemy_plan = Plan::kGuard;
  std::optional<Plan> player_plan;  // Empty for raids, which can use any tactic.
  switch (scenario.objective->kind) {
    case ObjectiveKind::kDestroy:
    case ObjectiveKind::kTake:
      break;
    case ObjectiveKind::kProtect:
      enemy_plan = Plan::kRaid;
      player_plan = Plan::kGuard;
      break;
    case ObjectiveKind::kDefeat:
    case ObjectiveKind::kWound:
      enemy_plan = Plan::kHunt;
      player_plan = Plan::kHunt;
      break;
  }
  enemy_.emplace(Side::kEnemy, enemy_plan, enemy_rules);
  if (control == PlayerControl::kAutomatic) {
    automatic_player_ = player_plan ? Commander(Side::kPlayer, *player_plan)
                                    : make_raider(tactic, scenario.rules.commander);
  }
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

void ScenarioRunner::send_enemy(const ShipSetup& setup, Plan plan) {
  if (!enemy_) throw std::runtime_error("nobody commands the enemy");
  battle_.expect(setup);
  enemy_->assign({battle_.ships().size() - 1}, plan);
}

}  // namespace sim
