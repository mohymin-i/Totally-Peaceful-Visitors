#include "sim/physics/orbit.hpp"

#include <cmath>

namespace sim {

double circular_orbit_speed(double mu, double distance) { return std::sqrt(mu / distance); }

Vec2 gravity_acceleration(Vec2 offset, double mu) {
  const double distance = std::hypot(offset.x, offset.y);
  // Acceleration is mu / d^2 toward the body. The extra d normalizes the direction.
  const double scale = -mu / (distance * distance * distance);
  return {scale * offset.x, scale * offset.y};
}

Motion step_motion(const Motion& motion, Vec2 acceleration, double dt) {
  Motion next;
  next.velocity.x = motion.velocity.x + acceleration.x * dt;
  next.velocity.y = motion.velocity.y + acceleration.y * dt;
  next.position.x = motion.position.x + next.velocity.x * dt;
  next.position.y = motion.position.y + next.velocity.y * dt;
  return next;
}

}  // namespace sim
