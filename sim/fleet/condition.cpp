#include "sim/fleet/condition.hpp"

#include <algorithm>
#include <array>
#include <numeric>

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
  }
  return "";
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

double reload_factor(const Ship& ship, const ConditionRules& rules) {
  // The vital crew alone cannot serve the guns properly, however little is wrong with them.
  const double share = ship.air_lost ? 0.0 : ship.gauge_fraction(Gauge::kGuns);
  return 1.0 + rules.reload_penalty * (1.0 - share);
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

double repair_rate(const Ship& ship, const ConditionRules& rules) {
  return scaled(ship.gauge_fraction(Gauge::kAir), rules.thin_air_repairs) *
         (ship.under_fire ? 1.0 : rules.repair_rest_multiplier) / rules.repair_seconds;
}

}  // namespace sim
