#pragma once

#include <optional>

#include "sim/fleet/gunnery.hpp"
#include "sim/fleet/rules.hpp"
#include "sim/fleet/ship.hpp"

namespace sim {

// Pure rules for what happens to a ship as its gauges run down. Battle applies the results.

// Undamaged and fully crewed.
ShipCondition new_condition(const ShipClass& ship_class);

// A gauge that has failed works again from this share.
double restart_share(Gauge gauge, const Rules& rules);

// How likely each gauge is to be damaged by a hit, relative to ConditionRules::untouched.
PerGauge<double> hit_weights(const PerGauge<double>& effects, HitSide side,
                             const ConditionRules& rules);

// The gauge that a hit damages, if any. `roll` is from 0 to 1.
std::optional<Gauge> struck_gauge(const PerGauge<double>& weights, double roll,
                                  const ConditionRules& rules);

// Engine power and speed left. Weak engines cost speed and agility much more than power, because a
// ship under control must always be able to stay clear of planets.
double acceleration_left(const Ship& ship, const ConditionRules& rules);
double agility_left(const Ship& ship, const ConditionRules& rules);

// Reload time relative to undamaged guns with a full crew.
double reload_factor(const Ship& ship, const Rules& rules);

// Accuracy relative to a crew in good spirits.
double aim_left(const Ship& ship, const PeopleRules& rules);

// Power generated per second, before any bonus for resting.
double reactor_output(const Ship& ship, const ConditionRules& rules);

// What the repair crews are working on: their orders, or else whatever is most urgent. Nothing if
// all that they can repair is repaired, or if nobody is left to do it.
std::optional<Gauge> repair_work(const Ship& ship, const ConditionRules& rules);

// Share of a gauge's total repaired per second.
double repair_rate(const Ship& ship, const Rules& rules);

// Whether a ship under fire should get away before it is too late: its shields are down or about to
// collapse, or its crew is about to give up.
bool needs_rest(const Ship& ship, const RetreatRules& rules);

// The machine a boarding party wrecks: any that the ship has. `roll` is from 0 to 1.
std::optional<Gauge> pick_machine(const Ship& ship, double roll);

// How much of a hit on one gauge counts. People in sealed or defended parts of a working ship are
// out of reach of guns.
double exposed(const Ship& ship, Gauge gauge, double amount, const PeopleRules& rules);

}  // namespace sim
