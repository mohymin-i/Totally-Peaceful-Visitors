// Pulling a ship back before it is lost, and what the commander learns if it was too late.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <optional>
#include <vector>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/condition.hpp"

namespace {

using sim::CommandResult;
using sim::ShipId;
using sim::Side;

constexpr ShipId kShip{0};

// A cruiser of the player, and enemies at given places around it that cannot be damaged. Far from
// the planet, and without fighters.
sim::Scenario surrounded(const std::vector<sim::Vec2>& enemies) {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  const sim::ShipSetup cruiser = scenario.ships[0];
  scenario.objective.reset();
  scenario.start_scatter = 0.0;
  scenario.ships.clear();
  const auto add = [&](sim::Vec2 position, Side side) {
    sim::ShipSetup ship = cruiser;
    ship.side = side;
    ship.motion = {position, {}};
    ship.ship_class.fighters = 0.0;
    if (side == Side::kEnemy) ship.ship_class.hull = 1e9;
    scenario.ships.push_back(ship);
  };
  add({-110.0, 0.0}, Side::kPlayer);
  for (const sim::Vec2 offset : enemies) {
    add(sim::Vec2{-110.0, 0.0} + offset, Side::kEnemy);
  }
  return scenario;
}

bool happened(const sim::Battle& battle, sim::EventKind kind) {
  return std::ranges::any_of(battle.events(), [&](const sim::Event& event) {
    return event.kind == kind && event.ship == kShip;
  });
}

double reach(const sim::Battle& battle, ShipId id) {
  return battle.ship(id).ship_class.longest_range();
}

// Fights until the ship has lost its shields.
void wear_down(sim::Battle& battle) {
  while (!battle.ship(kShip).shields_down) {
    REQUIRE(battle.ship(kShip).active());
    battle.step();
  }
}

}  // namespace

TEST_CASE("a ship that pulls back gets out of reach, rests, and says so") {
  sim::Battle battle(surrounded({{25.0, 0.0}}), sim::Random(1));
  wear_down(battle);
  REQUIRE(battle.submit(sim::PullBack{kShip}) == CommandResult::kAccepted);
  const double start = battle.seconds();
  while (!happened(battle, sim::EventKind::kRested)) {
    REQUIRE(battle.seconds() < start + 600.0);
    REQUIRE(battle.ship(kShip).active());
    battle.step();
  }
  CHECK(length(battle.ship(kShip).motion.position - battle.ship({1}).motion.position) >
        reach(battle, {1}));
  CHECK(battle.ship(kShip).power_fraction() >= battle.rules().retreat.rested_power);
  CHECK_FALSE(battle.ship(kShip).shields_down);
  CHECK(battle.ship(kShip).order.index() == 0);

  // It stays there, and does not drift back into the fight.
  const double end = battle.seconds() + 120.0;
  while (battle.seconds() < end) {
    battle.step();
    REQUIRE_FALSE(battle.ship(kShip).under_fire);
  }
}

TEST_CASE("a ship between two enemies does not flee from one to the other") {
  sim::Scenario scenario = surrounded({{25.0, 8.0}, {-25.0, 8.0}});
  for (sim::ShipSetup& ship : scenario.ships) {
    for (sim::Battery& battery : ship.ship_class.batteries) battery.weapon.damage = 0.0;
  }
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::PullBack{kShip}) == CommandResult::kAccepted);
  while (battle.ship(kShip).order.index() != 0 && battle.seconds() < 600.0) {
    battle.step();
    for (const ShipId enemy : {ShipId{1}, ShipId{2}}) {
      REQUIRE(length(battle.ship(kShip).motion.position - battle.ship(enemy).motion.position) >
              20.0);
    }
  }
  CHECK(battle.ship(kShip).order.index() == 0);
}

TEST_CASE("only ships with working engines can pull back") {
  sim::Scenario scenario = surrounded({{25.0, 0.0}});
  scenario.ships[0].condition = sim::new_condition(scenario.ships[0].ship_class);
  scenario.ships[0].condition->gauges[sim::Gauge::kEngines] = 0.0;
  sim::Battle adrift(scenario, sim::Random(1));
  CHECK(adrift.submit(sim::PullBack{kShip}) == CommandResult::kEnginesFailed);
  CHECK(adrift.submit(sim::PullBack{{9}}) == CommandResult::kUnknownShip);
  scenario.ships[0].ship_class.max_acceleration = 0.0;
  sim::Battle station(scenario, sim::Random(1));
  CHECK(station.submit(sim::PullBack{kShip}) == CommandResult::kCannotManeuver);
}

TEST_CASE("the warning comes before the shields collapse, and only under fire") {
  sim::Battle battle(surrounded({{25.0, 0.0}}), sim::Random(1));
  const sim::RetreatRules& rules = battle.rules().retreat;
  CHECK_FALSE(sim::needs_rest(battle.ship(kShip), rules));
  std::optional<double> warned;
  while (!battle.ship(kShip).shields_down) {
    battle.step();
    if (!warned && sim::needs_rest(battle.ship(kShip), rules)) warned = battle.seconds();
  }
  REQUIRE(warned);
  // Long enough to read it and to react.
  CHECK(battle.seconds() - *warned > 10.0);
  CHECK(sim::needs_rest(battle.ship(kShip), rules));

  sim::Ship ship = battle.ship(kShip);
  ship.under_fire = false;
  CHECK_FALSE(sim::needs_rest(ship, rules));
  ship.under_fire = true;
  ship.status = sim::ShipStatus::kDisabled;
  CHECK_FALSE(sim::needs_rest(ship, rules));
}

TEST_CASE("a lost ship remembers how long it fought on without shields, and against how many") {
  sim::Battle battle(surrounded({{25.0, 0.0}, {0.0, 25.0}}), sim::Random(1));
  CHECK_FALSE(battle.ship(kShip).loss);
  wear_down(battle);
  const double collapsed = battle.seconds();
  // Without air it is lost too, even while its last crew fights on.
  while (!battle.ship(kShip).loss) battle.step();
  const auto loss = battle.ship(kShip).loss;
  CHECK(std::abs(loss->at_seconds - battle.seconds()) < 1.0);
  CHECK(std::abs(loss->exposed_seconds - (battle.seconds() - collapsed)) < 1.0);
  CHECK(loss->attackers == 2);

  // What happens to the wreck later is another matter.
  while (battle.ship(kShip).active()) battle.step();
  REQUIRE(battle.submit(sim::SetTarget{{1}, kShip}) == CommandResult::kAccepted);
  while (battle.ship(kShip).status != sim::ShipStatus::kDestroyed) battle.step();
  CHECK(battle.ship(kShip).loss->at_seconds == loss->at_seconds);
}

TEST_CASE("time without shields is forgotten once they are back") {
  sim::Battle battle(surrounded({{25.0, 0.0}}), sim::Random(1));
  wear_down(battle);
  for (int i = 0; i < 40; ++i) battle.step();
  CHECK(battle.ship(kShip).exposed_seconds > 0.0);
  REQUIRE(battle.submit(sim::PullBack{kShip}) == CommandResult::kAccepted);
  while (battle.ship(kShip).shields_down) {
    REQUIRE(battle.ship(kShip).active());
    battle.step();
  }
  battle.step();
  CHECK(battle.ship(kShip).exposed_seconds == 0.0);
}
