#include "sim/fleet/points.hpp"

#include <algorithm>

namespace sim {
namespace {

// Average damage per second of every gun, counting long range as more valuable.
double firepower(const ShipClass& ship_class) {
  constexpr double kReferenceRange = 100.0;
  double total = 0.0;
  for (const Battery& battery : ship_class.batteries) {
    const Weapon& weapon = battery.weapon;
    total += battery.guns * weapon.damage * weapon.accuracy / weapon.reload_seconds * weapon.range /
             kReferenceRange;
  }
  return total;
}

double points(const ShipClass& ship_class, double hull_share, double fighters, int boarding_craft,
              const PointsRules& rules) {
  // Everything that is lost along with the hull, including the people inside it.
  const double body = rules.hull * ship_class.hull +
                      rules.shields * ship_class.power_capacity * ship_class.shield_rating +
                      rules.population * ship_class.population;
  // These work until the ship is disabled.
  const double equipment = rules.firepower * firepower(ship_class) +
                           rules.anti_aircraft * ship_class.anti_aircraft +
                           rules.acceleration * ship_class.max_acceleration;
  return body * hull_share + equipment + rules.fighter * fighters +
         rules.boarding_craft * boarding_craft;
}

}  // namespace

double full_points(const ShipClass& ship_class, const PointsRules& rules) {
  return points(ship_class, 1.0, ship_class.fighters, ship_class.boarding_craft, rules);
}

double current_points(const Ship& ship, double fighters_out, const PointsRules& rules) {
  const bool working = ship.status == ShipStatus::kActive ||
                       ship.status == ShipStatus::kNotArrived ||
                       ship.status == ShipStatus::kDeparted;
  // A ship without air is lost, even while its vital crew fights on.
  if (!working || ship.air_lost) return 0.0;
  return points(ship.ship_class, std::clamp(ship.hull_fraction(), 0.0, 1.0),
                ship.fighters + fighters_out, ship.boarding_craft, rules);
}

}  // namespace sim
