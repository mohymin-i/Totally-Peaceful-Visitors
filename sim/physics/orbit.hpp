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

// Acceleration toward a body, where `offset` is the position relative to the body's center.
// The offset must not be zero.
Vec2 gravity_acceleration(Vec2 offset, double mu);

// Advances one fixed timestep under a constant acceleration.
//
// Velocity is updated before position (semi-implicit Euler). Explicit Euler costs the same but
// adds energy every step, so orbits would slowly spiral outward.
Motion step_motion(const Motion& motion, Vec2 acceleration, double dt);

}  // namespace sim
