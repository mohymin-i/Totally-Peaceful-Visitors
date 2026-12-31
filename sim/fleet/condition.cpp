#include "sim/fleet/condition.hpp"

#include <algorithm>
#include <array>
#include <numeric>
#include <vector>

namespace sim {
namespace {

// From `least` for a gauge that is nearly empty to 1 for a full one.
double scaled(double share, double least) { return least + (1.0 - least) * share; }

}  // namespace

const char* name(Gauge gauge) {
  switch (gauge) {
    case Gauge::kEngines:
      return "engines";
    case Gauge::kGuns:
      return "guns";
    case Gauge::kReactor:
      return "reactor";
    case Gauge::kAir:
      return "air";
    case Gauge::kCrew:
      return "crew";
    case Gauge::kDefenders:
      return "defenders";
    case Gauge::kMorale:
      return "morale";
  }
  return "";
}

ShipCondition new_condition(const ShipClass& ship_class) {
  return {ship_class.hull, ship_class.gauges, ship_class.population, ship_class.fighters,
          ship_class.boarding_craft};
}

double restart_share(Gauge gauge, const Rules& rules) {
  return gauge == Gauge::kMorale ? rules.people.rally_share : rules.condition.restart_share;
}

PerGauge<double> hit_weights(const PerGauge<double>& effects, HitSide side,
                             const ConditionRules& rules) {
  const PerGauge<double>& exposure = rules.exposure[static_cast<std::size_t>(side)];
  PerGauge<double> weights;
  for (const Gauge gauge : kGauges) weights[gauge] = effects[gauge] * exposure[gauge];
  return weights;
}

std::optional<Gauge> struck_gauge(const PerGauge<double>& weights, double roll,
                                  const ConditionRules& rules) {
  const double total =
      std::accumulate(weights.values.begin(), weights.values.end(), rules.untouched);
  double left = roll * total;
  for (const Gauge gauge : kGauges) {
    left -= weights[gauge];
    if (left < 0.0) return gauge;
  }
  return std::nullopt;
}

double acceleration_left(const Ship& ship, const ConditionRules& rules) {
  return scaled(ship.gauge_fraction(Gauge::kEngines), rules.weak_acceleration);
}

double agility_left(const Ship& ship, const ConditionRules& rules) {
  return scaled(ship.gauge_fraction(Gauge::kEngines), rules.weak_agility);
}

double reload_factor(const Ship& ship, const Rules& rules) {
  return 1.0 + rules.condition.reload_penalty * (1.0 - ship.gauge_fraction(Gauge::kGuns)) +
         rules.people.short_handed_reload * (1.0 - ship.gauge_fraction(Gauge::kCrew));
}

double aim_left(const Ship& ship, const PeopleRules& rules) {
  return scaled(ship.gauge_fraction(Gauge::kMorale), rules.weak_aim);
}

double reactor_output(const Ship& ship, const ConditionRules& rules) {
  if (ship.failed[Gauge::kReactor]) return 0.0;
  return ship.ship_class.reactor_output *
         scaled(ship.gauge_fraction(Gauge::kReactor), rules.weak_reactor);
}

std::optional<Gauge> repair_work(const Ship& ship, const ConditionRules& rules) {
  if (!ship.active() || ship.air_lost) return std::nullopt;
  const auto needs_work = [&](Gauge gauge) {
    return ship.gauge_fraction(gauge) < rules.repair_limit;
  };
  if (ship.repairs && needs_work(*ship.repairs)) return ship.repairs;
  // Whatever has failed comes first: people need air, and a drifting ship may be falling.
  constexpr std::array kUrgency{Gauge::kAir, Gauge::kEngines, Gauge::kReactor, Gauge::kGuns};
  for (const Gauge gauge : kUrgency) {
    if (ship.failed[gauge]) return gauge;
  }
  const Gauge worst = *std::ranges::min_element(
      kUrgency, {}, [&](Gauge gauge) { return ship.gauge_fraction(gauge); });
  return needs_work(worst) ? std::optional(worst) : std::nullopt;
}

double repair_rate(const Ship& ship, const Rules& rules) {
  return scaled(ship.gauge_fraction(Gauge::kAir), rules.condition.thin_air_repairs) *
         scaled(ship.gauge_fraction(Gauge::kCrew), rules.people.short_handed_repairs) *
         (ship.under_fire ? 1.0 : rules.condition.repair_rest_multiplier) /
         rules.condition.repair_seconds;
}

bool needs_rest(const Ship& ship, const RetreatRules& rules) {
  return ship.active() && ship.under_fire &&
         (ship.shields_down || ship.power_fraction() < rules.warning_power ||
          ship.unrest == Unrest::kWavering);
}

std::optional<Gauge> pick_machine(const Ship& ship, double roll) {
  std::vector<Gauge> machines;
  for (const Gauge gauge : kMachinery) {
    if (ship.ship_class.gauges[gauge] > 0.0) machines.push_back(gauge);
  }
  if (machines.empty()) return std::nullopt;
  const auto index = static_cast<std::size_t>(roll * static_cast<double>(machines.size()));
  return machines[std::min(index, machines.size() - 1)];
}

double exposed(const Ship& ship, Gauge gauge, double amount, const PeopleRules& rules) {
  if (!ship.active()) return amount;
  if (gauge == Gauge::kCrew && ship.air_lost) return 0.0;
  if (gauge != Gauge::kDefenders) return amount;
  const double floor = rules.defender_floor * ship.ship_class.gauges[gauge];
  return std::clamp(ship.gauges[gauge] - floor, 0.0, amount);
}

}  // namespace sim
