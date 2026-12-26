// Bugs found in review or play. Each test failed before its fix.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/commander.hpp"

namespace {

using sim::CommandResult;
using sim::EventKind;
using sim::ShipId;
using sim::ShipStatus;

constexpr ShipId kCruiser{0};
constexpr ShipId kStation{3};
constexpr ShipId kEnemyFrigate{5};

sim::Scenario scenario_without_scatter() {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  scenario.start_scatter = 0.0;
  return scenario;
}

bool happened(const sim::Battle& battle, EventKind kind) {
  return std::ranges::any_of(battle.events(),
                             [&](const sim::Event& event) { return event.kind == kind; });
}

}  // namespace

TEST_CASE("events caused by a command are reported on the next step, once") {
  sim::Battle battle(scenario_without_scatter(), sim::Random(1));
  REQUIRE(battle.submit(sim::LaunchFighters{kCruiser, kCruiser, 0.5}) == CommandResult::kAccepted);
  battle.step();
  CHECK(happened(battle, EventKind::kFightersLaunched));
  battle.step();
  CHECK_FALSE(happened(battle, EventKind::kFightersLaunched));
}

TEST_CASE("crews stop firing when their target is disabled, unless ordered again") {
  sim::Scenario scenario = scenario_without_scatter();
  // A nearly dead frigate alone beside the cruiser.
  sim::ShipSetup frigate = scenario.ships[kEnemyFrigate.index];
  frigate.motion = scenario.ships[kCruiser.index].motion;
  frigate.motion.position.y += 20.0;
  frigate.ship_class.hull = 60.0;
  frigate.ship_class.batteries.clear();
  scenario.ships = {scenario.ships[kCruiser.index], frigate};
  scenario.objective.reset();
  constexpr ShipId kTarget{1};

  sim::Battle battle(scenario, sim::Random(1));
  battle.submit(sim::HoldRange{kCruiser, kTarget, 20.0});
  battle.submit(sim::SetTarget{kCruiser, kTarget});
  while (battle.ship(kTarget).active() && battle.seconds() < 300.0) battle.step();
  REQUIRE(battle.ship(kTarget).status == ShipStatus::kDisabled);
  for (int i = 0; i < 2000; ++i) battle.step();
  CHECK(battle.ship(kTarget).status == ShipStatus::kDisabled);

  REQUIRE(battle.submit(sim::SetTarget{kCruiser, kTarget}) == CommandResult::kAccepted);
  for (int i = 0; i < 2000; ++i) battle.step();
  CHECK(battle.ship(kTarget).status == ShipStatus::kDestroyed);
}

TEST_CASE("a new movement order releases the facing left by a drawn course") {
  sim::Battle battle(scenario_without_scatter(), sim::Random(1));
  const sim::Vec2 start = battle.ship(kCruiser).motion.position;
  battle.submit(sim::SetCourse{kCruiser, {start + sim::Vec2{10.0, 0.0}}, 1.0});
  while (!battle.ship(kCruiser).ordered_heading && battle.seconds() < 200.0) battle.step();
  REQUIRE(battle.ship(kCruiser).ordered_heading);
  battle.submit(sim::HoldRange{kCruiser, kStation, 50.0});
  CHECK_FALSE(battle.ship(kCruiser).ordered_heading);
}

TEST_CASE("guards return to the station from a distant moon") {
  sim::Scenario scenario = scenario_without_scatter();
  const sim::Vec2 moon = scenario.bodies[1].position;
  scenario.ships[kEnemyFrigate.index].motion = {{moon.x + 15.0, moon.y}, {}};
  // No intruders, so the guard has nothing to chase.
  for (std::size_t i = 0; i < 3; ++i) scenario.ships[i].arrives_at_seconds = 1e6;
  sim::Battle battle(scenario, sim::Random(1));
  sim::Commander commander(sim::Side::kEnemy, sim::Plan::kGuard, scenario.rules.commander);
  while (battle.seconds() < 800.0) {
    commander.update(battle);
    battle.step();
  }
  CHECK(length(battle.ship(kEnemyFrigate).motion.position - battle.ship(kStation).motion.position) <
        60.0);
}

TEST_CASE("ships follow tightly drawn paths without looping back") {
  for (const double spacing : {2.0, 6.0, 20.0}) {
    for (const std::size_t ship : {std::size_t{0}, std::size_t{1}}) {
      CAPTURE(spacing, ship);
      sim::Scenario scenario = scenario_without_scatter();
      for (sim::ShipSetup& setup : scenario.ships) setup.ship_class.batteries.clear();
      sim::Battle battle(scenario, sim::Random(1));
      // A half circle of radius 30, starting beside the ship.
      const sim::Vec2 start = battle.ships()[ship].motion.position;
      sim::SetCourse course{{ship}, {}, {}};
      double path_length = 0.0;
      for (double along = 0.0; along <= 30.0 * std::numbers::pi; along += spacing) {
        const double angle = std::numbers::pi / 2.0 - along / 30.0;
        course.waypoints.push_back(
            start + sim::Vec2{20.0 + 30.0 * std::cos(angle), 30.0 * std::sin(angle) - 30.0});
        path_length += spacing;
      }
      REQUIRE(battle.submit(course) == CommandResult::kAccepted);
      const double fair_time =
          1.6 * (path_length + 30.0) / battle.ships()[ship].ship_class.cruise_speed;
      while (battle.ships()[ship].order.index() != 0 && battle.seconds() < fair_time) battle.step();
      CHECK(battle.ships()[ship].order.index() == 0);
    }
  }
}
