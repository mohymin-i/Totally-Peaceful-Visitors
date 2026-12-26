#include "sim/physics/boundary.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sim {
namespace {

constexpr int kBisections = 40;

// Finds the crossing of `share` between a point inside it and a point outside it.
Vec2 find_crossing(std::span<const Body> bodies, Vec2 inside, Vec2 outside, double share) {
  for (int i = 0; i < kBisections; ++i) {
    const Vec2 middle = (inside + outside) * 0.5;
    (boundary_share(bodies, middle) <= share ? inside : outside) = middle;
  }
  return inside;
}

}  // namespace

double jump_strain(std::span<const Body> bodies, Vec2 position) {
  double strain = 0.0;
  for (const Body& body : bodies) {
    const Vec2 offset = position - body.position;
    strain += body.jump_radius * body.jump_radius / dot(offset, offset);
  }
  return strain;
}

double boundary_share(std::span<const Body> bodies, Vec2 position) {
  return 1.0 / std::sqrt(jump_strain(bodies, position));
}

Room room_inside(std::span<const Body> bodies, Vec2 position, double share) {
  Vec2 strain_slope;
  for (const Body& body : bodies) {
    const Vec2 offset = position - body.position;
    const double squared = dot(offset, offset);
    strain_slope =
        strain_slope + offset * (-2.0 * body.jump_radius * body.jump_radius / (squared * squared));
  }
  const double here = boundary_share(bodies, position);
  // Chain rule for share = strain^(-1/2).
  const Vec2 slope = strain_slope * (-0.5 * here * here * here);
  const double steepness = std::max(length(slope), 1e-9);
  return {std::max(0.0, share - here) / steepness, direction(slope)};
}

Vec2 pull_inside(std::span<const Body> bodies, Vec2 goal, double share) {
  if (boundary_share(bodies, goal) <= share) return goal;
  return find_crossing(bodies, bodies.front().position, goal, share);
}

std::vector<Vec2> boundary_outline(std::span<const Body> bodies, int points) {
  // Beyond this distance, every body is farther away than all jump radii added together, so the
  // strain is below 1 for certain.
  double farthest_body = 0.0;
  double total_radius = 0.0;
  for (const Body& body : bodies) {
    farthest_body = std::max(farthest_body, length(body.position - bodies.front().position));
    total_radius += body.jump_radius;
  }
  const double reach = farthest_body + total_radius;
  constexpr int kSteps = 400;
  std::vector<Vec2> outline;
  for (int i = 0; i < points; ++i) {
    const double angle = 2.0 * std::numbers::pi * i / points;
    const Vec2 ray{std::cos(angle), std::sin(angle)};
    const auto at = [&](int step) {
      return bodies.front().position + ray * (reach * step / kSteps);
    };
    int step = kSteps;  // Walk inward to find the outermost crossing.
    while (step > 1 && boundary_share(bodies, at(step - 1)) > 1.0) --step;
    outline.push_back(find_crossing(bodies, at(step - 1), at(step), 1.0));
  }
  return outline;
}

}  // namespace sim
