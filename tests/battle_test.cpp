#include "sim/fleet/battle.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <limits>

namespace {

sim::Scenario one_ship_scenario() {
  sim::Scenario scenario;
  scenario.tick_seconds = 0.5;
  scenario.ships.push_back({"Test", {"test_class", 2.0}, {{0.0, 0.0}, {1.0, 0.0}}});
  return scenario;
}

sim::Battle make_battle(const sim::Scenario& scenario) {
  sim::Random random(1);
  return sim::Battle(scenario, random);
}

}  // namespace

TEST_CASE("a ship keeps its momentum in open space") {
  sim::Battle battle = make_battle(one_ship_scenario());
  for (int i = 0; i < 10; ++i) battle.step();
  CHECK(battle.ships()[0].motion.position.x == Catch::Approx(5.0));
  CHECK(battle.ships()[0].motion.velocity.x == Catch::Approx(1.0));
}

TEST_CASE("a burn is limited by the engines and stops at the ordered change") {
  sim::Battle battle = make_battle(one_ship_scenario());
  REQUIRE(battle.submit(sim::Burn{{0}, {0.0, 2.5}}) == sim::CommandResult::kAccepted);
  battle.step();
  CHECK(battle.ships()[0].motion.velocity.y == Catch::Approx(1.0));
  for (int i = 0; i < 5; ++i) battle.step();
  CHECK(battle.ships()[0].motion.velocity.y == Catch::Approx(2.5));
  CHECK(battle.ships()[0].motion.velocity.x == Catch::Approx(1.0));
}

TEST_CASE("invalid commands are rejected and change nothing") {
  sim::Battle battle = make_battle(one_ship_scenario());
  const auto before = battle.state_hash();
  constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
  CHECK(battle.submit(sim::Burn{{1}, {1.0, 0.0}}) == sim::CommandResult::kUnknownShip);
  CHECK(battle.submit(sim::Burn{{0}, {kNan, 0.0}}) == sim::CommandResult::kInvalidValue);
  CHECK(battle.state_hash() == before);
}

TEST_CASE("a ship that hits a body is destroyed and takes no more orders") {
  sim::Scenario scenario = one_ship_scenario();
  scenario.bodies.push_back({{5.0, 0.0}, 1.0, 1.0});
  sim::Battle battle = make_battle(scenario);
  for (int i = 0; i < 20; ++i) battle.step();
  CHECK(battle.ships()[0].destroyed);
  CHECK(battle.submit(sim::Burn{{0}, {1.0, 0.0}}) == sim::CommandResult::kShipDestroyed);
}
