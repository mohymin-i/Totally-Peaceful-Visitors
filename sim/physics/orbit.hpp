#pragma once

namespace sim {

struct Vec2 {
  double x = 0.0;
  double y = 0.0;
};

struct Motion {
  Vec2 position;
  Vec2 velocity;
};

// Speed needed for a circular orbit at `distance` from a body with gravity parameter `mu`.
double circular_orbit_speed(double mu, double distance);

// Advances one fixed timestep under the gravity of a body at the origin.
//
// Velocity is updated before position (semi-implicit Euler). Explicit Euler costs the same but
// adds energy every step, so orbits would slowly spiral outward.
//
// The object must not be at the origin.
Motion step_under_gravity(const Motion& motion, double mu, double dt);

}  // namespace sim
