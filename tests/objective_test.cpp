// What counts as meeting each type of objective, and what ships are worth.

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <string>

#include "sim/fleet/points.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace {

using sim::ObjectiveKind;
using sim::ObjectiveStatus;
using sim::ShipId;
using sim::ShipStatus;
using sim::Side;

constexpr ShipId kCruiser{0};
constexpr ShipId kStation{3};

// A player cruiser and frigate near a helpless enemy station, and an enemy frigate far away.
// Stations are unarmed and nobody moves unless ordered.
sim::Scenario quiet_scenario(ObjectiveKind kind) {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  scenario.start_scatter = 0.0;
  scenario.ships.resize(6);
  for (sim::ShipSetup& ship : scenario.ships) ship.ship_class.batteries.clear();
  scenario.ships[0].motion = {{-120.0, 0.0}, {}};
  scenario.ships[1].motion = {{-120.0, 20.0}, {}};
  scenario.ships[2].motion = {{-120.0, -20.0}, {}};
  scenario.ships[3].motion = {{-100.0, 0.0}, {}};
  scenario.ships[4].motion = {{100.0, 0.0}, {}};
  scenario.ships[5].motion = {{100.0, 20.0}, {}};
  scenario.objective->kind = kind;
  scenario.objective->hold_seconds = 10.0;
  scenario.objective->hold_radius = 60.0;
  return scenario;
}

// Gives the cruiser a gun that disables, or with more damage destroys, whatever it targets.
void arm(sim::Scenario& scenario, std::size_t shooter, double damage) {
  sim::Weapon gun;
  gun.damage = damage;
  gun.range = 500.0;
  gun.accuracy = 1.0;
  gun.reload_seconds = 1.0;
  scenario.ships[shooter].ship_class.batteries = {{gun, sim::Arc::kAll, 20}};
  scenario.rules.gunnery.range_accuracy_loss = 0.0;
  scenario.rules.gunnery.evasion = 0.0;
}

void run_seconds(sim::Battle& battle, double seconds) {
  const double end = battle.seconds() + seconds;
  while (battle.seconds() < end) battle.step();
}

// Fires until the target has the status, then stops.
void fire_until(sim::Battle& battle, ShipId shooter, ShipId target, ShipStatus status) {
  battle.submit(sim::SetTarget{shooter, target});
  while (battle.ship(target).status != status && battle.seconds() < 400.0) {
    battle.step();
    if (battle.ship(target).status == ShipStatus::kDisabled && status != ShipStatus::kDisabled) {
      battle.submit(sim::SetTarget{shooter, target});  // Crews stop at a disabled ship.
    }
  }
  REQUIRE(battle.ship(target).status == status);
}

}  // namespace

TEST_CASE("a target to take must be held, and an enemy nearby stops the clock") {
  sim::Scenario scenario = quiet_scenario(ObjectiveKind::kTake);
  arm(scenario, 0, 20.0);
  const bool contested = GENERATE_COPY(false, true);
  if (contested) scenario.ships[4].motion.position = {-80.0, 10.0};
  scenario.ships[4].ship_class.hull = 1e9;
  sim::Battle battle(scenario, sim::Random(1));
  fire_until(battle, kCruiser, kStation, ShipStatus::kDisabled);
  CHECK(battle.objective_status() == ObjectiveStatus::kPending);
  CHECK(battle.hold_contested() == contested);
  run_seconds(battle, 11.0);
  CHECK(battle.objective_met() != contested);
}

TEST_CASE("nothing is held while no ship is near") {
  sim::Scenario scenario = quiet_scenario(ObjectiveKind::kTake);
  arm(scenario, 0, 20.0);
  scenario.objective->hold_radius = 5.0;
  sim::Battle battle(scenario, sim::Random(1));
  fire_until(battle, kCruiser, kStation, ShipStatus::kDisabled);
  run_seconds(battle, 30.0);
  CHECK(battle.held_seconds() == 0.0);
}

TEST_CASE("a held target is lost again if no ship survives, but a destroyed one stays destroyed") {
  for (const ObjectiveKind kind : {ObjectiveKind::kTake, ObjectiveKind::kDestroy}) {
    CAPTURE(static_cast<int>(kind));
    const bool take = kind == ObjectiveKind::kTake;
    sim::Scenario scenario = quiet_scenario(kind);
    arm(scenario, 0, 20.0);
    sim::Battle battle(scenario, sim::Random(1));
    fire_until(battle, kCruiser, kStation, take ? ShipStatus::kDisabled : ShipStatus::kDestroyed);
    run_seconds(battle, 11.0);
    REQUIRE(battle.objective_met());
    for (std::size_t i = 0; i < 3; ++i) battle.submit(sim::CrashIntoPlanet{{i}});
    run_seconds(battle, 1500.0);
    REQUIRE(battle.finished());
    CHECK(battle.objective_status() == (take ? ObjectiveStatus::kFailed : ObjectiveStatus::kMet));
    CHECK((battle.score() > 0.0) != take);
  }
}

TEST_CASE("disabling a target is not enough to destroy it") {
  sim::Scenario scenario = quiet_scenario(ObjectiveKind::kDestroy);
  arm(scenario, 0, 5.0);
  sim::Battle battle(scenario, sim::Random(1));
  fire_until(battle, kCruiser, kStation, ShipStatus::kDisabled);
  CHECK_FALSE(battle.objective_met());
}

TEST_CASE("a target to take is lost if it is destroyed") {
  sim::Scenario scenario = quiet_scenario(ObjectiveKind::kTake);
  arm(scenario, 0, 20.0);
  sim::Battle battle(scenario, sim::Random(1));
  fire_until(battle, kCruiser, kStation, ShipStatus::kDestroyed);
  CHECK(battle.objective_status() == ObjectiveStatus::kFailed);
}

TEST_CASE("a protected target must work until the time is up") {
  sim::Scenario scenario = quiet_scenario(ObjectiveKind::kProtect);
  scenario.ships[kStation.index].side = Side::kPlayer;
  scenario.objective->until_seconds = 20.0;
  arm(scenario, 4, 20.0);
  scenario.ships[4].motion.position = {-90.0, 40.0};
  const bool attacked = GENERATE(false, true);
  if (!attacked) scenario.ships[4].ship_class.batteries.clear();
  sim::Battle battle(scenario, sim::Random(1));
  battle.submit(sim::SetTarget{{4}, kStation});
  run_seconds(battle, 10.0);
  CHECK(battle.objective_status() ==
        (attacked ? ObjectiveStatus::kFailed : ObjectiveStatus::kPending));
  run_seconds(battle, 11.0);
  CHECK(battle.objective_status() == (attacked ? ObjectiveStatus::kFailed : ObjectiveStatus::kMet));
  if (attacked) return;
  // The station cannot leave, so it must not keep the battle going.
  CHECK_FALSE(battle.finished());
  for (std::size_t i = 0; i < 3; ++i) battle.submit(sim::CrashIntoPlanet{{i}});
  run_seconds(battle, 1500.0);
  CHECK(battle.finished());
}

TEST_CASE("defeating the enemy needs every ship, wounding it only a share of its points") {
  for (const ObjectiveKind kind : {ObjectiveKind::kDefeat, ObjectiveKind::kWound}) {
    CAPTURE(static_cast<int>(kind));
    sim::Scenario scenario = quiet_scenario(kind);
    scenario.objective->target.reset();
    scenario.objective->share = 0.4;
    // Close enough to see past the planet.
    scenario.ships[4].motion.position = {-90.0, 60.0};
    scenario.ships[5].motion.position = {-90.0, 80.0};
    arm(scenario, 0, 20.0);
    sim::Battle battle(scenario, sim::Random(1));
    fire_until(battle, kCruiser, {4}, ShipStatus::kDisabled);
    CHECK(battle.points_lost(Side::kEnemy) > 0.4);
    CHECK(battle.objective_met() == (kind == ObjectiveKind::kWound));
    fire_until(battle, kCruiser, {5}, ShipStatus::kDisabled);
    fire_until(battle, kCruiser, kStation, ShipStatus::kDisabled);
    CHECK(battle.objective_met());
  }
}

TEST_CASE("a decided battle can be ended, unless the fleet has to withdraw") {
  sim::Scenario scenario = quiet_scenario(ObjectiveKind::kDestroy);
  arm(scenario, 0, 50.0);
  scenario.objective->must_withdraw = GENERATE(false, true);
  sim::Battle battle(scenario, sim::Random(1));
  CHECK(battle.submit(sim::EndBattle{}) == sim::CommandResult::kNotDecided);
  fire_until(battle, kCruiser, kStation, ShipStatus::kDestroyed);
  REQUIRE(battle.objective_status() == ObjectiveStatus::kMet);
  CHECK_FALSE(battle.finished());  // The player may stay for prizes.
  const double score = battle.score();
  if (scenario.objective->must_withdraw) {
    CHECK(battle.submit(sim::EndBattle{}) == sim::CommandResult::kMustWithdraw);
    CHECK_FALSE(battle.finished());
  } else {
    const auto before = battle.state_hash();
    CHECK(battle.submit(sim::EndBattle{}) == sim::CommandResult::kAccepted);
    CHECK(battle.finished());
    CHECK(battle.score() == score);
    CHECK(battle.state_hash() != before);
  }
}

TEST_CASE("every quality of a ship adds points") {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  const sim::ShipClass base = scenario.ships[0].ship_class;
  const auto better = [&](auto change) {
    sim::ShipClass changed = base;
    change(changed);
    return full_points(changed, scenario.rules.points) > full_points(base, scenario.rules.points);
  };
  CHECK(better([](sim::ShipClass& c) { c.hull *= 1.1; }));
  CHECK(better([](sim::ShipClass& c) { c.shield_rating = 1.0; }));
  CHECK(better([](sim::ShipClass& c) { c.power_capacity *= 1.1; }));
  CHECK(better([](sim::ShipClass& c) { c.batteries[0].guns += 1; }));
  CHECK(better([](sim::ShipClass& c) { c.batteries[0].weapon.range *= 1.1; }));
  CHECK(better([](sim::ShipClass& c) { c.anti_aircraft *= 1.1; }));
  CHECK(better([](sim::ShipClass& c) { c.fighters += 1.0; }));
  CHECK(better([](sim::ShipClass& c) { c.boarding_craft += 1; }));
  CHECK(better([](sim::ShipClass& c) { c.max_acceleration *= 1.1; }));
  CHECK(better([](sim::ShipClass& c) { c.crew *= 1.1; }));
  CHECK(better([](sim::ShipClass& c) { c.defenders *= 1.1; }));
  CHECK(better([](sim::ShipClass& c) { c.population *= 1.1; }));
}

TEST_CASE("points fall with damage and losses, but not when fighters launch") {
  sim::Battle battle(quiet_scenario(ObjectiveKind::kTake), sim::Random(1));
  const sim::Ship fresh = battle.ship(kCruiser);
  const sim::PointsRules& rules = battle.rules().points;
  const double full = full_points(fresh.ship_class, rules);
  CHECK(battle.points(kCruiser) == Catch::Approx(full));
  CHECK(battle.points_lost(Side::kPlayer) == Catch::Approx(0.0).margin(1e-9));
  battle.submit(sim::LaunchFighters{kCruiser, kCruiser, 1.0});
  CHECK(battle.points(kCruiser) == Catch::Approx(full));

  sim::Ship worn = fresh;
  sim::Ship armed = fresh;  // The guns were taken away above.
  armed.ship_class = sim::load_scenario(TPV_DATA_DIR, "supply_station").ships[0].ship_class;
  for (const sim::Gauge gauge :
       {sim::Gauge::kEngines, sim::Gauge::kGuns, sim::Gauge::kCrew, sim::Gauge::kDefenders}) {
    CAPTURE(name(gauge));
    sim::Ship damaged = armed;
    damaged.gauges[gauge] *= 0.5;
    CHECK(current_points(damaged, 0.0, rules) < current_points(armed, 0.0, rules));
  }
  worn.hull *= 0.5;
  CHECK(current_points(worn, 0.0, rules) < full);
  worn.fighters = 0.0;
  CHECK(current_points(worn, 0.0, rules) < full - fresh.fighters * rules.fighter);
  worn.status = ShipStatus::kDisabled;
  CHECK(current_points(worn, 0.0, rules) == 0.0);
}

TEST_CASE("every battle can be won and lost, and ends in time") {
  const std::string name =
      GENERATE("demolition", "house_guests", "scheduling_conflict", "stern_letter");
  CAPTURE(name);
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, name);
  constexpr int kBattles = 60;
  int met = 0;
  double longest = 0.0;
  for (std::uint64_t seed = 1; seed <= kBattles; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(seed));
    while (!runner.finished()) runner.step();
    met += runner.battle().objective_met() ? 1 : 0;
    longest = std::max(longest, runner.battle().seconds());
  }
  CHECK(met > kBattles / 10);
  CHECK(met < kBattles * 95 / 100);
  CHECK(longest <= 1500.0);
}
