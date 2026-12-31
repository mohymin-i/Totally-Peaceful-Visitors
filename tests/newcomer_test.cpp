// Someone who has never played sends every ship at the target and watches. The first challenge has to
// be winnable that way, and every later one may ask for more.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>

#include "sim/fleet/scenario_runner.hpp"

namespace {

using sim::ShipId;
using sim::Side;

struct Outcome {
  int victories = 0;
  int ships_lost = 0;
};

// The enemy that a newcomer would attack next: the target, then whoever is left.
std::optional<ShipId> pick_enemy(const sim::Battle& battle) {
  if (battle.ship(*battle.objective_target()).active()) return battle.objective_target();
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    if (battle.ships()[i].side == Side::kEnemy && battle.ships()[i].active()) return ShipId{i};
  }
  return std::nullopt;
}

void order_everyone(sim::Battle& battle) {
  const std::optional<ShipId> enemy = pick_enemy(battle);
  constexpr double kFirstRange = 50.0;  // Where the slider of the client starts.
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const sim::Ship& ship = battle.ships()[i];
    if (ship.side != Side::kPlayer || !ship.active()) continue;
    if (battle.objective_met()) {
      battle.submit(
          sim::SetCourse{{i}, {battle.nearest_exit(ship.motion.position)}, std::nullopt});
    } else {
      battle.submit(sim::SetTarget{{i}, enemy});
      battle.submit(
          sim::HoldRange{{i}, enemy.value_or(*battle.objective_target()), kFirstRange});
    }
  }
}

Outcome play(const std::string& name, const std::string& level, int battles) {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, name);
  const auto levels = sim::load_difficulties(TPV_DATA_DIR);
  const auto& enemy = std::ranges::find(levels, level, &sim::Difficulty::id)->commander;
  Outcome outcome;
  for (int seed = 1; seed <= battles; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(static_cast<std::uint64_t>(seed)),
                               sim::PlayerControl::kHuman, sim::Tactic::kStandard, enemy);
    sim::Battle& battle = runner.battle();
    std::optional<ShipId> attacked;
    bool was_met = false;
    while (!runner.finished()) {
      // Only when something has changed, as a person would.
      const std::optional<ShipId> next = pick_enemy(battle);
      if (battle.tick() == 0 || next != attacked || battle.objective_met() != was_met) {
        attacked = next;
        was_met = battle.objective_met();
        order_everyone(battle);
      }
      runner.step();
    }
    outcome.victories += battle.score() > 0.0 ? 1 : 0;
    for (const sim::Ship& ship : battle.ships()) {
      const bool is_home = ship.status == sim::ShipStatus::kDeparted && !ship.air_lost;
      outcome.ships_lost += ship.side == Side::kPlayer && !is_home ? 1 : 0;
    }
  }
  return outcome;
}

}  // namespace

TEST_CASE("the obvious plan wins the first challenge") {
  constexpr int kBattles = 10;
  for (const std::string level : {"easy", "normal", "hard"}) {
    const Outcome outcome = play("lunch_break", level, kBattles);
    CAPTURE(level, outcome.victories, outcome.ships_lost);
    CHECK(outcome.victories >= 8);
    // It costs something, though, or there would be nothing to do better.
    CHECK(outcome.ships_lost > 0);
    CHECK(outcome.ships_lost < 2 * kBattles);
  }
}

TEST_CASE("the second challenge takes more than the obvious plan") {
  CHECK(play("supply_station", "normal", 5).victories <= 1);
}
