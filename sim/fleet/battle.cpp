#include "sim/fleet/battle.hpp"

#include <bit>
#include <cmath>

namespace sim {

Battle::Battle(const Scenario& scenario, Random& random)
    : tick_seconds_(scenario.tick_seconds), bodies_(scenario.bodies) {
  const double scatter = scenario.start_scatter;
  for (const ShipSetup& setup : scenario.ships) {
    Ship ship{setup.name, setup.ship_class, setup.motion, {}, false};
    ship.motion.position.x += random.uniform(-scatter, scatter);
    ship.motion.position.y += random.uniform(-scatter, scatter);
    ships_.push_back(ship);
  }
}

CommandResult Battle::submit(const Command& command) {
  return std::visit([this](const auto& specific) { return apply(specific); }, command);
}

CommandResult Battle::apply(const Burn& burn) {
  if (burn.ship.index >= ships_.size()) return CommandResult::kUnknownShip;
  if (!std::isfinite(burn.velocity_change.x) || !std::isfinite(burn.velocity_change.y)) {
    return CommandResult::kInvalidValue;
  }
  Ship& ship = ships_[burn.ship.index];
  if (ship.destroyed) return CommandResult::kShipDestroyed;
  ship.burn_remaining = burn.velocity_change;
  return CommandResult::kAccepted;
}

void Battle::step() {
  for (Ship& ship : ships_) {
    if (!ship.destroyed) step_ship(ship);
  }
  ++tick_;
}

void Battle::step_ship(Ship& ship) const {
  Vec2 acceleration;
  for (const Body& body : bodies_) {
    const Vec2 offset{ship.motion.position.x - body.position.x,
                      ship.motion.position.y - body.position.y};
    // Checked before gravity, which is undefined at a body's center.
    if (std::hypot(offset.x, offset.y) <= body.radius) {
      ship.destroyed = true;
      return;
    }
    const Vec2 gravity = gravity_acceleration(offset, body.mu);
    acceleration.x += gravity.x;
    acceleration.y += gravity.y;
  }

  const double remaining = std::hypot(ship.burn_remaining.x, ship.burn_remaining.y);
  if (remaining > 0.0) {
    const double available = ship.ship_class.max_acceleration * tick_seconds_;
    const double fraction = remaining <= available ? 1.0 : available / remaining;
    const Vec2 delivered{ship.burn_remaining.x * fraction, ship.burn_remaining.y * fraction};
    acceleration.x += delivered.x / tick_seconds_;
    acceleration.y += delivered.y / tick_seconds_;
    ship.burn_remaining.x -= delivered.x;
    ship.burn_remaining.y -= delivered.y;
  }

  ship.motion = step_motion(ship.motion, acceleration, tick_seconds_);
}

std::uint64_t Battle::state_hash() const {
  std::uint64_t hash = 0xCBF29CE484222325ULL;  // FNV-1a, applied to 64-bit words.
  const auto add = [&hash](std::uint64_t word) { hash = (hash ^ word) * 0x100000001B3ULL; };
  const auto add_vec2 = [&add](Vec2 value) {
    add(std::bit_cast<std::uint64_t>(value.x));
    add(std::bit_cast<std::uint64_t>(value.y));
  };
  add(static_cast<std::uint64_t>(tick_));
  for (const Ship& ship : ships_) {
    add_vec2(ship.motion.position);
    add_vec2(ship.motion.velocity);
    add_vec2(ship.burn_remaining);
    add(ship.destroyed ? 1 : 0);
  }
  return hash;
}

}  // namespace sim
