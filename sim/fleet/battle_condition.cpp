// The parts of Battle that wear ships down and repair them, apart from their hulls. What happens to
// the people aboard is in battle_people.cpp.

#include <algorithm>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/surrender.hpp"

namespace sim {

CommandResult Battle::apply(const SetRepairs& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  if (command.gauge &&
      (!is_machinery(*command.gauge) || ship.ship_class.gauges[*command.gauge] <= 0.0)) {
    return CommandResult::kInvalidValue;
  }
  ship.repairs = command.gauge;
  return result;
}

void Battle::drain(Ship& ship, Gauge gauge, double amount) {
  if (ship.ship_class.gauges[gauge] <= 0.0) return;
  if (gauge == Gauge::kMorale) {
    amount *= morale_loss_factor(ship.side, standing_, rules_.surrender);
  }
  const double lost = std::min(ship.gauges[gauge], amount);
  ship.gauges[gauge] -= lost;
  if (gauge == Gauge::kCrew) {
    drain(ship, Gauge::kMorale, rules_.people.casualties * lost / ship.ship_class.gauges[gauge]);
  }
  if (ship.gauges[gauge] > 0.0 || ship.failed[gauge]) return;
  ship.failed[gauge] = true;
  events_.push_back({.kind = EventKind::kGaugeFailed,
                     .ship = id_of(ship),
                     .target = id_of(ship),
                     .gauge = gauge});
  if (gauge == Gauge::kCrew && ship.active()) disable(ship);  // Nobody is left to work it.
}

void Battle::restore(Ship& ship, Gauge gauge, double amount, double limit) {
  const double most = limit * ship.ship_class.gauges[gauge];
  ship.gauges[gauge] = std::max(ship.gauges[gauge], std::min(most, ship.gauges[gauge] + amount));
  const double needed =
      gauge == Gauge::kMorale ? rules_.people.rally_share : rules_.condition.restart_share;
  if (!ship.failed[gauge] || ship.gauge_fraction(gauge) < needed) return;
  ship.failed[gauge] = false;
  events_.push_back({.kind = EventKind::kGaugeRestored,
                     .ship = id_of(ship),
                     .target = id_of(ship),
                     .gauge = gauge});
}

void Battle::update_condition() {
  for (Ship& ship : ships_) {
    if (!ship.active()) continue;
    if (ship.unrest != Unrest::kMutiny) {  // Nobody works while they fight each other.
      repair(ship);
      recruit(ship);
      update_morale(ship);
    }
    use_up_air(ship);
    if (ship.active()) update_unrest(ship);
  }
}

void Battle::repair(Ship& ship) {
  const ConditionRules& rules = rules_.condition;
  const auto work = repair_work(ship, rules);
  if (!work) return;
  const double share = repair_rate(ship, rules_) * rules_.tick_seconds;
  restore(ship, *work, share * ship.ship_class.gauges[*work], rules.repair_limit);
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
    ship.gauges[Gauge::kCrew] =
        std::min(ship.gauges[Gauge::kCrew],
                 rules_.people.vital_crew_share * ship.ship_class.gauges[Gauge::kCrew]);
    ship.gauges[Gauge::kDefenders] = 0.0;
    ship.failed[Gauge::kDefenders] = true;
    events_.push_back({EventKind::kAirLost, id_of(ship), id_of(ship)});
    spread_news(ship);
  }
}

}  // namespace sim
