// Someone who has never played sends every ship at the target and watches. The first challenge has to
// be winnable that way, and every later one may ask for more.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "sim/fleet/condition.hpp"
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

bool is_resting(const sim::Ship& ship) {
  return std::holds_alternative<sim::RetreatOrder>(ship.order);
}

// Sends everyone home, or at the enemy unless they are resting.
void order_everyone(sim::Battle& battle) {
  const std::optional<ShipId> enemy = pick_enemy(battle);
  constexpr double kFirstRange = 50.0;  // Where the slider of the client starts.
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const sim::Ship& ship = battle.ships()[i];
    if (ship.side != Side::kPlayer || !ship.active()) continue;
    if (battle.objective_met()) {
      battle.submit(
          sim::SetCourse{{i}, {battle.nearest_exit(ship.motion.position)}, std::nullopt});
    } else if (!is_resting(ship)) {
      battle.submit(sim::SetTarget{{i}, enemy});
      battle.submit(
          sim::HoldRange{{i}, enemy.value_or(*battle.objective_target()), kFirstRange});
    }
  }
}

// Presses the button in each warning, a few seconds after it appears.
class Listener {
 public:
  void update(sim::Battle& battle) {
    warned_at_.resize(battle.ships().size());
    for (std::size_t i = 0; i < battle.ships().size(); ++i) {
      const sim::Ship& ship = battle.ships()[i];
      if (ship.side != Side::kPlayer || is_resting(ship) ||
          !sim::needs_rest(ship, battle.rules().retreat)) {
        warned_at_[i].reset();
        continue;
      }
      if (!warned_at_[i]) warned_at_[i] = battle.seconds();
      constexpr double kReaction = 5.0;
      if (battle.seconds() - *warned_at_[i] > kReaction) battle.submit(sim::PullBack{{i}});
    }
  }

 private:
  std::vector<std::optional<double>> warned_at_;
};

Outcome play(const std::string& name, const std::string& level, int battles,
             bool heeds_warnings = false) {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, name);
  const auto levels = sim::load_difficulties(TPV_DATA_DIR);
  const auto& enemy = std::ranges::find(levels, level, &sim::Difficulty::id)->commander;
  Outcome outcome;
  for (int seed = 1; seed <= battles; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(static_cast<std::uint64_t>(seed)),
                               sim::PlayerControl::kHuman, sim::Tactic::kStandard, enemy);
    sim::Battle& battle = runner.battle();
    Listener listener;
    std::optional<ShipId> attacked;
    bool was_met = false;
    while (!runner.finished()) {
      // Only when something has changed, as a person would.
      const std::optional<ShipId> next = pick_enemy(battle);
      const bool has_rested = std::ranges::any_of(battle.events(), [](const sim::Event& event) {
        return event.kind == sim::EventKind::kRested;
      });
      if (battle.tick() == 0 || next != attacked || battle.objective_met() != was_met ||
          has_rested) {
        attacked = next;
        was_met = battle.objective_met();
        order_everyone(battle);
      }
      if (heeds_warnings && !battle.objective_met()) listener.update(battle);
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

// Enough that chance and the rounding of a processor cannot decide the result.
constexpr int kBattles = 40;

TEST_CASE("the obvious plan wins the first challenge") {
  for (const std::string level : {"easy", "normal", "hard"}) {
    const Outcome outcome = play("lunch_break", level, kBattles);
    CAPTURE(level, outcome.victories, outcome.ships_lost);
    CHECK(outcome.victories >= kBattles * 3 / 4);
    // It costs something, though, or there would be nothing to do better.
    CHECK(outcome.ships_lost > 0);
    CHECK(outcome.ships_lost < 2 * kBattles);
  }
}

TEST_CASE("pulling back when warned saves ships") {
  const Outcome ignoring = play("lunch_break", "easy", kBattles);
  const Outcome heeding = play("lunch_break", "easy", kBattles, true);
  CAPTURE(ignoring.ships_lost, heeding.ships_lost);
  CHECK(heeding.ships_lost < ignoring.ships_lost / 2);
  CHECK(heeding.victories >= kBattles * 3 / 4);
}

TEST_CASE("the second challenge takes more than the obvious plan") {
  CHECK(play("supply_station", "normal", 5).victories <= 1);
}
