// The parts of Battle that run fighter swarms.

#include <algorithm>
#include <cmath>
#include <utility>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/gunnery.hpp"

namespace sim {

CommandResult Battle::apply(const LaunchFighters& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  if (command.target.index >= ships_.size() || !ships_[command.target.index].active()) {
    return CommandResult::kInvalidTarget;
  }
  if (!(command.share > 0.0 && command.share <= 1.0)) return CommandResult::kInvalidValue;
  Ship& ship = ships_[command.ship.index];
  if (ship.rearm_seconds > 0.0) return CommandResult::kFightersRearming;
  const double count = std::min(ship.fighters, std::ceil(ship.fighters * command.share));
  if (count < 1.0) return CommandResult::kNoFighters;
  ship.fighters -= count;
  swarms_.push_back({command.ship, command.target, count, ship.motion,
                     rules_.fighters.endurance_seconds, false, false});
  pending_events_.push_back({EventKind::kFightersLaunched, command.ship, command.target});
  return result;
}

CommandResult Battle::apply(const RecallFighters& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  bool any = false;
  for (Swarm& swarm : swarms_) {
    if (swarm.home != command.ship) continue;
    swarm.returning = true;
    any = true;
  }
  return any ? result : CommandResult::kNoFighters;
}

bool Battle::can_continue(const Swarm& swarm) const {
  return !swarm.returning && swarm.endurance_seconds > 0.0 && ships_[swarm.target.index].active();
}

// Where a swarm can land: its own ship, or the nearest friendly one if that is gone.
std::optional<ShipId> Battle::find_carrier(const Swarm& swarm) const {
  if (ships_[swarm.home.index].active()) return swarm.home;
  std::optional<ShipId> nearest;
  double nearest_distance = 0.0;
  for (const Ship& ship : ships_) {
    if (!ship.active() || ship.side != ships_[swarm.home.index].side) continue;
    const double distance = length(ship.motion.position - swarm.motion.position);
    if (!nearest || distance < nearest_distance) {
      nearest = id_of(ship);
      nearest_distance = distance;
    }
  }
  return nearest;
}

void Battle::steer_swarm(Swarm& swarm) const {
  const FighterRules& rules = rules_.fighters;
  const Ship& anchor = ships_[swarm.target.index];
  Vec2 goal = anchor.motion.position;
  Vec2 goal_velocity = anchor.motion.velocity;
  if (!swarm.returning && anchor.side == ships_[swarm.home.index].side) {
    // Guarding: meet the closest enemy fighters that come near the guarded ship.
    double closest = rules.guard_distance;
    for (const Swarm& other : swarms_) {
      if (ships_[other.home.index].side == anchor.side) continue;
      const double distance = length(other.motion.position - anchor.motion.position);
      if (distance < closest) {
        closest = distance;
        goal = other.motion.position;
        goal_velocity = other.motion.velocity;
      }
    }
  }
  const Flyer flyer{swarm.motion, rules.acceleration, rules.speed};
  Vec2 acceleration = fly_to(flyer, safe_goal(goal, bodies_, rules_.flight), goal_velocity, true,
                             bodies_, rules_.flight);
  acceleration = keep_safe(flyer, acceleration, bodies_, rules_.flight);
  for (const Body& body : bodies_) {
    acceleration =
        acceleration + gravity_acceleration(swarm.motion.position - body.position, body.mu);
  }
  swarm.motion = step_motion(swarm.motion, acceleration, rules_.tick_seconds);
}

void Battle::fight_with_swarms() {
  const FighterRules& rules = rules_.fighters;
  const double dt = rules_.tick_seconds;
  const auto side_of = [this](const Swarm& swarm) { return ships_[swarm.home.index].side; };
  // Collected first and applied together, so the order of swarms gives no advantage.
  std::vector<double> losses(swarms_.size(), 0.0);

  // Shares one defender's fire evenly between every enemy swarm in reach. The rate is fixed, so
  // sending more fighters at once overwhelms the defense.
  const auto shoot_down = [&](Vec2 from, double reach, Side side, double rate) {
    std::vector<std::size_t> in_reach;
    for (std::size_t i = 0; i < swarms_.size(); ++i) {
      if (side_of(swarms_[i]) != side && length(swarms_[i].motion.position - from) <= reach) {
        in_reach.push_back(i);
      }
    }
    for (const std::size_t i : in_reach) {
      losses[i] += rate * dt * random_.uniform(0.5, 1.5) / static_cast<double>(in_reach.size());
    }
    return !in_reach.empty();
  };

  for (const Ship& ship : ships_) {
    if (!ship.active()) continue;
    shoot_down(ship.motion.position, rules.anti_aircraft_range, ship.side,
               air_defense(ship, rules));
  }
  std::vector<std::pair<ShipId, double>> strikes;
  for (Swarm& swarm : swarms_) {
    swarm.fighting = shoot_down(swarm.motion.position, rules.dogfight_range, side_of(swarm),
                                rules.dogfight_rate * swarm.fighters);
    const Ship& target = ships_[swarm.target.index];
    // Fighters in a dogfight cannot also attack a ship.
    if (swarm.fighting || !can_continue(swarm) || target.side == side_of(swarm)) continue;
    if (length(target.motion.position - swarm.motion.position) > rules.strike_range) continue;
    swarm.fighting = true;
    strikes.emplace_back(swarm.target, rules.damage_per_second * swarm.fighters * dt);
  }
  for (const auto& [target, amount] : strikes) {
    // Another swarm may have disabled the target this tick. Fighters never finish off a wreck.
    ships_[target.index].quiet_seconds = 0.0;
    if (ships_[target.index].active()) damage(target, amount, rules.effects);
  }
  for (std::size_t i = 0; i < swarms_.size(); ++i) swarms_[i].fighters -= losses[i];
}

void Battle::update_fighters() {
  for (Ship& ship : ships_) {
    ship.rearm_seconds = std::max(0.0, ship.rearm_seconds - rules_.tick_seconds);
  }
  for (Swarm& swarm : swarms_) {
    swarm.endurance_seconds -= rules_.tick_seconds;
    if (!can_continue(swarm)) {
      swarm.returning = true;
      if (const auto carrier = find_carrier(swarm)) swarm.target = swarm.home = *carrier;
    }
    steer_swarm(swarm);
  }
  fight_with_swarms();

  std::erase_if(swarms_, [this](const Swarm& swarm) {
    Ship& home = ships_[swarm.home.index];
    // Nowhere left to land also means the fighters are gone.
    if (swarm.fighters < 1.0 || (swarm.returning && !home.active())) {
      events_.push_back({EventKind::kFightersLost, swarm.home, swarm.home});
      return true;
    }
    if (!swarm.returning ||
        length(home.motion.position - swarm.motion.position) > rules_.fighters.strike_range) {
      return false;
    }
    home.fighters += swarm.fighters;
    home.rearm_seconds = rules_.fighters.rearm_seconds;
    events_.push_back({EventKind::kFightersLanded, swarm.home, swarm.home});
    return true;
  });
}

}  // namespace sim
