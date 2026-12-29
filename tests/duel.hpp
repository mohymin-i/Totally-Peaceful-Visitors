#pragma once

// One ship shooting at another, for tests of what happens to the ship that is hit.

#include <catch2/catch_test_macros.hpp>

#include "sim/fleet/battle.hpp"

namespace duel {

using sim::Gauge;
using sim::ShipId;
using sim::Side;

constexpr ShipId kShooter{0};
constexpr ShipId kTarget{1};

// A cruiser with guns beside an unarmed one that neither turns nor has shields. Far from the
// planet, and without fighters.
inline sim::Scenario side_by_side(double target_heading) {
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
inline void make_fragile(sim::Scenario& scenario, Gauge gauge) {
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

inline void run_seconds(sim::Battle& battle, double seconds) {
  const double end = battle.seconds() + seconds;
  run_until(battle, end, [] { return false; });
}

// A battle in which the target has just lost the gauge, and the shooter moves off for good.
inline sim::Battle after_failure(sim::Scenario scenario, Gauge gauge) {
  make_fragile(scenario, gauge);
  sim::Battle battle(scenario, sim::Random(1));
  run_until(battle, 300.0, [&] { return battle.ship(kTarget).failed[gauge]; });
  REQUIRE(battle.ship(kTarget).failed[gauge]);
  battle.submit(sim::HoldRange{kShooter, kTarget, 400.0});
  return battle;
}

}  // namespace duel
