// Ships that go from one battle into the next.

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <vector>

#include "sim/fleet/battle_result.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace {

using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using sim::Gauge;
using sim::ShipStatus;
using sim::Side;

sim::BattleTemplate meeting() {
  const std::filesystem::path data = TPV_DATA_DIR;
  return sim::load_battle_template(data / "campaign/battles/meeting.json", data);
}

sim::ShipClass find_class(const std::string& id) {
  const auto classes = sim::load_ship_classes(TPV_DATA_DIR);
  return *std::ranges::find(classes, id, &sim::ShipClass::id);
}

sim::FleetShip fresh(const std::string& name, const std::string& id) {
  const sim::ShipClass ship_class = find_class(id);
  return {name, ship_class, sim::new_condition(ship_class)};
}

void check_same(const sim::ShipCondition& a, const sim::ShipCondition& b) {
  CHECK(a.hull == b.hull);
  CHECK(a.gauges.values == b.gauges.values);
  CHECK(a.population == b.population);
  CHECK(a.fighters == b.fighters);
  CHECK(a.boarding_craft == b.boarding_craft);
}

}  // namespace

TEST_CASE("ships start a battle exactly as they left the last one") {
  const auto battle = meeting();
  const std::vector player{fresh("Kind Regards", "heavy_cruiser"),
                           fresh("Mild Concern", "light_frigate")};
  const std::vector enemy{fresh("Second Notice", "light_frigate")};
  sim::ScenarioRunner runner(sim::build_scenario(battle, player, enemy, {}), sim::Random(3));
  while (!runner.finished()) runner.step();
  const sim::BattleResult result = sim::battle_result(runner.battle());

  std::vector<sim::FleetShip> survivors;
  std::vector<sim::ShipCondition> expected;
  for (const sim::ShipResult& ship : result.ships) {
    if (ship.side != Side::kPlayer || !ship.can_sail) continue;
    survivors.push_back({ship.name, find_class(ship.ship_class), ship.condition});
    expected.push_back(ship.condition);
  }
  REQUIRE_FALSE(survivors.empty());
  // The battle must have left a mark, or this would prove nothing.
  CHECK(std::ranges::any_of(survivors, [](const sim::FleetShip& ship) {
    return ship.condition.hull < ship.ship_class.hull;
  }));

  const sim::Battle next(sim::build_scenario(battle, survivors, enemy, {}), sim::Random(4));
  const sim::BattleResult start = sim::battle_result(next);
  for (std::size_t i = 0; i < survivors.size(); ++i) {
    check_same(start.ships[i].condition, expected[i]);
  }
}

TEST_CASE("an undamaged condition changes nothing") {
  const std::vector player{fresh("Kind Regards", "heavy_cruiser")};
  const std::vector enemy{fresh("Second Notice", "light_frigate")};
  const sim::Scenario with = sim::build_scenario(meeting(), player, enemy, {});
  sim::Scenario without = with;
  for (sim::ShipSetup& ship : without.ships) ship.condition.reset();
  CHECK(sim::Battle(with, sim::Random(1)).state_hash() ==
        sim::Battle(without, sim::Random(1)).state_hash());
}

TEST_CASE("damage from an earlier battle does not count as lost in this one") {
  std::vector player{fresh("Kind Regards", "heavy_cruiser")};
  std::vector enemy{fresh("Second Notice", "light_frigate")};
  player[0].condition.hull *= 0.4;
  enemy[0].condition.hull *= 0.4;
  enemy[0].condition.gauges[Gauge::kGuns] *= 0.3;
  const sim::Battle battle(sim::build_scenario(meeting(), player, enemy, {}), sim::Random(1));
  CHECK(battle.points_lost(Side::kPlayer) == 0.0);
  CHECK(battle.points_lost(Side::kEnemy) == 0.0);
}

TEST_CASE("machinery too worn to restart does not work when a battle begins") {
  std::vector player{fresh("Kind Regards", "heavy_cruiser")};
  const std::vector enemy{fresh("Second Notice", "light_frigate")};
  auto& gauges = player[0].condition.gauges;
  gauges[Gauge::kGuns] *= 0.05;
  gauges[Gauge::kReactor] *= 0.5;
  const sim::Battle battle(sim::build_scenario(meeting(), player, enemy, {}), sim::Random(1));
  CHECK(battle.ship({0}).failed[Gauge::kGuns]);
  CHECK_FALSE(battle.ship({0}).failed[Gauge::kReactor]);
}

TEST_CASE("fleets that cannot fight a battle are refused") {
  const auto battle = meeting();
  const std::vector one{fresh("Second Notice", "light_frigate")};
  std::vector<sim::FleetShip> many;
  for (std::size_t i = 0; i <= battle.player_places.size(); ++i) {
    many.push_back(fresh("Ship " + std::to_string(i), "light_frigate"));
  }
  CHECK_THROWS_WITH(sim::build_scenario(battle, many, one, {}),
                    ContainsSubstring("too few places"));
  many.pop_back();
  CHECK_NOTHROW(sim::build_scenario(battle, many, one, {}));
  CHECK_THROWS_WITH(sim::build_scenario(battle, {}, one, {}), ContainsSubstring("needs a ship"));
  CHECK_THROWS_WITH(sim::build_scenario(battle, one, one, {}), ContainsSubstring("duplicate"));
  many[0].condition.hull = 0.0;
  CHECK_THROWS_WITH(sim::build_scenario(battle, many, one, {}), ContainsSubstring("no state"));
}

TEST_CASE("the stronger side after a battle holds the field") {
  const std::vector strong{fresh("Kind Regards", "heavy_cruiser"),
                           fresh("Mild Concern", "light_frigate")};
  const std::vector weak{fresh("Second Notice", "light_frigate")};
  int decided = 0;
  for (const bool player_strong : {true, false}) {
    sim::ScenarioRunner runner(sim::build_scenario(meeting(), player_strong ? strong : weak,
                                                   player_strong ? weak : strong, {}),
                               sim::Random(5));
    while (!runner.finished()) runner.step();
    const auto result = sim::battle_result(runner.battle());
    REQUIRE(result.holds_field);
    CHECK((*result.holds_field == Side::kPlayer) == player_strong);
    ++decided;
  }
  CHECK(decided == 2);
}

TEST_CASE("a result says what became of each ship") {
  const std::vector player{fresh("Kind Regards", "heavy_cruiser")};
  const std::vector enemy{fresh("Second Notice", "light_frigate")};
  sim::Battle battle(sim::build_scenario(meeting(), player, enemy, {}), sim::Random(1));
  battle.submit(sim::LaunchFighters{{0}, {1}, 0.5});
  battle.submit(sim::Surrender{{1}});
  battle.step();
  const auto result = sim::battle_result(battle);
  CHECK(result.ships[0].can_sail);
  // The swarm counts as aboard, because it will land.
  CHECK(result.ships[0].condition.fighters == Approx(player[0].ship_class.fighters));
  CHECK(result.ships[1].status == ShipStatus::kSurrendered);
  CHECK_FALSE(result.ships[1].can_sail);
}
