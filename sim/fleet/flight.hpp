#pragma once

#include <cstddef>
#include <limits>
#include <span>

#include "sim/fleet/rules.hpp"
#include "sim/fleet/ship.hpp"
#include "sim/physics/boundary.hpp"
#include "sim/physics/orbit.hpp"

namespace sim {

// Anything the flight computer can steer: a ship or a swarm of fighters.
struct Flyer {
  Motion motion;
  double max_acceleration = 0.0;
  double cruise_speed = 0.0;
};
Flyer flyer(const Ship& ship, const ConditionRules& rules);

// The flight computer. Each function returns the engine acceleration for this tick, before the
// limit set by the engines.

// Fly to `goal`, going around any body in the way, and arrive with `goal_velocity`. With `brake`
// unset the flyer passes through the goal at cruise speed. It never aims
// for more than `top_speed`, whatever the goal's own speed.
Vec2 fly_to(const Flyer& flyer, Vec2 goal, Vec2 goal_velocity, bool brake,
            std::span<const Body> bodies, const FlightRules& rules,
            double top_speed = std::numeric_limits<double>::infinity());

// Follow a course of straight legs, of which the first began at `from`. The flyer aims a little ahead
// of itself along the course, and slows down in time for each corner and, with `stop`, for the end.
Vec2 fly_course(const Flyer& flyer, Vec2 from, std::span<const Vec2> waypoints, bool stop,
                std::span<const Body> bodies, const FlightRules& rules);

// Whether a flyer is done with a waypoint and should go on to the one after it. Being beyond it is
// enough. Heavy ships cannot touch every point, and turning back for one would mean flying a loop.
bool has_passed(const Flyer& flyer, Vec2 from, Vec2 waypoint, Vec2 after,
                const FlightRules& rules);

Vec2 fly_orbit(const Flyer& flyer, const OrbitOrder& orbit, const Body& body,
               const FlightRules& rules);

// Overrides `wanted` when needed to stay above the safe altitude of every body, then applies the
// engine limit. A flyer can always stop in time as long as its engines are stronger than gravity
// at that altitude, which can_stay_safe() checks when a scenario is loaded.
Vec2 keep_safe(const Flyer& flyer, Vec2 wanted, std::span<const Body> bodies,
               const FlightRules& rules);
bool can_stay_safe(double max_acceleration, const Body& body, const FlightRules& rules);

// Does the same to stop a flyer from drifting out of the battle.
Vec2 keep_inside(const Flyer& flyer, Vec2 wanted, std::span<const Body> bodies,
                 const FlightRules& rules);

// Whether two bodies leave enough room between them for ships to steer around either.
bool far_apart(const Body& a, const Body& b, const FlightRules& rules);

// Nearest point to `goal` that is safely above every body.
Vec2 safe_goal(Vec2 goal, std::span<const Body> bodies, const FlightRules& rules);

// The body whose gravity is strongest at `position`.
std::size_t strongest_body(std::span<const Body> bodies, Vec2 position);

// Whether the straight line between two points passes through the body.
bool blocks_line(const Body& body, Vec2 from, Vec2 to);

}  // namespace sim
