#include "sim/fleet/battle.hpp"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <limits>
#include <vector>

#include "sim/fleet/gunnery.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace {

using sim::CommandResult;
using sim::ShipId;
using sim::ShipStatus;
using sim::Side;

constexpr ShipId kCruiser{0};
constexpr ShipId kFrigate{1};
constexpr ShipId kStation{3};
constexpr ShipId kEnemyCruiser{4};
constexpr ShipId kEnemyFrigate{5};

sim::Scenario station_scenario() { return sim::load_scenario(TPV_DATA_DIR, "supply_station"); }

// Removes the guns, for tests about movement alone.
sim::Scenario unarmed(sim::Scenario scenario) {
  for (sim::ShipSetup& ship : scenario.ships) ship.ship_class.batteries.clear();
  return scenario;
}

void run_seconds(sim::Battle& battle, double seconds) {
  const auto end = battle.seconds() + seconds;
  while (battle.seconds() < end) battle.step();
}

double distance(const sim::Battle& battle, ShipId a, ShipId b) {
  return length(battle.ship(a).motion.position - battle.ship(b).motion.position);
}

// Puts the enemy frigate beside the player cruiser with a matched speed.
sim::Scenario side_by_side(double gap) {
  sim::Scenario scenario = station_scenario();
  scenario.start_scatter = 0.0;
  scenario.ships[kEnemyFrigate.index].motion = scenario.ships[kCruiser.index].motion;
  scenario.ships[kEnemyFrigate.index].motion.position.y += gap;
  return scenario;
}

}  // namespace

TEST_CASE("ships never crash or leave unless ordered to") {
  // Throws random orders at ships and checks every tick, with every stance.
  const sim::Scenario scenario = unarmed(station_scenario());
  bool safe = true;
  for (std::uint64_t seed = 1; seed <= 25; ++seed) {
    sim::Random orders(seed);
    sim::Battle battle(scenario, sim::Random(seed));
    constexpr double kReach = 140.0;  // Corners stay inside the boundary.
    while (battle.seconds() < 1500.0) {
      if (battle.tick() % 400 == 0) {
        for (std::size_t i = 0; i < battle.ships().size(); ++i) {
          const ShipId ship{i};
          const ShipId other{static_cast<std::size_t>(orders.uniform(0.0, 8.0))};
          const auto point = [&] {
            return sim::Vec2{orders.uniform(-kReach, kReach), orders.uniform(-kReach, kReach)};
          };
          battle.submit(sim::SetStance{ship, static_cast<sim::Stance>(orders.uniform(0.0, 3.0))});
          const double kind = orders.uniform(0.0, 5.0);
          if (kind < 1.0) {
            battle.submit(sim::SetCourse{ship, {point(), point(), {0.0, 0.0}}, {}});
          } else if (kind < 2.0) {
            battle.submit(sim::HoldRange{ship, other, orders.uniform(1.0, 200.0)});
          } else if (kind < 3.0) {
            battle.submit(sim::HoldOrbit{ship, orders.uniform(1.0, 200.0)});
          } else if (kind < 4.0) {
            battle.submit(sim::PullBack{ship});
          } else {
            battle.submit(sim::ClearOrder{ship});
          }
        }
      }
      battle.step();
      safe = safe && std::ranges::none_of(battle.ships(), [](const sim::Ship& ship) {
               return ship.status == ShipStatus::kDestroyed || ship.status == ShipStatus::kDeparted;
             });
    }
  }
  CHECK(safe);
}

TEST_CASE("a ship crashes when explicitly ordered to") {
  sim::Battle battle(unarmed(station_scenario()), sim::Random(1));
  REQUIRE(battle.submit(sim::CrashIntoPlanet{kCruiser}) == CommandResult::kAccepted);
  run_seconds(battle, 400.0);
  CHECK(battle.ship(kCruiser).status == ShipStatus::kDestroyed);
  CHECK(battle.submit(sim::HoldOrbit{kCruiser, 30.0}) == CommandResult::kShipNotInAction);
}

TEST_CASE("a course goes around the planet and arrives") {
  sim::Battle battle(unarmed(station_scenario()), sim::Random(1));
  const sim::Vec2 goal{60.0, 5.0};  // Straight through the planet from the start.
  REQUIRE(battle.submit(sim::SetCourse{kCruiser, {goal}, 1.0}) == CommandResult::kAccepted);
  run_seconds(battle, 900.0);
  CHECK(length(battle.ship(kCruiser).motion.position - goal) < 5.0);
  CHECK(battle.ship(kCruiser).heading == Catch::Approx(1.0));
}

TEST_CASE("a ship close to the planet can leave straight outward") {
  sim::Scenario scenario = unarmed(station_scenario());
  scenario.start_scatter = 0.0;
  scenario.ships[kCruiser.index].motion = {{13.0, 0.0}, {0.0, 0.0}};
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::SetCourse{kCruiser, {{300.0, 0.0}}, {}}) == CommandResult::kAccepted);
  run_seconds(battle, 800.0);
  CHECK(battle.ship(kCruiser).status == ShipStatus::kDeparted);
}

TEST_CASE("a settled orbit needs almost no thrust, but hovering does") {
  sim::Scenario scenario = unarmed(station_scenario());
  scenario.start_scatter = 0.0;
  scenario.ships[kCruiser.index].motion = {{20.0, 0.0}, {0.0, 0.3}};
  scenario.ships[kFrigate.index].motion = {{-20.0, 0.0}, {0.0, 0.0}};
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::HoldOrbit{kCruiser, 20.0}) == CommandResult::kAccepted);
  run_seconds(battle, 300.0);
  CHECK(length(battle.ship(kCruiser).motion.position) == Catch::Approx(20.0).epsilon(0.02));
  CHECK(battle.ship(kCruiser).thrust_used < 0.05);
  CHECK(battle.ship(kFrigate).thrust_used > 0.05);
}

TEST_CASE("lower power weakens powered guns but not projectile guns") {
  const sim::Battle battle(side_by_side(15.0), sim::Random(1));
  const sim::Ship& target = battle.ship(kEnemyFrigate);
  const sim::Ship& fresh = battle.ship(kCruiser);
  sim::Ship tired = fresh;
  tired.power = 0.3 * fresh.power;

  const sim::Weapon& railgun = fresh.ship_class.batteries[0].weapon;
  const sim::Weapon& autocannon = fresh.ship_class.batteries[2].weapon;
  REQUIRE(railgun.powered);
  REQUIRE_FALSE(autocannon.powered);
  const auto& gunnery = battle.rules().gunnery;
  CHECK(hit_damage(railgun, tired, target, gunnery) < hit_damage(railgun, fresh, target, gunnery));
  CHECK(hit_damage(autocannon, tired, target, gunnery) ==
        hit_damage(autocannon, fresh, target, gunnery));
  // Shields hold at full strength until the power is gone.
  CHECK(shield_absorption(tired, battle.rules().power) ==
        shield_absorption(fresh, battle.rules().power));
}

TEST_CASE("favoring shields weakens powered guns") {
  const sim::Battle battle(station_scenario(), sim::Random(1));
  sim::Ship shielded = battle.ship(kCruiser);
  shielded.power *= 0.5;
  sim::Ship gunned = shielded;
  shielded.shield_share = 0.8;
  gunned.shield_share = 0.2;
  CHECK(powered_gun_strength(shielded) < powered_gun_strength(gunned));
  CHECK(shield_absorption(shielded, battle.rules().power) >
        shield_absorption(gunned, battle.rules().power));
}

TEST_CASE("the stern is weakest and the bow is strongest") {
  const sim::Battle battle(side_by_side(15.0), sim::Random(1));
  const sim::Weapon& gun = battle.ship(kCruiser).ship_class.batteries[2].weapon;
  sim::Ship target = battle.ship(kEnemyFrigate);
  const auto damage_at = [&](double heading_degrees) {
    target.heading = heading_degrees * 3.14159265 / 180.0;
    return hit_damage(gun, battle.ship(kCruiser), target, battle.rules().gunnery);
  };
  // The shooter is directly below the target.
  CHECK(damage_at(-90.0) < damage_at(0.0));
  CHECK(damage_at(0.0) < damage_at(90.0));
}

TEST_CASE("attackers on two sides cause crossfire, which weakens shields") {
  sim::Scenario scenario = side_by_side(15.0);
  scenario.start_scatter = 0.0;
  scenario.objective.reset();
  sim::ShipSetup attacker = scenario.ships[kCruiser.index];
  sim::ShipSetup target = scenario.ships[kEnemyFrigate.index];
  attacker.ship_class.fighters = 0.0;
  target.ship_class.fighters = 0.0;
  target.ship_class.batteries.clear();
  target.ship_class.hull = 1e6;
  target.ship_class.gauges[sim::Gauge::kCrew] = 1e6;
  sim::ShipSetup opposite = attacker;
  opposite.motion.position = target.motion.position * 2.0 - attacker.motion.position;

  scenario.ships = {attacker, target};
  sim::Battle alone(scenario, sim::Random(1));
  run_seconds(alone, 30.0);
  REQUIRE(alone.ship({1}).under_fire);
  CHECK_FALSE(alone.ship({1}).in_crossfire);

  scenario.ships = {attacker, target, opposite};
  sim::Battle battle(scenario, sim::Random(1));
  run_seconds(battle, 30.0);
  const sim::PowerRules& rules = battle.rules().power;
  sim::Ship caught = battle.ship({1});
  REQUIRE(caught.in_crossfire);
  caught.shields_down = false;
  sim::Ship free = caught;
  free.in_crossfire = false;
  CHECK(shield_absorption(caught, rules) ==
        Catch::Approx(shield_absorption(free, rules) * (1.0 - rules.crossfire_loss)));

  // It ends once one of them has moved off.
  battle.submit(sim::HoldRange{{2}, {1}, 400.0});
  while (battle.ship({1}).in_crossfire && battle.seconds() < 1000.0) battle.step();
  CHECK_FALSE(battle.ship({1}).in_crossfire);
}

TEST_CASE("steady ships shoot better, and ships fighting gravity are easier to hit") {
  const sim::Battle battle(side_by_side(15.0), sim::Random(1));
  const sim::Weapon& gun = battle.ship(kCruiser).ship_class.batteries[2].weapon;
  sim::Ship shooter = battle.ship(kCruiser);
  sim::Ship target = battle.ship(kEnemyFrigate);
  const double steady = hit_chance(gun, shooter, target, battle.rules().gunnery);
  shooter.thrust_used = 1.0;
  CHECK(hit_chance(gun, shooter, target, battle.rules().gunnery) < steady);
  shooter.thrust_used = 0.0;
  target.thrust_used = 1.0;
  CHECK(hit_chance(gun, shooter, target, battle.rules().gunnery) > steady);
}

TEST_CASE("a ship can orbit a distant moon and leave by the nearest way out") {
  sim::Scenario scenario = unarmed(station_scenario());
  scenario.start_scatter = 0.0;
  const sim::Vec2 moon = scenario.bodies[1].position;
  scenario.ships[kCruiser.index].motion = {{moon.x + 15.0, moon.y}, {}};
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::HoldOrbit{kCruiser, 12.0}) == CommandResult::kAccepted);
  run_seconds(battle, 600.0);
  CHECK(length(battle.ship(kCruiser).motion.position - moon) == Catch::Approx(12.0).epsilon(0.05));

  const sim::Vec2 exit = battle.nearest_exit(battle.ship(kCruiser).motion.position);
  CHECK(boundary_share(battle.bodies(), exit) > 1.0);
  battle.submit(sim::SetCourse{kCruiser, {exit}, {}});
  run_seconds(battle, 800.0);
  CHECK(battle.ship(kCruiser).status == ShipStatus::kDeparted);
}

TEST_CASE("the planet blocks gunfire") {
  sim::Scenario scenario = station_scenario();
  scenario.start_scatter = 0.0;
  scenario.ships[kCruiser.index].motion = {{-15.0, 0.0}, {}};
  scenario.ships[kEnemyCruiser.index].motion = {{15.0, 0.0}, {}};
  const sim::Battle battle(scenario, sim::Random(1));
  CHECK_FALSE(battle.in_line_of_sight(battle.ship(kCruiser), battle.ship(kEnemyCruiser)));
}

TEST_CASE("shields hold until power runs out, collapse, and return after a rest") {
  // An unarmed cruiser beside a frigate that keeps shooting at it.
  const auto time_to_collapse = [](double shield_share) {
    sim::Scenario scenario = side_by_side(15.0);
    scenario.ships = {scenario.ships[kCruiser.index], scenario.ships[kEnemyFrigate.index]};
    scenario.objective.reset();
    for (sim::ShipSetup& ship : scenario.ships) ship.ship_class.fighters = 0.0;
    scenario.ships[0].ship_class.batteries.clear();
    scenario.ships[0].ship_class.power_capacity = 60.0;
    scenario.ships[0].ship_class.reactor_output = 0.1;
    sim::Battle battle(scenario, sim::Random(1));
    battle.submit(sim::SetShieldShare{kCruiser, shield_share});
    battle.submit(sim::HoldRange{{1}, kCruiser, 15.0});
    const sim::Ship& cruiser = battle.ship(kCruiser);
    while (!cruiser.shields_down && battle.seconds() < 600.0) {
      battle.step();
      CHECK(cruiser.hull_fraction() > 0.9);
    }
    REQUIRE(cruiser.shields_down);
    CHECK(cruiser.under_fire);
    CHECK(cruiser.power == 0.0);
    CHECK(shield_absorption(cruiser, battle.rules().power) == 0.0);
    return battle.seconds();
  };
  CHECK(time_to_collapse(0.9) > time_to_collapse(0.5));

  // Out of the fight, a ship recovers quickly.
  sim::Scenario scenario = side_by_side(15.0);
  scenario.ships = {scenario.ships[kCruiser.index], scenario.ships[kEnemyFrigate.index]};
  scenario.objective.reset();
  scenario.ships[0].ship_class.power_capacity = 60.0;
  scenario.ships[0].ship_class.batteries.clear();
  scenario.ships[1].ship_class.hull = 1e6;
  sim::Battle battle(scenario, sim::Random(1));
  while (!battle.ship(kCruiser).shields_down && battle.seconds() < 600.0) battle.step();
  REQUIRE(battle.ship(kCruiser).shields_down);
  battle.submit(sim::HoldRange{{1}, kCruiser, 400.0});
  battle.submit(sim::HoldRange{kCruiser, {1}, 400.0});
  while (battle.ship(kCruiser).shields_down && battle.ship(kCruiser).active() &&
         battle.seconds() < 1000.0) {
    battle.step();
  }
  CHECK(battle.ship(kCruiser).active());
  CHECK_FALSE(battle.ship(kCruiser).shields_down);
  CHECK(battle.ship(kCruiser).power_fraction() >= battle.rules().power.shield_restart_power);
}

TEST_CASE("invalid commands are rejected and change nothing") {
  sim::Battle battle(station_scenario(), sim::Random(1));
  const auto before = battle.state_hash();
  constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
  CHECK(battle.submit(sim::ClearOrder{{99}}) == CommandResult::kUnknownShip);
  CHECK(battle.submit(sim::ClearOrder{{6}}) == CommandResult::kShipNotInAction);
  CHECK(battle.submit(sim::HoldOrbit{kStation, 20.0}) == CommandResult::kCannotManeuver);
  CHECK(battle.submit(sim::SetCourse{kCruiser, {{kNan, 0.0}}, {}}) == CommandResult::kInvalidValue);
  CHECK(battle.submit(sim::SetCourse{kCruiser, {}, {}}) == CommandResult::kInvalidValue);
  CHECK(battle.submit(sim::SetShieldShare{kCruiser, kNan}) == CommandResult::kInvalidValue);
  CHECK(battle.submit(sim::HoldRange{kCruiser, kCruiser, 5.0}) == CommandResult::kInvalidTarget);
  CHECK(battle.submit(sim::SetTarget{kCruiser, kFrigate}) == CommandResult::kInvalidTarget);
  CHECK(battle.state_hash() == before);
}

TEST_CASE("boarding needs a worn target, a short distance and a matched speed") {
  sim::Scenario scenario = side_by_side(4.0);
  CHECK(sim::Battle(scenario, sim::Random(1)).check_boarding(kCruiser, kEnemyFrigate) ==
        CommandResult::kTargetDefended);
  CHECK(sim::Battle(scenario, sim::Random(1)).check_boarding(kCruiser, kStation) ==
        CommandResult::kOutOfBoardingRange);
  scenario.ships[kEnemyFrigate.index].motion.velocity.x += 0.5;
  CHECK(sim::Battle(scenario, sim::Random(1)).check_boarding(kCruiser, kEnemyFrigate) ==
        CommandResult::kTooFastToBoard);
}

TEST_CASE("measured boarding results match the displayed odds") {
  // Unarmed, so the only chance involved is the boarding itself.
  sim::Scenario scenario = unarmed(side_by_side(4.0));
  scenario.rules.boarding.max_target_power = 1.0;
  constexpr int kBoardings = 2000;
  int won = 0;
  double odds = 0.0;
  scenario.rules.boarding.duration_seconds = 1.0;
  for (int i = 0; i < kBoardings; ++i) {
    sim::Battle battle(scenario, sim::Random(static_cast<std::uint64_t>(i)));
    odds = boarding_odds(battle.ship(kEnemyFrigate), battle.rules());
    REQUIRE(battle.submit(sim::SendBoardingParty{kCruiser, kEnemyFrigate}) ==
            CommandResult::kAccepted);
    run_seconds(battle, 2.0);
    if (battle.ship(kEnemyFrigate).status == ShipStatus::kSeized) ++won;
  }
  CHECK(std::abs(static_cast<double>(won) / kBoardings - odds) < 0.04);
}

TEST_CASE("a party is lost if its ship moves away") {
  sim::Scenario scenario = unarmed(side_by_side(4.0));
  scenario.rules.boarding.max_target_power = 1.0;
  scenario.rules.boarding.base_odds = 1.0;
  scenario.rules.boarding.max_odds = 1.0;
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::SendBoardingParty{kCruiser, kEnemyFrigate}) ==
          CommandResult::kAccepted);
  battle.submit(sim::SetCourse{kCruiser, {{-100.0, -90.0}}, {}});
  run_seconds(battle, 120.0);
  CHECK(distance(battle, kCruiser, kEnemyFrigate) > battle.rules().boarding.leash);
  CHECK(battle.ship(kEnemyFrigate).status == ShipStatus::kActive);
  CHECK(battle.boarding_parties().empty());
}

TEST_CASE("the score runs from -100 to 100 and starts below zero") {
  // Leaving at once without a fight keeps every ship but concedes the objective.
  const sim::Battle untouched(station_scenario(), sim::Random(1));
  CHECK(untouched.score() == Catch::Approx(-50.0));

  // Seizing everything on one side is the best or worst result there is. Boarding is made certain
  // and instant, and every ship starts beside its target.
  const auto seize_all = [](Side winner) {
    sim::Scenario scenario = unarmed(station_scenario());
    scenario.start_scatter = 0.0;
    auto& boarding = scenario.rules.boarding;
    boarding.max_target_power = boarding.base_odds = boarding.min_odds = boarding.max_odds = 1.0;
    boarding.range = boarding.leash = boarding.max_relative_speed = 1000.0;
    boarding.duration_seconds = 0.01;
    boarding.max_active_parties = 10;
    for (sim::ShipSetup& ship : scenario.ships) ship.ship_class.boarding_craft = 10;
    scenario.objective->hold_seconds = 0.01;
    scenario.objective->hold_radius = 1000.0;
    sim::Battle battle(scenario, sim::Random(1));
    const ShipId from = winner == Side::kPlayer ? kCruiser : kEnemyCruiser;
    for (std::size_t i = 0; i < battle.ships().size(); ++i) {
      if (battle.ships()[i].side != winner) battle.submit(sim::SendBoardingParty{from, {i}});
    }
    battle.step();
    return battle.score();
  };
  CHECK(seize_all(Side::kPlayer) == Catch::Approx(100.0));
  CHECK(seize_all(Side::kEnemy) == Catch::Approx(-100.0));
}

TEST_CASE("a prize crew saves a falling ship only with working engines and enough time") {
  // A frigate without guns is shot helpless near the planet, starts to fall and is then boarded.
  const auto fate = [](double heading, double board_below) {
    sim::Scenario scenario = side_by_side(0.0);
    scenario.objective.reset();
    sim::ShipSetup cruiser = scenario.ships[kCruiser.index];
    sim::ShipSetup frigate = scenario.ships[kEnemyFrigate.index];
    cruiser.motion = {{60.0, 0.0}, {}};
    cruiser.ship_class.fighters = 0.0;
    frigate.motion = {{40.0, 0.0}, {}};
    frigate.heading = heading;
    frigate.ship_class.turn_rate = 0.0;
    frigate.ship_class.fighters = 0.0;
    frigate.ship_class.batteries.clear();
    scenario.ships = {cruiser, frigate};
    auto& boarding = scenario.rules.boarding;
    boarding.range = boarding.leash = boarding.max_relative_speed = 1000.0;
    boarding.base_odds = boarding.min_odds = boarding.max_odds = 1.0;
    boarding.duration_seconds = 1.0;
    sim::Battle battle(scenario, sim::Random(1));
    constexpr ShipId kPrize{1};
    while (battle.ship(kPrize).active() && battle.seconds() < 600.0) battle.step();
    REQUIRE(battle.ship(kPrize).status == ShipStatus::kDisabled);
    while (length(battle.ship(kPrize).motion.position) > board_below) battle.step();
    REQUIRE(battle.submit(sim::SendBoardingParty{kCruiser, kPrize}) == CommandResult::kAccepted);
    run_seconds(battle, 2.0);
    REQUIRE(battle.ship(kPrize).status == ShipStatus::kSeized);
    run_seconds(battle, 1000.0);
    return battle.ship(kPrize).status;
  };
  constexpr double kBowToCruiser = 0.0;
  constexpr double kSternToCruiser = 3.14159;
  CHECK(fate(kBowToCruiser, 35.0) == ShipStatus::kSeized);
  CHECK(fate(kSternToCruiser, 35.0) == ShipStatus::kDestroyed);  // The engines are gone.
  CHECK(fate(kBowToCruiser, 14.0) == ShipStatus::kDestroyed);    // Too late to pull up.
}

TEST_CASE("a station taken at the cost of the whole fleet counts by how weak the enemy is") {
  // Seizes the station and the given enemies, then crashes every player ship.
  const auto score_after_seizing = [](const std::vector<ShipId>& enemies, double hold_seconds) {
    sim::Scenario scenario = unarmed(station_scenario());
    for (sim::ShipSetup& ship : scenario.ships) {
      ship.ship_class.fighters = 0.0;
      if (ship.arrives_at_seconds > 0.0) ship.arrives_at_seconds = 1e6;
    }
    auto& boarding = scenario.rules.boarding;
    boarding.max_target_power = boarding.base_odds = boarding.min_odds = boarding.max_odds = 1.0;
    boarding.range = boarding.leash = boarding.max_relative_speed = 1000.0;
    boarding.duration_seconds = 0.01;
    boarding.max_active_parties = 10;
    scenario.ships[kCruiser.index].ship_class.boarding_craft = 10;
    // The cruiser waits at the station, out of reach of the guards, so that it can hold it.
    scenario.ships[kCruiser.index].motion = scenario.ships[kStation.index].motion;
    scenario.ships[kCruiser.index].motion.position.x += 5.0;
    scenario.ships[kEnemyCruiser.index].motion.position = {120.0, 0.0};
    scenario.ships[kEnemyFrigate.index].motion.position = {120.0, 20.0};
    scenario.start_scatter = 0.0;
    scenario.objective->hold_radius = 20.0;
    scenario.objective->hold_seconds = hold_seconds;
    sim::Battle battle(scenario, sim::Random(1));
    const double all = battle.points(kEnemyCruiser) + battle.points(kEnemyFrigate);
    double seized = 0.0;
    for (const ShipId enemy : enemies) seized += battle.points(enemy) / all;
    battle.submit(sim::SendBoardingParty{kCruiser, kStation});
    for (const ShipId enemy : enemies) battle.submit(sim::SendBoardingParty{kCruiser, enemy});
    run_seconds(battle, 1.0);
    // The fleet is still there to hold the station.
    CHECK(battle.objective_met() == (hold_seconds < 1.0));
    for (std::size_t i = 0; i < 3; ++i) battle.submit(sim::CrashIntoPlanet{{i}});
    while (!battle.finished() && battle.seconds() < 2000.0) battle.step();
    REQUIRE(battle.fleet_lost());
    CHECK_FALSE(battle.objective_met());
    CHECK(battle.held_without_survivors() == (hold_seconds < 1.0));
    // The objective, from -50 to 50, plus the ships lost: every player ship was destroyed.
    const double objective = hold_seconds < 1.0 ? 100.0 * seized - 50.0 : -50.0;
    CHECK(battle.score() == Catch::Approx(objective + 50.0 * seized - 25.0));
    return battle.score();
  };
  CHECK(score_after_seizing({}, 0.5) == Catch::Approx(-75.0));
  CHECK(score_after_seizing({kEnemyFrigate}, 0.5) < 0.0);
  CHECK(score_after_seizing({kEnemyCruiser}, 0.5) > 0.0);
  CHECK(score_after_seizing({kEnemyCruiser, kEnemyFrigate}, 0.5) == Catch::Approx(75.0));
  // A station that was never held long enough counts for nothing.
  CHECK(score_after_seizing({kEnemyCruiser, kEnemyFrigate}, 1e6) == Catch::Approx(-25.0));
}

TEST_CASE("predicted paths match the course actually flown") {
  sim::Battle battle(unarmed(station_scenario()), sim::Random(1));
  REQUIRE(battle.submit(sim::HoldOrbit{kFrigate, 40.0}) == CommandResult::kAccepted);
  const auto before = battle.state_hash();
  const auto path = battle.predict_paths(200.0, 10.0)[kFrigate.index];
  CHECK(battle.state_hash() == before);
  REQUIRE(path.size() == 21);
  run_seconds(battle, 200.0);
  CHECK(length(path.back() - battle.ship(kFrigate).motion.position) < 1.0);
}

TEST_CASE("automated battles take 15 to 20 minutes, and never much longer") {
  const sim::Scenario scenario = station_scenario();
  constexpr int kBattles = 60;
  double longest = 0.0;
  double total = 0.0;
  int departed_enemies = 0;
  for (std::uint64_t seed = 1; seed <= kBattles; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(seed));
    while (!runner.finished()) runner.step();
    longest = std::max(longest, runner.battle().seconds());
    total += runner.battle().seconds();
    for (const sim::Ship& ship : runner.battle().ships()) {
      if (ship.side == Side::kEnemy && ship.status == ShipStatus::kDeparted) ++departed_enemies;
    }
  }
  CHECK(total / kBattles >= 900.0);
  CHECK(total / kBattles <= 1200.0);
  CHECK(longest <= 1500.0);
  CHECK(departed_enemies == 0);
}
