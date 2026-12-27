#pragma once

#include "sim/fleet/rules.hpp"
#include "sim/fleet/ship.hpp"

namespace sim {

// Points measure what a ship is worth in battle: hull, shields, armament, fighters, craft, engines
// and population, weighted by PointsRules.

// Worth of an undamaged ship.
double full_points(const ShipClass& ship_class, const PointsRules& rules);

// Worth in its present condition. Zero once it is out of action. `fighters_out` are its fighters
// in flight, which are not lost yet. Power is ignored, because it returns by itself.
double current_points(const Ship& ship, double fighters_out, const PointsRules& rules);

}  // namespace sim
