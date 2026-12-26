#include "sim/physics/orbit.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

TEST_CASE("a circular orbit stays within 1% for 100 orbits") {
  constexpr double kMu = 1000.0;
  constexpr double kDistance = 10.0;
  constexpr double kTolerance = 0.01;
  constexpr int kStepsPerOrbit = 1000;
  constexpr int kOrbits = 100;

  const double speed = sim::circular_orbit_speed(kMu, kDistance);
  const double period = 2.0 * std::numbers::pi * kDistance / speed;
  const double dt = period / kStepsPerOrbit;

  sim::Motion ship{{kDistance, 0.0}, {0.0, speed}};
  double worst_error = 0.0;
  for (int i = 0; i < kStepsPerOrbit * kOrbits; ++i) {
    ship = sim::step_motion(ship, sim::gravity_acceleration(ship.position, kMu), dt);
    const double distance = std::hypot(ship.position.x, ship.position.y);
    worst_error = std::max(worst_error, std::abs(distance - kDistance) / kDistance);
  }
  CHECK(worst_error < kTolerance);
}

TEST_CASE("lower orbits are faster") {
  CHECK(sim::circular_orbit_speed(1000.0, 5.0) > sim::circular_orbit_speed(1000.0, 10.0));
}
