// The parts of Battle that wear ships down and repair them, apart from their hulls.

#include <algorithm>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/condition.hpp"

namespace sim {

CommandResult Battle::apply(const SetRepairs& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  if (command.gauge && ship.ship_class.gauges[*command.gauge] <= 0.0) {
    return CommandResult::kInvalidValue;
  }
  ship.repairs = command.gauge;
  return result;
}

void Battle::drain(Ship& ship, Gauge gauge, double amount) {
  if (ship.ship_class.gauges[gauge] <= 0.0) return;
  ship.gauges[gauge] = std::max(0.0, ship.gauges[gauge] - amount);
  if (ship.gauges[gauge] > 0.0 || ship.failed[gauge]) return;
  ship.failed[gauge] = true;
  events_.push_back({.kind = EventKind::kGaugeFailed,
                     .ship = id_of(ship),
                     .target = id_of(ship),
                     .gauge = gauge});
}

void Battle::update_condition() {
  for (Ship& ship : ships_) {
    if (!ship.active()) continue;
    repair(ship);
    use_up_air(ship);
  }
}

void Battle::repair(Ship& ship) {
  const ConditionRules& rules = rules_.condition;
  const auto work = repair_work(ship, rules);
  if (!work) return;
  const double total = ship.ship_class.gauges[*work];
  ship.gauges[*work] =
      std::min(total * rules.repair_limit,
               ship.gauges[*work] + total * repair_rate(ship, rules) * rules_.tick_seconds);
  if (!ship.failed[*work] || ship.gauge_fraction(*work) < rules.restart_share) return;
  ship.failed[*work] = false;
  events_.push_back({.kind = EventKind::kGaugeRestored,
                     .ship = id_of(ship),
                     .target = id_of(ship),
                     .gauge = *work});
}

void Battle::use_up_air(Ship& ship) {
  if (!ship.failed[Gauge::kAir]) {
    ship.airless_seconds = 0.0;
    return;
  }
  ship.airless_seconds += rules_.tick_seconds;
  if (ship.air_lost) {
    if (ship.airless_seconds >= rules_.condition.vital_crew_seconds) disable(ship);
  } else if (ship.airless_seconds >= rules_.condition.air_reserve_seconds) {
    ship.air_lost = true;
    ship.airless_seconds = 0.0;
    ship.population = 0.0;
    events_.push_back({EventKind::kAirLost, id_of(ship), id_of(ship)});
  }
}

}  // namespace sim
