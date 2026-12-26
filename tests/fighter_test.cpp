#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <utility>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/gunnery.hpp"

namespace {

using sim::CommandResult;
using sim::ShipId;
using sim::ShipStatus;

constexpr ShipId kAttacker{0};
constexpr ShipId kDefender{1};

// Two cruisers that hold still 40 apart in empty space, without guns.
sim::Scenario duel() {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  const sim::ShipClass cruiser = scenario.ships[0].ship_class;
  scenario.ships = {{"Attacker", sim::Side::kPlayer, cruiser, {{-150.0, 0.0}, {}}, 0.0, 0.0},
                    {"Defender", sim::Side::kEnemy, cruiser, {{-150.0, 40.0}, {}}, 0.0, 0.0}};
  for (sim::ShipSetup& ship : scenario.ships) {
    ship.ship_class.batteries.clear();
    ship.ship_class.anti_aircraft = 0.0;
  }
  scenario.objective.reset();
  scenario.start_scatter = 0.0;
  return scenario;
}

void run_seconds(sim::Battle& battle, double seconds) {
  const double end = battle.seconds() + seconds;
  while (battle.seconds() < end) battle.step();
}

struct Strike {
  double hull_lost = 0.0;
  double fighters_lost = 0.0;
};

// Sends a strike and measures it once every fighter is home or lost.
Strike strike(const sim::Scenario& scenario, double share, double defender_aboard = 1.0) {
  sim::Battle battle(scenario, sim::Random(1));
  const double before = battle.ship(kAttacker).fighters;
  if (defender_aboard < 1.0) {
    // The defender's fighters leave on a guard mission for a ship far away.
    battle.submit(sim::LaunchFighters{kDefender, ShipId{2}, 1.0 - defender_aboard});
  }
  battle.submit(sim::LaunchFighters{kAttacker, kDefender, share});
  run_seconds(battle, 450.0);
  return {scenario.ships[1].ship_class.hull - battle.ship(kDefender).hull,
          before - battle.ship(kAttacker).fighters};
}

}  // namespace

TEST_CASE("launching takes fighters from the ship and landing returns them") {
  sim::Scenario scenario = duel();
  scenario.ships[1].ship_class.fighters = 0.0;
  sim::Battle battle(scenario, sim::Random(1));
  const double full = battle.ship(kAttacker).fighters;
  REQUIRE(battle.submit(sim::LaunchFighters{kAttacker, kDefender, 0.25}) ==
          CommandResult::kAccepted);
  CHECK(battle.ship(kAttacker).fighters == Catch::Approx(0.75 * full));
  run_seconds(battle, 60.0);
  CHECK(battle.ship(kDefender).hull < battle.ship(kDefender).ship_class.hull);
  REQUIRE(battle.submit(sim::RecallFighters{kAttacker}) == CommandResult::kAccepted);
  run_seconds(battle, 60.0);
  CHECK(battle.swarms().empty());
  CHECK(battle.ship(kAttacker).fighters == Catch::Approx(full));
}

TEST_CASE("fighters that just landed must rearm") {
  sim::Battle battle(duel(), sim::Random(1));
  battle.submit(sim::LaunchFighters{kAttacker, kAttacker, 0.5});
  battle.step();
  battle.submit(sim::RecallFighters{kAttacker});
  run_seconds(battle, 2.0);
  REQUIRE(battle.swarms().empty());
  CHECK(battle.submit(sim::LaunchFighters{kAttacker, kDefender, 0.5}) ==
        CommandResult::kFightersRearming);
}

TEST_CASE("anti-aircraft batteries shoot fighters down") {
  sim::Scenario unarmed = duel();
  unarmed.ships[1].ship_class.fighters = 0.0;
  sim::Scenario armed = unarmed;
  armed.ships[1].ship_class.anti_aircraft = 0.12;
  CHECK(strike(unarmed, 1.0).fighters_lost == Catch::Approx(0.0));
  CHECK(strike(armed, 1.0).fighters_lost > 10.0);
}

TEST_CASE("sending fighters away leaves a ship weakly protected") {
  sim::Scenario scenario = duel();
  sim::ShipSetup distant = scenario.ships[1];
  distant.name = "Distant";
  distant.motion.position = {0.0, 150.0};
  scenario.ships.push_back(distant);
  const Strike guarded = strike(scenario, 1.0);
  const Strike exposed = strike(scenario, 1.0, 0.2);
  CHECK(exposed.hull_lost > guarded.hull_lost);
  CHECK(exposed.fighters_lost < guarded.fighters_lost);

  sim::Battle battle(scenario, sim::Random(1));
  const double before = air_defense(battle.ship(kDefender), battle.rules().fighters);
  const double odds = boarding_odds(battle.ship(kDefender), battle.rules());
  battle.submit(sim::LaunchFighters{kDefender, kDefender, 1.0});
  CHECK(air_defense(battle.ship(kDefender), battle.rules().fighters) < before);
  CHECK(boarding_odds(battle.ship(kDefender), battle.rules()) > odds);
}

TEST_CASE("one large swarm does more than twice the damage of one half its size") {
  sim::Scenario scenario = duel();
  scenario.ships[1].ship_class.anti_aircraft = 0.12;
  scenario.rules.power.max_absorption = 0.0;  // Shields would blur the comparison.
  scenario.ships[1].ship_class.hull = 1e6;
  CHECK(strike(scenario, 1.0).hull_lost > 2.0 * strike(scenario, 0.5).hull_lost);
}

TEST_CASE("launching fighters to guard a ship blunts an attack") {
  const auto hull_after = [](bool guard) {
    sim::Battle battle(duel(), sim::Random(1));
    if (guard) battle.submit(sim::LaunchFighters{kDefender, kDefender, 1.0});
    battle.submit(sim::LaunchFighters{kAttacker, kDefender, 1.0});
    run_seconds(battle, 400.0);
    return battle.ship(kDefender).hull;
  };
  CHECK(hull_after(true) > hull_after(false));
}

TEST_CASE("fighters without a ship to return to are lost") {
  sim::Battle battle(duel(), sim::Random(1));
  battle.submit(sim::LaunchFighters{kAttacker, kAttacker, 0.5});
  battle.submit(sim::CrashIntoPlanet{kAttacker});
  run_seconds(battle, 400.0);
  REQUIRE(battle.ship(kAttacker).status == ShipStatus::kDestroyed);
  CHECK(battle.swarms().empty());
}

TEST_CASE("invalid fighter orders are rejected") {
  sim::Battle battle(duel(), sim::Random(1));
  const auto before = battle.state_hash();
  CHECK(battle.submit(sim::LaunchFighters{kAttacker, {9}, 1.0}) == CommandResult::kInvalidTarget);
  CHECK(battle.submit(sim::LaunchFighters{kAttacker, kDefender, 0.0}) ==
        CommandResult::kInvalidValue);
  CHECK(battle.submit(sim::RecallFighters{kAttacker}) == CommandResult::kNoFighters);
  CHECK(battle.state_hash() == before);
}
