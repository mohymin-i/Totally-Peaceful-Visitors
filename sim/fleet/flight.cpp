#include "sim/fleet/flight.hpp"

#include <algorithm>
#include <cmath>

#include "sim/fleet/condition.hpp"

namespace sim {
namespace {

// Courses keep slightly above the safe altitude, so the safety override rarely has to step in.
constexpr double kCourseClearance = 1.1;
// Fraction of the maximum safe descent speed at which the override starts and is complete.
constexpr double kOverrideStart = 0.7;
constexpr double kOverrideFull = 0.9;
// Share of the spare engine power that the safe descent speed relies on.
constexpr double kSafetyShare = 0.8;

double safe_radius(const Body& body, const FlightRules& rules) {
  return body.radius * rules.safe_altitude;
}

double course_radius(const Body& planet, const FlightRules& rules) {
  return safe_radius(planet, rules) * kCourseClearance;
}

double distance_to_segment(Vec2 point, Vec2 from, Vec2 to) {
  const Vec2 line = to - from;
  const double size_squared = dot(line, line);
  const double along =
      size_squared > 0.0 ? std::clamp(dot(point - from, line) / size_squared, 0.0, 1.0) : 0.0;
  return length(point - (from + line * along));
}

Vec2 correct_velocity(const Flyer& flyer, Vec2 wanted_velocity, const FlightRules& rules) {
  return (wanted_velocity - flyer.motion.velocity) * (1.0 / rules.response_seconds);
}

// The closest body that a straight course to `goal` would pass too near, or null.
const Body* find_obstacle(Vec2 position, Vec2 goal, std::span<const Body> bodies,
                          const FlightRules& rules) {
  const Body* closest = nullptr;
  for (const Body& body : bodies) {
    // A course leading away from a body is always clear, even from below the usual clearance.
    if (dot(body.position - position, goal - position) <= 0.0) continue;
    // The small tolerance stops a flyer that skims the clearance from flickering between modes.
    if (distance_to_segment(body.position, position, goal) >= course_radius(body, rules) * 0.99) {
      continue;
    }
    if (closest == nullptr ||
        length(body.position - position) < length(closest->position - position)) {
      closest = &body;
    }
  }
  return closest;
}

// Direction that just clears the planet, on the side closer to the goal.
Vec2 direction_around(Vec2 position, Vec2 goal, const Body& planet, double clearance) {
  const Vec2 to_planet = planet.position - position;
  const double distance = length(to_planet);
  const Vec2 inward = direction(to_planet);
  const double side = cross(to_planet, goal - position) >= 0.0 ? 1.0 : -1.0;
  if (distance <= clearance) return direction(left_of(inward) * side - inward * 0.3);
  const double sine = clearance / distance;
  const double cosine = std::sqrt(1.0 - sine * sine);
  return inward * cosine + left_of(inward) * (side * sine);
}

// How far ahead along its course a flyer aims. The faster it is, the longer it takes to turn.
double look_ahead(const Flyer& flyer, const FlightRules& rules) {
  return std::max(rules.arrival_distance, length(flyer.motion.velocity) * rules.response_seconds);
}

// The point on the course to aim for: ahead of the flyer, and farther ahead if it has strayed, so
// that it joins the course again at a gentle angle.
Vec2 point_ahead(const Flyer& flyer, Vec2 from, std::span<const Vec2> waypoints,
                 const FlightRules& rules) {
  const Vec2 position = flyer.motion.position;
  const Vec2 leg = direction(waypoints.front() - from, {});
  const double left = std::clamp(dot(waypoints.front() - position, leg), 0.0,
                                 length(waypoints.front() - from));
  Vec2 at = waypoints.front() - leg * left;
  double ahead = look_ahead(flyer, rules) + length(position - at);
  for (const Vec2 waypoint : waypoints) {
    const double distance = length(waypoint - at);
    if (distance >= ahead) return at + direction(waypoint - at) * ahead;
    ahead -= distance;
    at = waypoint;
  }
  return at;
}

// The most speed with which a flyer can turn from one leg into the next.
double corner_speed(const Flyer& flyer, Vec2 from, Vec2 corner, Vec2 after,
                    const FlightRules& rules) {
  const double thrust = rules.braking_share * flyer.max_acceleration;
  const Vec2 before = corner - from;
  const Vec2 behind = after - corner;
  const double half_turn = 0.5 * std::acos(std::clamp(
                                     dot(direction(before), direction(behind)), -1.0, 1.0));
  // The widest circle that touches both legs, comes close enough to the corner, and leaves room for
  // the corners on either side. The last part makes a curve of many small corners count as one.
  const double by_room = rules.corner_room * std::cos(half_turn) / (1.0 - std::cos(half_turn));
  const double by_length = 0.5 * std::min(length(before), length(behind)) / std::tan(half_turn);
  // Even a hairpin is taken at a crawl and not at a standstill.
  const double least = std::sqrt(2.0 * thrust * rules.arrival_distance);
  return std::max(least, std::sqrt(thrust * std::min(by_room, by_length)));
}

// The most speed that still lets a flyer slow down in time for everything ahead on its course.
double course_speed(const Flyer& flyer, Vec2 from, std::span<const Vec2> waypoints, bool stop,
                    const FlightRules& rules) {
  const double braking = rules.braking_share * flyer.max_acceleration;
  double speed = flyer.cruise_speed;
  double distance = length(waypoints.front() - flyer.motion.position);
  for (std::size_t i = 0; i + 1 < waypoints.size(); ++i) {
    const Vec2 before = i == 0 ? from : waypoints[i - 1];
    const double corner = corner_speed(flyer, before, waypoints[i], waypoints[i + 1], rules);
    speed = std::min(speed, std::sqrt(corner * corner + 2.0 * braking * distance));
    distance += length(waypoints[i + 1] - waypoints[i]);
  }
  if (!stop) return speed;
  return std::min({speed, std::sqrt(2.0 * braking * distance), distance / rules.response_seconds});
}

// How far an override replaces the wanted maneuver as speed nears the most that can be stopped.
double override_strength(double speed, double max_speed) {
  const double danger = max_speed > 0.0 ? speed / max_speed : 1.0;
  return std::clamp((danger - kOverrideStart) / (kOverrideFull - kOverrideStart), 0.0, 1.0);
}

}  // namespace

Flyer flyer(const Ship& ship, const ConditionRules& rules) {
  return {ship.motion, ship.ship_class.max_acceleration * acceleration_left(ship, rules),
          ship.ship_class.cruise_speed * agility_left(ship, rules)};
}

Vec2 safe_goal(Vec2 goal, std::span<const Body> bodies, const FlightRules& rules) {
  for (const Body& body : bodies) {
    const Vec2 offset = goal - body.position;
    const double clearance = course_radius(body, rules);
    // Bodies are far apart, so moving clear of one never moves a goal into another.
    if (length(offset) < clearance) return body.position + direction(offset) * clearance;
  }
  return goal;
}

Vec2 fly_to(const Flyer& flyer, Vec2 goal, Vec2 goal_velocity, bool brake,
            std::span<const Body> bodies, const FlightRules& rules, double top_speed) {
  const Vec2 position = flyer.motion.position;
  Vec2 wanted_velocity;
  if (const Body* obstacle = find_obstacle(position, goal, bodies, rules)) {
    wanted_velocity = direction_around(position, goal, *obstacle, course_radius(*obstacle, rules)) *
                      flyer.cruise_speed;
  } else {
    const Vec2 to_goal = goal - position;
    const double distance = length(to_goal);
    double speed = flyer.cruise_speed;
    if (brake) {
      const double braking = rules.braking_share * flyer.max_acceleration;
      speed =
          std::min({speed, std::sqrt(2.0 * braking * distance), distance / rules.response_seconds});
    }
    wanted_velocity = limited(goal_velocity + direction(to_goal) * speed, top_speed);
  }

  Vec2 gravity;
  for (const Body& body : bodies) {
    gravity = gravity + gravity_acceleration(position - body.position, body.mu);
  }
  return correct_velocity(flyer, wanted_velocity, rules) - gravity * rules.gravity_compensation;
}

Vec2 fly_course(const Flyer& flyer, Vec2 from, std::span<const Vec2> waypoints, bool stop,
                std::span<const Body> bodies, const FlightRules& rules) {
  const Vec2 position = flyer.motion.position;
  const double speed = course_speed(flyer, from, waypoints, stop, rules);
  // Something is in the way, so the next waypoint matters and the line to it does not.
  if (find_obstacle(position, waypoints.front(), bodies, rules) != nullptr) {
    return fly_to(flyer, waypoints.front(), {}, false, bodies, rules, speed);
  }
  const Vec2 aim = point_ahead(flyer, from, waypoints, rules);
  const bool clear = find_obstacle(position, aim, bodies, rules) == nullptr;
  return fly_to(flyer, clear ? aim : waypoints.front(), {}, false, bodies, rules, speed);
}

bool has_passed(const Flyer& flyer, Vec2 from, Vec2 waypoint, Vec2 after,
                const FlightRules& rules) {
  const Vec2 beyond = flyer.motion.position - waypoint;
  if (length(beyond) < rules.arrival_distance) return true;
  const Vec2 before = direction(waypoint - from, {});
  if (dot(beyond, before) > 0.0) return true;
  // Close by, a ship that cuts the corner is done once it is past the line that halves the corner.
  return length(beyond) < look_ahead(flyer, rules) &&
         dot(beyond, before + direction(after - waypoint, {})) > 0.0;
}

Vec2 fly_orbit(const Flyer& flyer, const OrbitOrder& orbit, const Body& body,
               const FlightRules& rules) {
  const Vec2 offset = flyer.motion.position - body.position;
  const double distance = length(offset);
  const Vec2 outward = direction(offset);
  const double braking = rules.braking_share * flyer.max_acceleration;

  const double error = orbit.radius - distance;
  const double climb =
      std::copysign(std::min({flyer.cruise_speed, std::sqrt(2.0 * braking * std::abs(error)),
                              std::abs(error) / rules.response_seconds}),
                    error);
  // Gravity alone turns the flyer along the circle, so a settled orbit needs almost no thrust.
  const Vec2 wanted_velocity =
      left_of(outward) * (orbit.turn * circular_orbit_speed(body.mu, distance)) + outward * climb;
  return correct_velocity(flyer, wanted_velocity, rules);
}

Vec2 keep_safe(const Flyer& flyer, Vec2 wanted, std::span<const Body> bodies,
               const FlightRules& rules) {
  const double engines = flyer.max_acceleration;
  wanted = limited(wanted, engines);
  for (const Body& body : bodies) {
    const double limit = safe_radius(body, rules);
    const Vec2 offset = flyer.motion.position - body.position;
    const Vec2 outward = direction(offset);
    const double descent = -dot(flyer.motion.velocity, outward);
    if (descent <= 0.0 && length(offset) > limit) continue;

    const double spare = kSafetyShare * (engines - body.mu / (limit * limit));
    const double height = std::max(0.0, length(offset) - limit);
    const double override_share = override_strength(descent, std::sqrt(2.0 * spare * height));
    wanted = wanted * (1.0 - override_share) + outward * (engines * override_share);
  }
  return wanted;
}

Vec2 keep_inside(const Flyer& flyer, Vec2 wanted, std::span<const Body> bodies,
                 const FlightRules& rules) {
  wanted = limited(wanted, flyer.max_acceleration);
  // Stops short of the boundary, because touching it counts as leaving.
  const Room room = room_inside(bodies, flyer.motion.position, rules.boundary_margin);
  const double speed = dot(flyer.motion.velocity, room.outward);
  if (speed <= 0.0) return wanted;
  const double max_speed = std::sqrt(2.0 * kSafetyShare * flyer.max_acceleration * room.distance);
  const double override_share = override_strength(speed, max_speed);
  return wanted * (1.0 - override_share) - room.outward * (flyer.max_acceleration * override_share);
}

bool can_stay_safe(double max_acceleration, const Body& body, const FlightRules& rules) {
  constexpr double kMargin = 1.2;
  const double limit = safe_radius(body, rules);
  return max_acceleration > kMargin * body.mu / (limit * limit);
}

bool far_apart(const Body& a, const Body& b, const FlightRules& rules) {
  return length(a.position - b.position) >
         2.0 * (course_radius(a, rules) + course_radius(b, rules));
}

std::size_t strongest_body(std::span<const Body> bodies, Vec2 position) {
  const auto pull = [&](const Body& body) {
    const Vec2 offset = position - body.position;
    return body.mu / dot(offset, offset);
  };
  return static_cast<std::size_t>(std::ranges::max_element(bodies, {}, pull) - bodies.begin());
}

bool blocks_line(const Body& body, Vec2 from, Vec2 to) {
  return distance_to_segment(body.position, from, to) < body.radius;
}

}  // namespace sim
