// The parts of Battle that track the objective and the worth of ships.

#include <algorithm>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/points.hpp"

namespace sim {

bool Battle::target_taken() const {
  if (!objective_target()) return false;
  const ShipStatus status = ships_[objective_target()->index].status;
  return status == ShipStatus::kDisabled || status == ShipStatus::kSeized ||
         status == ShipStatus::kSurrendered || status == ShipStatus::kMutinied;
}

bool Battle::target_doomed() const {
  return objective_target() && ships_[objective_target()->index].air_lost;
}

bool Battle::any_near_target(Side side) const {
  const Vec2 target = ships_[objective_->target->index].motion.position;
  return std::ranges::any_of(ships_, [&](const Ship& ship) {
    return ship.side == side && ship.active() && ship.can_maneuver() &&
           length(ship.motion.position - target) <= objective_->hold_radius;
  });
}

bool Battle::hold_contested() const {
  return objective_ && objective_->kind == ObjectiveKind::kTake && target_taken() && !secured_ &&
         any_near_target(Side::kEnemy);
}

void Battle::update_objective() {
  if (!objective_ || secured_) return;
  if (objective_->kind == ObjectiveKind::kTake) {
    // The clock stops, but does not go back, while nobody is there or an enemy is.
    if (!target_taken() || !any_near_target(Side::kPlayer) || hold_contested()) return;
    held_seconds_ += rules_.tick_seconds;
    secured_ = held_seconds_ >= objective_->hold_seconds;
  } else if (objective_->kind == ObjectiveKind::kProtect) {
    const ShipStatus status = ships_[objective_->target->index].status;
    secured_ = seconds() >= objective_->until_seconds && !target_doomed() &&
               (status == ShipStatus::kActive || status == ShipStatus::kDeparted);
  } else if (objective_->kind == ObjectiveKind::kWound) {
    // Once done it stays done, although repairs give ships some of their points back.
    secured_ = points_lost(Side::kEnemy) >= objective_->share;
  }
}

ObjectiveStatus Battle::objective_status() const {
  if (!objective_) return ObjectiveStatus::kPending;
  const auto met_if = [](bool met) {
    return met ? ObjectiveStatus::kMet : ObjectiveStatus::kPending;
  };
  const auto target_is = [this](ShipStatus status) {
    return ships_[objective_->target->index].status == status;
  };
  switch (objective_->kind) {
    case ObjectiveKind::kDestroy:
      return met_if(target_is(ShipStatus::kDestroyed) || target_is(ShipStatus::kSeized));
    case ObjectiveKind::kProtect:
      if (secured_) return ObjectiveStatus::kMet;
      return target_is(ShipStatus::kDestroyed) || target_taken() || target_doomed()
                 ? ObjectiveStatus::kFailed
                 : ObjectiveStatus::kPending;
    case ObjectiveKind::kDefeat:
      return met_if(std::ranges::none_of(ships_, [](const Ship& ship) {
        return ship.side == Side::kEnemy &&
               (ship.active() || ship.status == ShipStatus::kNotArrived);
      }));
    case ObjectiveKind::kWound:
      return met_if(secured_);
    case ObjectiveKind::kTake: {
      // Nobody is left to keep it. If it was held first, the score still counts it in part.
      if (target_is(ShipStatus::kDestroyed) || fleet_lost()) return ObjectiveStatus::kFailed;
      return met_if(secured_);
    }
  }
  return ObjectiveStatus::kPending;
}

bool Battle::held_without_survivors() const {
  return objective_ && objective_->kind == ObjectiveKind::kTake && secured_ && target_taken() &&
         fleet_lost();
}

double Battle::points(ShipId id) const {
  double fighters_out = 0.0;
  for (const Swarm& swarm : swarms_) {
    if (swarm.home == id) fighters_out += swarm.fighters;
  }
  return current_points(ships_[id.index], fighters_out, rules_.points);
}

double Battle::points_lost(Side side) const {
  double full = 0.0;
  double left = 0.0;
  for (const Ship& ship : ships_) {
    if (ship.side != side) continue;
    full += full_points(ship.ship_class, rules_.points);
    left += points(id_of(ship));
  }
  // Fighters can land on another ship, so guard against a rounding error below zero.
  return full > 0.0 ? std::max(0.0, 1.0 - left / full) : 0.0;
}

}  // namespace sim
