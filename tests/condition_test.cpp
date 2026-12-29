// What drains each gauge, what happens as it falls and fails, and how it recovers.

#include "sim/fleet/condition.hpp"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/points.hpp"

namespace {

using sim::CommandResult;
using sim::EventKind;
using sim::Gauge;
using sim::HitSide;
using sim::ObjectiveStatus;
using sim::ShipId;
using sim::ShipStatus;
using sim::Side;

constexpr ShipId kShooter{0};
constexpr ShipId kTarget{1};

// A cruiser with guns beside an unarmed one that neither turns nor has shields. Far from the
// planet, and without fighters.
sim::Scenario duel(double target_heading) {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  scenario.objective.reset();
  scenario.start_scatter = 0.0;
  sim::ShipSetup shooter = scenario.ships[0];
  shooter.ship_class.fighters = 0.0;
  shooter.motion = {{-120.0, 0.0}, {}};
  sim::ShipSetup target = shooter;
  target.name = "Target";
  target.side = Side::kEnemy;
  target.motion = {{-120.0, 20.0}, {}};
  target.heading = target_heading;
  target.ship_class.batteries.clear();
  target.ship_class.turn_rate = 0.0;
  target.ship_class.shield_rating = 0.0;
  scenario.ships = {shooter, target};
  return scenario;
}

// The shooter is below the target, so these turn a side of the target toward it.
constexpr double kBowOn = -1.5707963;
constexpr double kFlankOn = 0.0;
constexpr double kSternOn = 1.5707963;

// Makes one gauge fail at the first hit, and spares the others. The guns barely reach the target,
// so that the shooter can stop by moving away a little.
void make_fragile(sim::Scenario& scenario, Gauge gauge) {
  sim::ShipSetup& target = scenario.ships[kTarget.index];
  target.ship_class.hull = 1e9;
  for (const Gauge other : sim::kGauges) target.ship_class.gauges[other] = 1e9;
  target.ship_class.gauges[gauge] = 1.0;
  for (sim::Battery& battery : scenario.ships[kShooter.index].ship_class.batteries) {
    battery.weapon.effects = {};
    battery.weapon.effects[gauge] = 1e9;
    battery.weapon.range = 25.0;
  }
  for (auto& exposure : scenario.rules.condition.exposure) exposure[gauge] = 1.0;
}

template <typename Done>
void run_until(sim::Battle& battle, double limit, Done done) {
  while (!done() && battle.seconds() < limit) battle.step();
}

void run_seconds(sim::Battle& battle, double seconds) {
  const double end = battle.seconds() + seconds;
  run_until(battle, end, [] { return false; });
}

// A battle in which the target has just lost the gauge, and the shooter moves off for good.
sim::Battle after_failure(sim::Scenario scenario, Gauge gauge) {
  make_fragile(scenario, gauge);
  sim::Battle battle(scenario, sim::Random(1));
  run_until(battle, 300.0, [&] { return battle.ship(kTarget).failed[gauge]; });
  REQUIRE(battle.ship(kTarget).failed[gauge]);
  battle.submit(sim::HoldRange{kShooter, kTarget, 400.0});
  return battle;
}

}  // namespace

TEST_CASE("the side that is hit decides what a ship loses") {
  const auto lost = [](double heading, Gauge gauge) {
    double total = 0.0;
    for (std::uint64_t seed = 1; seed <= 10; ++seed) {
      sim::Battle battle(duel(heading), sim::Random(seed));
      run_seconds(battle, 30.0);
      total += 1.0 - battle.ship(kTarget).gauge_fraction(gauge);
    }
    return total;
  };
  CHECK(lost(kSternOn, Gauge::kEngines) > 2.0 * lost(kFlankOn, Gauge::kEngines));
  CHECK(lost(kFlankOn, Gauge::kEngines) > 0.0);
  CHECK(lost(kBowOn, Gauge::kEngines) == 0.0);
  CHECK(lost(kFlankOn, Gauge::kGuns) > lost(kSternOn, Gauge::kGuns));
  CHECK(lost(kFlankOn, Gauge::kAir) > lost(kBowOn, Gauge::kAir));
}

TEST_CASE("each weapon tends to damage something else") {
  const sim::Scenario scenario = duel(kFlankOn);
  const auto& batteries = scenario.ships[0].ship_class.batteries;
  const sim::Weapon& railgun = batteries[0].weapon;
  const sim::Weapon& autocannon = batteries[2].weapon;
  const auto weights = [&](const sim::Weapon& weapon) {
    return hit_weights(weapon.effects, HitSide::kFlank, scenario.rules.condition);
  };
  CHECK(weights(railgun)[Gauge::kReactor] > weights(autocannon)[Gauge::kReactor]);
  CHECK(weights(railgun)[Gauge::kGuns] < weights(autocannon)[Gauge::kGuns]);
}

TEST_CASE("the measured share of each gauge matches its weight") {
  const sim::ConditionRules rules = duel(kFlankOn).rules.condition;
  sim::PerGauge<double> weights;
  weights[Gauge::kGuns] = 2.0 * rules.untouched;
  weights[Gauge::kAir] = rules.untouched;
  constexpr int kHits = 10000;
  sim::Random random(1);
  int guns = 0;
  int air = 0;
  int nothing = 0;
  for (int i = 0; i < kHits; ++i) {
    const auto gauge = struck_gauge(weights, random.uniform(0.0, 1.0), rules);
    REQUIRE(gauge != Gauge::kEngines);
    REQUIRE(gauge != Gauge::kReactor);
    guns += gauge == Gauge::kGuns ? 1 : 0;
    air += gauge == Gauge::kAir ? 1 : 0;
    nothing += gauge ? 0 : 1;
  }
  CHECK(std::abs(guns - kHits / 2) < kHits / 50);
  CHECK(std::abs(air - kHits / 4) < kHits / 50);
  CHECK(std::abs(nothing - kHits / 4) < kHits / 50);
}

TEST_CASE("shields protect gauges as well as the hull") {
  const auto damage = [](double shield_rating) {
    sim::Scenario scenario = duel(kFlankOn);
    scenario.ships[1].ship_class.shield_rating = shield_rating;
    sim::Battle battle(scenario, sim::Random(1));
    run_seconds(battle, 30.0);
    double total = 0.0;
    for (const Gauge gauge : sim::kGauges) {
      total += 1.0 - battle.ship(kTarget).gauge_fraction(gauge);
    }
    return total;
  };
  CHECK(damage(0.95) < 0.2 * damage(0.0));
}

TEST_CASE("fighters wear down engines and guns") {
  sim::Scenario scenario = duel(kBowOn);
  sim::ShipClass& attacker = scenario.ships[0].ship_class;
  attacker.batteries.clear();
  attacker.fighters = 48.0;
  scenario.ships[1].ship_class.anti_aircraft = 0.0;
  sim::Battle battle(scenario, sim::Random(1));
  battle.submit(sim::LaunchFighters{kShooter, kTarget, 1.0});
  run_seconds(battle, 60.0);
  const sim::Ship& target = battle.ship(kTarget);
  CHECK(target.gauge_fraction(Gauge::kEngines) < 1.0);
  CHECK(target.gauge_fraction(Gauge::kGuns) < 1.0);
  CHECK(target.gauge_fraction(Gauge::kReactor) == 1.0);
}

TEST_CASE("worn machinery works less well, but never uselessly") {
  const sim::Scenario scenario = duel(kFlankOn);
  const sim::ConditionRules& rules = scenario.rules.condition;
  const sim::Ship fresh = sim::Battle(scenario, sim::Random(1)).ship(kTarget);
  sim::Ship worn = fresh;
  for (const Gauge gauge : sim::kGauges) worn.gauges[gauge] *= 0.01;
  CHECK(agility_left(worn, rules) < agility_left(fresh, rules));
  CHECK(agility_left(worn, rules) >= rules.weak_agility);
  CHECK(acceleration_left(worn, rules) >= rules.weak_acceleration);
  CHECK(reload_factor(fresh, rules) == 1.0);
  CHECK(reload_factor(worn, rules) > 1.0);
  CHECK(reload_factor(worn, rules) <= 1.0 + rules.reload_penalty);
  CHECK(reactor_output(worn, rules) < reactor_output(fresh, rules));
  CHECK(repair_rate(worn, rules) < repair_rate(fresh, rules));
  CHECK(repair_rate(worn, rules) > 0.0);
}

TEST_CASE("a ship without engines drifts, refuses to maneuver, and still fights") {
  sim::Scenario scenario = duel(kSternOn);
  scenario.rules.condition.repair_seconds = 1e9;
  // Its stern faces the shooter, where no real gun could fire back.
  sim::Battery turret = scenario.ships[0].ship_class.batteries[2];
  turret.arc = sim::Arc::kAll;
  scenario.ships[1].ship_class.batteries = {turret};
  sim::Battle battle = after_failure(scenario, Gauge::kEngines);
  const sim::Ship& target = battle.ship(kTarget);
  CHECK(target.active());
  CHECK_FALSE(target.under_control());
  CHECK(battle.submit(sim::HoldOrbit{kTarget, 30.0}) == CommandResult::kEnginesFailed);
  CHECK(battle.submit(sim::SetTarget{kTarget, kShooter}) == CommandResult::kAccepted);
  const double heading = target.heading;
  bool fired = false;
  for (int i = 0; i < 400; ++i) {
    battle.step();
    fired = fired || std::ranges::any_of(battle.events(), [](const sim::Event& event) {
              return event.kind == EventKind::kSalvo && event.ship == kTarget;
            });
    CHECK(target.thrust_used == 0.0);
  }
  CHECK(target.heading == heading);
  CHECK(fired);
}

TEST_CASE("a ship without engines can fall into the planet, and only its own crew can save it") {
  const auto fate = [](double repair_seconds) {
    sim::Scenario scenario = duel(kSternOn);
    scenario.ships[0].motion.position = {40.0, 0.0};
    scenario.ships[1].motion.position = {40.0, 20.0};
    scenario.rules.condition.repair_seconds = repair_seconds;
    sim::Battle battle = after_failure(scenario, Gauge::kEngines);
    // The predicted path gives the danger away early.
    const auto path = battle.predict_paths(600.0, 1.0)[kTarget.index];
    CHECK(path.size() < 600);
    run_seconds(battle, 1500.0);
    return battle.ship(kTarget).status;
  };
  CHECK(fate(1e9) == ShipStatus::kDestroyed);
  CHECK(fate(600.0) == ShipStatus::kActive);
}

TEST_CASE("worn engines are still enough to stay clear of the planet") {
  sim::Scenario scenario = duel(kFlankOn);
  scenario.ships[0].arrives_at_seconds = 1e9;
  scenario.ships[1].motion = {{20.0, 0.0}, {-0.1, 0.0}};
  scenario.ships[1].ship_class.turn_rate = 0.05;
  scenario.rules.condition.repair_seconds = 1e9;
  // As weak from the start as if its engines had nearly failed.
  sim::ShipClass& ship_class = scenario.ships[1].ship_class;
  ship_class.max_acceleration *= scenario.rules.condition.weak_acceleration;
  ship_class.cruise_speed *= scenario.rules.condition.weak_agility;
  sim::Battle battle(scenario, sim::Random(1));
  battle.submit(sim::HoldOrbit{kTarget, 1.0});  // As low as the crew will go.
  run_seconds(battle, 1500.0);
  CHECK(battle.ship(kTarget).active());
}

TEST_CASE("guns that have failed are silent until repaired") {
  sim::Scenario scenario = duel(kFlankOn);
  scenario.ships[1].ship_class.batteries = scenario.ships[0].ship_class.batteries;
  scenario.ships[0].ship_class.hull = 1e9;
  for (const Gauge gauge : sim::kGauges) scenario.ships[0].ship_class.gauges[gauge] = 1e9;
  make_fragile(scenario, Gauge::kGuns);
  sim::Battle battle(scenario, sim::Random(1));
  run_until(battle, 300.0, [&] { return battle.ship(kTarget).failed[Gauge::kGuns]; });
  int silent_salvos = 0;
  while (battle.seconds() < 300.0) {
    battle.step();
    if (!battle.ship(kTarget).failed[Gauge::kGuns]) continue;
    silent_salvos += static_cast<int>(
        std::ranges::count_if(battle.events(), [](const sim::Event& event) {
          return event.kind == EventKind::kSalvo && event.ship == kTarget;
        }));
  }
  // The tick on which they fail may still report a salvo fired just before.
  CHECK(silent_salvos <= 1);
}

TEST_CASE("without a reactor a ship regains no power until it is repaired") {
  sim::Scenario scenario = duel(kFlankOn);
  sim::Battle battle = after_failure(scenario, Gauge::kReactor);
  const sim::Ship& target = battle.ship(kTarget);
  CHECK(reactor_output(target, scenario.rules.condition) == 0.0);
  run_until(battle, 600.0, [&] { return !target.failed[Gauge::kReactor]; });
  CHECK_FALSE(target.failed[Gauge::kReactor]);
  CHECK(reactor_output(target, scenario.rules.condition) > 0.0);
}

TEST_CASE("repairs go one at a time, as ordered, faster at rest, and only so far") {
  const sim::Scenario scenario = duel(kFlankOn);
  const sim::ConditionRules& rules = scenario.rules.condition;
  sim::Ship ship = sim::Battle(scenario, sim::Random(1)).ship(kTarget);
  CHECK_FALSE(repair_work(ship, rules));
  ship.gauges[Gauge::kGuns] *= 0.3;
  ship.gauges[Gauge::kReactor] *= 0.2;
  CHECK(repair_work(ship, rules) == Gauge::kReactor);  // The worst one.
  ship.repairs = Gauge::kGuns;
  CHECK(repair_work(ship, rules) == Gauge::kGuns);
  ship.repairs = Gauge::kEngines;  // Nothing to do there, so nobody stands idle.
  CHECK(repair_work(ship, rules) == Gauge::kReactor);
  ship.repairs.reset();
  ship.gauges[Gauge::kGuns] = 0.0;
  ship.failed[Gauge::kGuns] = true;
  CHECK(repair_work(ship, rules) == Gauge::kGuns);  // Failed comes before worn.
  ship.gauges[Gauge::kAir] = 0.0;
  ship.failed[Gauge::kAir] = true;
  CHECK(repair_work(ship, rules) == Gauge::kAir);
  ship.air_lost = true;
  CHECK_FALSE(repair_work(ship, rules));

  ship.under_fire = true;
  const double busy = repair_rate(ship, rules);
  ship.under_fire = false;
  CHECK(repair_rate(ship, rules) == Catch::Approx(busy * rules.repair_rest_multiplier));

  sim::Battle battle = after_failure(scenario, Gauge::kEngines);
  run_seconds(battle, 1200.0);
  CHECK(battle.ship(kTarget).gauge_fraction(Gauge::kEngines) == Catch::Approx(rules.repair_limit));
}

TEST_CASE("orders for repairs must name something the ship has") {
  sim::Battle battle(sim::load_scenario(TPV_DATA_DIR, "supply_station"), sim::Random(1));
  constexpr ShipId kStation{3};
  const auto before = battle.state_hash();
  CHECK(battle.submit(sim::SetRepairs{kStation, Gauge::kEngines}) == CommandResult::kInvalidValue);
  CHECK(battle.submit(sim::SetRepairs{{99}, Gauge::kGuns}) == CommandResult::kUnknownShip);
  CHECK(battle.state_hash() == before);
  CHECK(battle.submit(sim::SetRepairs{kShooter, Gauge::kGuns}) == CommandResult::kAccepted);
  CHECK(battle.ship(kShooter).repairs == Gauge::kGuns);
  CHECK(battle.submit(sim::SetRepairs{kShooter, {}}) == CommandResult::kAccepted);
  CHECK_FALSE(battle.ship(kShooter).repairs);
}

TEST_CASE("without air, first most people die, then the ship") {
  sim::Scenario scenario = duel(kFlankOn);
  scenario.rules.condition.repair_seconds = 1e9;
  sim::Battle battle = after_failure(scenario, Gauge::kAir);
  const sim::Ship& target = battle.ship(kTarget);
  const sim::ConditionRules& rules = scenario.rules.condition;
  CHECK(battle.points(kTarget) > 0.0);
  const double failed_at = battle.seconds();
  run_until(battle, 1000.0, [&] { return target.air_lost; });
  CHECK(battle.seconds() - failed_at == Catch::Approx(rules.air_reserve_seconds).margin(0.2));
  // The vital crew fights on, but the ship is already lost.
  CHECK(target.active());
  CHECK(target.population == 0.0);
  CHECK(battle.points(kTarget) == 0.0);
  CHECK(battle.score() == Catch::Approx(-50.0 + 50.0 * battle.rules().score.destroyed));
  run_until(battle, 1000.0, [&] { return !target.active(); });
  CHECK(target.status == ShipStatus::kDisabled);
  CHECK(battle.seconds() - failed_at ==
        Catch::Approx(rules.air_reserve_seconds + rules.vital_crew_seconds).margin(0.4));
}

TEST_CASE("repairing the air in time saves everyone") {
  sim::Battle battle = after_failure(duel(kFlankOn), Gauge::kAir);
  run_seconds(battle, 900.0);
  const sim::Ship& target = battle.ship(kTarget);
  CHECK(target.active());
  CHECK_FALSE(target.air_lost);
  CHECK(target.population == target.ship_class.population);
}

TEST_CASE("a ship that gets home without air is no survivor") {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  scenario.start_scatter = 0.0;
  // One player ship, beside an enemy that ruins its air.
  sim::ShipSetup victim = scenario.ships[0];
  sim::ShipSetup station = scenario.ships[3];
  sim::ShipSetup enemy = scenario.ships[4];
  victim.motion = {{-150.0, 0.0}, {}};
  victim.ship_class.gauges[Gauge::kAir] = 1.0;
  victim.ship_class.gauges[Gauge::kEngines] = 1e9;
  victim.ship_class.shield_rating = 0.0;
  victim.ship_class.hull = 1e9;
  victim.ship_class.batteries.clear();
  enemy.motion = {{-150.0, 15.0}, {}};
  scenario.ships = {victim, station, enemy};
  scenario.objective->target = ShipId{1};
  scenario.rules.condition.repair_seconds = 1e9;
  sim::Battle battle(scenario, sim::Random(1));
  run_until(battle, 600.0, [&] { return battle.ship({0}).air_lost; });
  REQUIRE(battle.ship({0}).air_lost);
  CHECK(battle.fleet_lost());
  CHECK_FALSE(battle.finished());  // Its vital crew still fights.
  battle.submit(sim::SetCourse{{0}, {battle.nearest_exit(battle.ship({0}).motion.position)}, {}});
  run_until(battle, 1200.0, [&] { return battle.finished(); });
  CHECK(battle.ship({0}).status == ShipStatus::kDeparted);
  CHECK(battle.objective_status() == ObjectiveStatus::kFailed);
  // It counts as destroyed: half of its value, for both sides.
  CHECK(battle.score() == Catch::Approx(-50.0 - 50.0 * battle.rules().score.destroyed));
}

TEST_CASE("a protected target that loses its air is lost") {
  sim::Scenario scenario = duel(kFlankOn);
  std::swap(scenario.ships[0].side, scenario.ships[1].side);
  scenario.objective = sim::Objective{};
  scenario.objective->kind = sim::ObjectiveKind::kProtect;
  scenario.objective->target = kTarget;
  scenario.objective->until_seconds = 1000.0;
  scenario.rules.condition.repair_seconds = 1e9;
  sim::Battle battle = after_failure(scenario, Gauge::kAir);
  CHECK(battle.objective_status() == ObjectiveStatus::kPending);
  run_until(battle, 600.0, [&] { return battle.ship(kTarget).air_lost; });
  CHECK(battle.ship(kTarget).active());
  CHECK(battle.objective_status() == ObjectiveStatus::kFailed);
}
