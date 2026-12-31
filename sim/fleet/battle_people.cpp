// The parts of Battle that follow the people aboard: crew, defenders and morale.

#include <algorithm>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/surrender.hpp"

namespace sim {
namespace {

bool near(const Ship& a, const Ship& b, double distance) {
  return length(a.motion.position - b.motion.position) < distance;
}

}  // namespace

CommandResult Battle::apply(const ArmCrew& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  const PeopleRules& rules = rules_.people;
  if (ship.gauge_fraction(Gauge::kDefenders) >= 1.0) return CommandResult::kDefendersComplete;
  if (ship.gauge_fraction(Gauge::kCrew) - rules.arm_share < rules.arm_crew_left) {
    return CommandResult::kNoCrewToSpare;
  }
  ship.gauges[Gauge::kCrew] -= rules.arm_share * ship.ship_class.gauges[Gauge::kCrew];
  const double armed = rules.arm_share * ship.ship_class.crew * rules.arm_worth;
  restore(ship, Gauge::kDefenders,
          armed / ship.ship_class.defenders * ship.ship_class.gauges[Gauge::kDefenders], 1.0);
  return result;
}

void Battle::recruit(Ship& ship) {
  if (ship.under_fire || ship.air_lost) return;
  const double before = ship.gauge_fraction(Gauge::kCrew);
  const double share =
      std::min(rules_.tick_seconds / rules_.people.recruit_seconds,
               ship.population / ship.ship_class.crew);  // Nobody is left to recruit at zero.
  restore(ship, Gauge::kCrew, share * ship.ship_class.gauges[Gauge::kCrew], 1.0);
  const double joined = (ship.gauge_fraction(Gauge::kCrew) - before) * ship.ship_class.crew;
  ship.population = std::max(0.0, ship.population - joined);
}

void Battle::update_morale(Ship& ship) {
  const PeopleRules& rules = rules_.people;
  if (ship.in_crossfire) {
    drain(ship, Gauge::kMorale, rules.crossfire_per_second * rules_.tick_seconds);
  }
  // A crew that knows it is lost does not take heart again.
  if (ship.under_fire || ship.failed[Gauge::kAir]) return;
  const bool in_company = std::ranges::any_of(ships_, [&](const Ship& other) {
    return &other != &ship && other.side == ship.side && other.active() &&
           near(ship, other, rules.company_distance);
  });
  const double rate = rules.rest_per_second * (in_company ? rules.company_bonus : 1.0);
  restore(ship, Gauge::kMorale, rate * rules_.tick_seconds, 1.0);
}

void Battle::mark_lost(Ship& lost) {
  lost.loss = {seconds(), lost.exposed_seconds, static_cast<int>(lost.attacks.size())};
  const PeopleRules& rules = rules_.people;
  for (Ship& ship : ships_) {
    if (&ship == &lost || !ship.active() || !near(ship, lost, rules.news_distance)) continue;
    if (ship.side == lost.side) {
      drain(ship, Gauge::kMorale, rules.friend_lost);
    } else {
      restore(ship, Gauge::kMorale, rules.enemy_beaten, 1.0);
    }
  }
}

void Battle::take_losses(const Ship& attacker, Ship& target, std::optional<Gauge> sabotaged) {
  const BoardingRules& rules = rules_.boarding;
  // The rules are for boarders who take half of a crew alive. Ruthless ones kill up to twice as
  // many people.
  const double ruthlessness = 2.0 * (1.0 - custody(attacker, standing_, rules_.surrender));
  const PerGauge<double>& totals = target.ship_class.gauges;
  drain(target, Gauge::kDefenders,
        ruthlessness * rules.defenders_killed * totals[Gauge::kDefenders]);
  if (sabotaged) drain(target, *sabotaged, rules.sabotage * totals[*sabotaged]);
  drain(target, Gauge::kCrew, ruthlessness * rules.crew_killed * totals[Gauge::kCrew]);
}

}  // namespace sim
