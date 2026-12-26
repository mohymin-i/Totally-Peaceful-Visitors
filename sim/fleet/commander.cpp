#include "sim/fleet/commander.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace sim {
namespace {

// Closest enemy that is worth attention, judging worn and damaged ships as closer than they are.
std::optional<ShipId> choose_prey(const Battle& battle, const Ship& hunter, double max_distance,
                                  Vec2 center) {
  std::optional<ShipId> best;
  double best_cost = 0.0;
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const Ship& other = battle.ships()[i];
    if (!other.active() || other.side == hunter.side || !other.can_maneuver()) continue;
    if (length(other.motion.position - center) > max_distance) continue;
    const double distance = length(other.motion.position - hunter.motion.position);
    const double cost =
        distance * (0.5 + 0.25 * other.hull_fraction() + 0.25 * other.power_fraction());
    if (!best || cost < best_cost) {
      best = ShipId{i};
      best_cost = cost;
    }
  }
  return best;
}

bool has_party_aboard(const Battle& battle, ShipId from) {
  return std::ranges::any_of(battle.boarding_parties(),
                             [&](const BoardingParty& party) { return party.from == from; });
}

// Nearest helpless enemy worth seizing, within `max_distance`.
std::optional<ShipId> choose_prize(const Battle& battle, const Ship& ship, double max_distance) {
  std::optional<ShipId> best;
  double best_distance = max_distance;
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const Ship& other = battle.ships()[i];
    if (other.side == ship.side || other.status != ShipStatus::kDisabled) continue;
    const double distance = length(other.motion.position - ship.motion.position);
    if (distance < best_distance) {
      best = ShipId{i};
      best_distance = distance;
    }
  }
  return best;
}

bool party_heading_for(const Battle& battle, ShipId target) {
  return std::ranges::any_of(battle.boarding_parties(),
                             [&](const BoardingParty& party) { return party.target == target; });
}

}  // namespace

void Commander::update(Battle& battle) {
  const auto interval = std::max<std::int64_t>(
      1, std::llround(rules_.decision_seconds / battle.rules().tick_seconds));
  if (battle.tick() % interval != 0) return;
  withdrawing_.resize(battle.ships().size(), false);
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const Ship& ship = battle.ships()[i];
    if (ship.side != side_ || !ship.active()) continue;
    command_fighters(battle, {i});
    if (ship.can_maneuver()) command_ship(battle, {i});
  }
}

void Commander::command_fighters(Battle& battle, ShipId id) const {
  const Ship& ship = battle.ship(id);
  const auto near = [&](Vec2 position, double distance) {
    return length(position - ship.motion.position) < distance;
  };
  // Send one swarm at a time, and only from a well-stocked hangar, so some always stay to defend.
  const bool already_out =
      std::ranges::any_of(battle.swarms(), [&](const Swarm& swarm) { return swarm.home == id; });
  if (already_out || ship.fighters < ship.ship_class.fighters * rules_.strike_share) return;

  const bool under_attack = std::ranges::any_of(battle.swarms(), [&](const Swarm& swarm) {
    return battle.ship(swarm.home).side != side_ && !swarm.returning &&
           near(swarm.motion.position, rules_.intercept_distance);
  });
  if (under_attack) {
    battle.submit(LaunchFighters{id, id, rules_.strike_share});
    return;
  }
  const auto target = battle.nearest_active_enemy(ship);
  if (target && near(battle.ship(*target).motion.position, rules_.strike_distance)) {
    battle.submit(LaunchFighters{id, *target, rules_.strike_share});
  }
}

void Commander::command_ship(Battle& battle, ShipId id) {
  const Ship& ship = battle.ship(id);

  // The ship must stay close until its party reports back.
  if (has_party_aboard(battle, id)) return;

  if (plan_ == Plan::kRaid &&
      (ship.hull_fraction() < rules_.leave_hull || battle.seconds() > rules_.leave_seconds)) {
    leave(battle, id);
    return;
  }

  // Board anything that is helpless and close, since that is worth more than sinking it.
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    if (!party_heading_for(battle, {i}) &&
        battle.submit(SendBoardingParty{id, {i}}) == CommandResult::kAccepted) {
      return;
    }
  }

  // Rotate worn ships out one after another.
  if (ship.power_fraction() < rules_.withdraw_power && can_rest(battle, id)) {
    withdrawing_[id.index] = true;
  }
  if (ship.power_fraction() > rules_.return_power) withdrawing_[id.index] = false;
  if (withdrawing_[id.index]) {
    withdraw(battle, id);
    return;
  }

  const Vec2 center = battle.objective() ? battle.ship(*battle.objective()).motion.position
                                         : battle.bodies().front().position;
  // Seize helpless ships while no working enemy is close enough to interfere.
  const auto nearest = battle.nearest_active_enemy(ship);
  const bool interference =
      nearest && battle.ship(*nearest).can_maneuver() &&
      length(battle.ship(*nearest).motion.position - ship.motion.position) < rules_.guard_radius;
  if (ship.boarding_craft > 0 && !interference) {
    if (const auto prize = choose_prize(battle, ship, rules_.prize_distance)) {
      battle.submit(SetTarget{id, std::nullopt});
      battle.submit(HoldRange{id, *prize, battle.rules().boarding.range / 2.0});
      return;
    }
  }

  std::optional<ShipId> prey;
  if (plan_ == Plan::kGuard) {
    // Reinforcements arrive to hunt, so they ignore the guard radius.
    const bool hunting = ship.arrives_at_seconds > 0.0;
    prey = choose_prey(battle, ship,
                       hunting ? std::numeric_limits<double>::infinity() : rules_.guard_radius,
                       center);
  } else {
    // Deal with nearby guards first, then go for the station.
    prey = choose_prey(battle, ship, ship.ship_class.longest_range(), ship.motion.position);
    if (!prey) {
      if (battle.objective_taken()) {
        leave(battle, id);
        return;
      }
      prey = battle.objective();
    }
  }

  if (prey) {
    battle.submit(SetTarget{id, prey});
    battle.submit(
        HoldRange{id, *prey, ship.ship_class.longest_range() * rules_.engage_range_share});
  } else {
    battle.submit(SetTarget{id, std::nullopt});
    // An orbit is steadier, but circles whatever body is strongest here. Far from the station that
    // could be a moon, so return first.
    constexpr double kNearStation = 40.0;
    if (battle.objective() && length(center - ship.motion.position) > kNearStation) {
      battle.submit(HoldRange{id, *battle.objective(), kNearStation / 2.0});
    } else {
      battle.submit(HoldOrbit{id, length(center - battle.bodies().front().position)});
    }
  }
}

bool Commander::can_rest(const Battle& battle, ShipId id) const {
  int holding = 0;
  int own = 0;
  int enemies = 0;
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const Ship& other = battle.ships()[i];
    if (!other.active() || !other.can_maneuver()) continue;
    ++(other.side == side_ ? own : enemies);
    if (i != id.index && other.side == side_ && !withdrawing_[i] && !other.shields_down) ++holding;
  }
  return holding >= 2 && own <= enemies;
}

void Commander::leave(Battle& battle, ShipId id) const {
  battle.submit(RecallFighters{id});
  battle.submit(
      SetCourse{id, {battle.nearest_exit(battle.ship(id).motion.position)}, std::nullopt});
}

void Commander::withdraw(Battle& battle, ShipId id) const {
  const Ship& ship = battle.ship(id);
  const auto nearest = battle.nearest_active_enemy(ship);
  if (!nearest) return;
  battle.submit(SetTarget{id, std::nullopt});
  battle.submit(HoldRange{id, *nearest, rules_.withdraw_distance});
}

}  // namespace sim
