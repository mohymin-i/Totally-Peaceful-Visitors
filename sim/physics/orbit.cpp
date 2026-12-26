#include "sim/physics/orbit.hpp"

#include <cmath>

namespace sim {

double circular_orbit_speed(double mu, double distance) { return std::sqrt(mu / distance); }

Motion step_under_gravity(const Motion& motion, double mu, double dt) {
  const double distance = std::hypot(motion.position.x, motion.position.y);
  // Acceleration is mu / d^2 toward the origin. The extra d normalizes the direction.
  const double scale = -mu / (distance * distance * distance);

  Motion next;
  next.velocity.x = motion.velocity.x + scale * motion.position.x * dt;
  next.velocity.y = motion.velocity.y + scale * motion.position.y * dt;
  next.position.x = motion.position.x + next.velocity.x * dt;
  next.position.y = motion.position.y + next.velocity.y * dt;
  return next;
}

}  // namespace sim
