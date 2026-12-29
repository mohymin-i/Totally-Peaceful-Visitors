// The parts of Battle in which crews give up, mutiny or are taken captive.

#include <algorithm>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/surrender.hpp"

namespace sim {

CommandResult Battle::apply(const Surrender& command) {
  const CommandResult result = check_ship(command.ship);
  if (result == CommandResult::kAccepted) yield(ships_[command.ship.index]);
  return result;
}

CommandResult Battle::apply(const SetQuarter& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  ship.quarter = command.give;
  if (ship.target && !may_fire_on(ship, ships_[ship.target->index])) ship.target.reset();
  return result;
}

CommandResult Battle::apply(const QuellMutiny& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  if (ship.unrest != Unrest::kMutiny) return CommandResult::kNoMutiny;

  const SurrenderRules& rules = rules_.surrender;
  const bool won = random_.uniform(0.0, 1.0) < quell_odds(ship, rules);
  const PerGauge<double>& totals = ship.ship_class.gauges;
  drain(ship, Gauge::kDefenders, rules.quell_defenders_lost * totals[Gauge::kDefenders]);
  drain(ship, Gauge::kCrew, rules.quell_crew_lost * totals[Gauge::kCrew]);
  if (!ship.active()) return result;  // The fighting left nobody to work the ship.
  if (!won) {
    end_mutiny(ship);
    return result;
  }
  calm(ship);
  events_.push_back({EventKind::kMutinyQuelled, id_of(ship), id_of(ship)});
  restore(ship, Gauge::kMorale, totals[Gauge::kMorale], rules.quelled_morale);
  return result;
}

bool Battle::may_fire_on(const Ship& shooter, const Ship& target) const {
  return target.side != shooter.side &&
         (target.active() || target.status == ShipStatus::kDisabled ||
          (target.status == ShipStatus::kSurrendered && !shooter.quarter));
}

void Battle::calm(Ship& ship) {
  ship.unrest = Unrest::kNone;
  ship.unrest_seconds = 0.0;
}

void Battle::update_unrest(Ship& ship) {
  const SurrenderRules& rules = rules_.surrender;
  if (ship.unrest == Unrest::kMutiny) {
    ship.unrest_seconds += rules_.tick_seconds;
    if (ship.unrest_seconds >= rules.mutiny_seconds) end_mutiny(ship);
    return;
  }
  const double morale = ship.gauge_fraction(Gauge::kMorale);
  const double share = giving_up_share(ship.side, standing_, rules);
  const bool fights_on = never_surrenders(ship.side, standing_, rules);
  if (ship.unrest == Unrest::kNone) {
    if (fights_on || morale > share) return;
    ship.unrest = Unrest::kWavering;
    events_.push_back({EventKind::kWavering, id_of(ship), id_of(ship)});
  } else if (fights_on || morale >= share + rules_.people.rally_share) {
    calm(ship);
    events_.push_back({EventKind::kSteadied, id_of(ship), id_of(ship)});
    return;
  }
  // Nobody gives up while they are left in peace, so pulling back can still save a ship.
  if (ship.quiet_seconds < rules.peace_seconds) ship.unrest_seconds += rules_.tick_seconds;
  if (ship.unrest_seconds < rules.warning_seconds) return;
  calm(ship);
  if (!would_mutiny(ship.side, standing_, rules)) {
    yield(ship);
    return;
  }
  ship.unrest = Unrest::kMutiny;
  events_.push_back({EventKind::kMutiny, id_of(ship), id_of(ship)});
}

void Battle::yield(Ship& ship) {
  events_.push_back({EventKind::kSurrendered, id_of(ship), id_of(ship)});
  stand_down(ship, ShipStatus::kSurrendered);
}

void Battle::end_mutiny(Ship& ship) {
  const SurrenderRules& rules = rules_.surrender;
  const double roll = random_.uniform(0.0, 1.0);
  events_.push_back({EventKind::kMutinyLost, id_of(ship), id_of(ship)});
  ship.deserted = roll < rules.lost_for_good;
  const bool defects = !ship.deserted && roll < rules.lost_for_good + rules.defects;
  stand_down(ship, defects ? ShipStatus::kSeized : ShipStatus::kMutinied);
}

void Battle::stand_down(Ship& ship, ShipStatus status) {
  const bool is_news = ship.active() && !ship.air_lost;
  ship.status = status;
  calm(ship);
  if (is_news) spread_news(ship);
  for (Ship& other : ships_) {
    if (other.target == id_of(ship) && !may_fire_on(other, ship)) other.target.reset();
  }
  ship.target.reset();
  ship.ordered_heading.reset();
  if (!ship.can_maneuver() || !ship.present()) return;
  // Whoever is at the helm steadies the ship in a safe orbit, if it has engines and enough height.
  const Vec2 body = bodies_[strongest_body(bodies_, ship.motion.position)].position;
  ship.order = orbit_here(ship, length(ship.motion.position - body));
}

void Battle::betray(const Ship& captor, Ship& victim) {
  if (victim.betrayed) return;
  victim.betrayed = true;
  events_.push_back({EventKind::kQuarterRefused, id_of(captor), id_of(victim)});
  if (captor.side == Side::kPlayer) change_opinion(-rules_.surrender.refused_opinion);
}

void Battle::change_opinion(double amount) {
  standing_.opinion = std::clamp(standing_.opinion + amount, -100.0, 100.0);
}

void Battle::seize(const Ship& captor, Ship& ship) {
  const bool resisted = ship.status != ShipStatus::kSurrendered;
  // Its own people would rather lose the ship. Too many others live on a station for that.
  if (resisted && ship.can_maneuver() && !ship.failed[Gauge::kCrew] &&
      never_surrenders(ship.side, standing_, rules_.surrender)) {
    events_.push_back({EventKind::kScuttled, id_of(captor), id_of(ship)});
    stand_down(ship, ShipStatus::kDestroyed);
    return;
  }
  events_.push_back({EventKind::kBoardingWon, id_of(captor), id_of(ship)});
  const double alive = ship.ship_class.crew * ship.gauge_fraction(Gauge::kCrew);
  // Surrender saves everyone aboard, if the captor honors it.
  ship.captives = alive * (resisted || !captor.quarter
                               ? custody(captor, standing_, rules_.surrender)
                               : 1.0);
  if (!resisted && !captor.quarter) betray(captor, ship);
  if (!resisted && captor.quarter && captor.side == Side::kPlayer) {
    change_opinion(rules_.surrender.spared_opinion);
  }
  stand_down(ship, ShipStatus::kSeized);
}

}  // namespace sim
