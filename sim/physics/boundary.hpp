#pragma once

#include <span>
#include <vector>

#include "sim/physics/vec2.hpp"

namespace sim {

// A planet or moon.
struct Body {
  Vec2 position;
  double mu = 0.0;
  double radius = 0.0;
  // Distance at which this body alone would put the jump boundary.
  double jump_radius = 0.0;
};

// Sum over bodies of (jump_radius / distance)^2. It is safe to jump out where this is 1 or less, so
// the boundary is the contour at 1. It bulges around massive bodies without being drawn by hand.
double jump_strain(std::span<const Body> bodies, Vec2 position);

// 0 at a body's center and 1 on the boundary. For a single body this is simply the share of its
// jump radius, which makes it easier to reason about than strain.
double boundary_share(std::span<const Body> bodies, Vec2 position);

struct Room {
  double distance = 0.0;  // Estimated distance left before `share` is reached. Never negative.
  Vec2 outward;           // Direction in which the boundary share rises fastest.
};
Room room_inside(std::span<const Body> bodies, Vec2 position, double share);

// Moves `goal` toward the first body until its boundary share is at most `share`.
Vec2 pull_inside(std::span<const Body> bodies, Vec2 goal, double share);

// Points around the boundary, at even angles seen from the first body.
std::vector<Vec2> boundary_outline(std::span<const Body> bodies, int points);

}  // namespace sim
