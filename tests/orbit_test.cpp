// A plain executable keeps the first test free of dependencies. Consider a framework such as
// Catch2 or GoogleTest once there are more than a few tests.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>

#include "sim/physics/orbit.hpp"

namespace {

bool check(bool passed, const char* description) {
  std::cout << (passed ? "pass: " : "FAIL: ") << description << '\n';
  return passed;
}

bool circular_orbit_stays_circular() {
  constexpr double kMu = 1000.0;
  constexpr double kDistance = 10.0;
  constexpr double kTolerance = 0.01;  // 1% of the starting distance.
  constexpr int kStepsPerOrbit = 1000;
  constexpr int kOrbits = 100;

  const double speed = sim::circular_orbit_speed(kMu, kDistance);
  const double period = 2.0 * std::numbers::pi * kDistance / speed;
  const double dt = period / kStepsPerOrbit;

  sim::Motion ship{{kDistance, 0.0}, {0.0, speed}};
  double worst_error = 0.0;
  for (int i = 0; i < kStepsPerOrbit * kOrbits; ++i) {
    ship = sim::step_under_gravity(ship, kMu, dt);
    const double distance = std::hypot(ship.position.x, ship.position.y);
    worst_error = std::max(worst_error, std::abs(distance - kDistance) / kDistance);
  }
  return check(worst_error < kTolerance, "circular orbit stays within 1% for 100 orbits");
}

bool lower_orbits_are_faster() {
  return check(sim::circular_orbit_speed(1000.0, 5.0) > sim::circular_orbit_speed(1000.0, 10.0),
               "lower orbits are faster");
}

}  // namespace

int main() {
  bool passed = true;
  passed &= circular_orbit_stays_circular();
  passed &= lower_orbits_are_faster();
  return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
