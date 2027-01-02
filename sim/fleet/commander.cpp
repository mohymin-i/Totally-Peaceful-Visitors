#include "sim/fleet/commander.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "sim/fleet/surrender.hpp"

namespace sim {
namespace {

// Closest enemy that is worth attention, judging worn and damaged ships as closer than they are.
std::optional<ShipId> choose_prey(const Battle& battle, const Ship& hunter, double max_distance,
                                  Vec2 center, double focus_fire) {
  std::optional<ShipId> best;
  double best_cost = 0.0;
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const Ship& other = battle.ships()[i];
    if (!other.active() || other.side == hunter.side || !other.can_maneuver()) continue;
    if (length(other.motion.position - center) > max_distance) continue;
    const double distance = length(other.motion.position - hunter.motion.position);
    const auto allies = std::ranges::count_if(battle.ships(), [&](const Ship& ally) {
      return &ally != &hunter && ally.active() && ally.side == hunter.side &&
             ally.target == ShipId{i};
    });
    const double cost = distance *
                        (0.5 + 0.25 * other.hull_fraction() + 0.25 * other.power_fraction()) /
                        (1.0 + focus_fire * static_cast<double>(allies));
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
    const bool helpless = other.present() && !other.active() && other.status != ShipStatus::kSeized;
    if (other.side == ship.side || !helpless) continue;
    const double distance = length(other.motion.position - ship.motion.position);
    if (distance < best_distance) {
      best = ShipId{i};
      best_distance = distance;
    }
  }
  return best;
}

// Whether a ship should pull back, because it can no longer hurt or outlast an enemy, or because
// its crew is close to breaking.
bool crippled(const Ship& ship, const CommanderRules& rules) {
  return ship.failed[Gauge::kGuns] || ship.failed[Gauge::kReactor] || ship.failed[Gauge::kAir] ||
         ship.gauge_fraction(Gauge::kMorale) < rules.withdraw_morale;
}

// Whether an enemy that could board is close to a ship with too few defenders.
bool fears_boarding(const Battle& battle, const Ship& ship, const CommanderRules& rules) {
  return ship.gauge_fraction(Gauge::kDefenders) < rules.arm_defenders &&
         std::ranges::any_of(battle.ships(), [&](const Ship& other) {
           return other.side != ship.side && other.active() && other.boarding_craft > 0 &&
                  length(other.motion.position - ship.motion.position) < rules.arm_distance;
         });
}

bool party_heading_for(const Battle& battle, ShipId target) {
  return std::ranges::any_of(battle.boarding_parties(),
                             [&](const BoardingParty& party) { return party.target == target; });
}

// Whether the station the battle is about could shoot at `ship`.
bool under_station_guns(const Battle& battle, const Ship& ship) {
  if (!battle.objective_target()) return false;
  const Ship& station = battle.ship(*battle.objective_target());
  return station.active() && station.side != Side::kPlayer &&
         length(ship.motion.position - station.motion.position) <
             station.ship_class.longest_range();
}

// Whether a raider should wait outside the station's reach instead of going after `prey`.
bool should_lure(const Battle& battle, const Ship& ship, std::optional<ShipId> prey,
                 double lure_reach) {
  if (lure_reach <= 0.0 || !battle.objective_target() ||
      !battle.ship(*battle.objective_target()).active()) {
    return false;
  }
  const bool guarded = std::ranges::any_of(battle.ships(), [&](const Ship& other) {
    return other.active() && other.side != ship.side && other.can_maneuver();
  });
  if (!guarded) return false;
  const Ship& station = battle.ship(*battle.objective_target());
  const double cover = station.ship_class.longest_range() * lure_reach;
  const auto covered = [&](const Ship& other) {
    return length(other.motion.position - station.motion.position) < cover;
  };
  return covered(ship) || !prey || covered(battle.ship(*prey));
}

}  // namespace

void Commander::assign(ShipId id, Plan plan) {
  if (own_plans_.size() <= id.index) own_plans_.resize(id.index + 1);
  own_plans_[id.index] = plan;
}

Plan Commander::plan_for(ShipId id) const {
  return id.index < own_plans_.size() ? own_plans_[id.index].value_or(plan_) : plan_;
}

void Commander::update(Battle& battle) {
  const auto interval = std::max<std::int64_t>(
      1, std::llround(rules_for(battle).decision_seconds / battle.rules().tick_seconds));
  if (battle.tick() % interval != 0) return;
  if (side_ == Side::kPlayer && battle.submit(EndBattle{}) == CommandResult::kAccepted) return;
  withdrawing_.resize(battle.ships().size(), false);
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const Ship& ship = battle.ships()[i];
    if (ship.side != side_ || !ship.active()) continue;
    if (battle.submit(QuellMutiny{{i}}) == CommandResult::kAccepted && !ship.active()) continue;
    if (side_ == Side::kEnemy && ship.quarter != enemy_gives_quarter(battle.standing())) {
      battle.submit(SetQuarter{{i}, !ship.quarter});
    }
    command_fighters(battle, {i});
    if (fears_boarding(battle, ship, rules_for(battle))) battle.submit(ArmCrew{{i}});
    if (ship.can_maneuver()) command_ship(battle, {i});
  }
}

void Commander::command_fighters(Battle& battle, ShipId id) const {
  const CommanderRules& rules = rules_for(battle);
  const Ship& ship = battle.ship(id);
  const auto near = [&](Vec2 position, double distance) {
    return length(position - ship.motion.position) < distance;
  };
  // Send one swarm at a time, and only from a well-stocked hangar, so some always stay to defend.
  const bool already_out =
      std::ranges::any_of(battle.swarms(), [&](const Swarm& swarm) { return swarm.home == id; });
  if (already_out || ship.fighters < ship.ship_class.fighters * rules.strike_share) return;

  const bool under_attack = std::ranges::any_of(battle.swarms(), [&](const Swarm& swarm) {
    return battle.ship(swarm.home).side != side_ && !swarm.returning &&
           near(swarm.motion.position, rules.intercept_distance);
  });
  if (under_attack) {
    battle.submit(LaunchFighters{id, id, rules.strike_share});
    return;
  }
  const auto target = battle.nearest_active_enemy(ship);
  if (target && near(battle.ship(*target).motion.position, rules.strike_distance)) {
    battle.submit(LaunchFighters{id, *target, rules.strike_share});
  }
}

void Commander::command_ship(Battle& battle, ShipId id) {
  const CommanderRules& rules = rules_for(battle);
  const Ship& ship = battle.ship(id);
  const Plan plan = plan_for(id);

  // The ship must stay close until its party reports back.
  if (has_party_aboard(battle, id)) return;

  // Neither time nor damage is a reason to abandon a target that is nearly dealt with, unless an
  // enemy stands in the way or it has taken far too long.
  const bool disabled_target = side_ == Side::kPlayer && battle.target_taken();
  const bool holding = disabled_target && battle.objective()->kind == ObjectiveKind::kTake;
  const bool nearly_done = disabled_target && !battle.hold_contested();
  const bool raiding = plan == Plan::kRaid || plan == Plan::kRush;
  const bool may_give_up = raiding || (plan == Plan::kHunt && side_ == Side::kPlayer);
  // A ship without air is lost wherever it goes, so its vital crew might as well stay.
  const bool worn_out =
      !ship.air_lost && (ship.hull_fraction() < rules.leave_hull ||
                         (raiding && battle.seconds() > rules.leave_seconds));
  const bool too_late = battle.seconds() > rules.give_up_seconds;
  // Only a party that is still aboard keeps such a battle going.
  if (side_ == Side::kPlayer && battle.can_end()) return;
  if (mission_over(battle, plan) || (may_give_up && (too_late || (worn_out && !nearly_done)))) {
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

  // Rotate worn ships out one after another. Commanders who never rest do not stop for repairs.
  const bool needs_repairs = rules.withdraw_power > 0.0 && crippled(ship, rules);
  if ((needs_repairs || ship.power_fraction() < rules.withdraw_power) && can_rest(battle, id)) {
    withdrawing_[id.index] = true;
  }
  if ((ship.power_fraction() > rules.return_power && !needs_repairs) || ship.air_lost) {
    withdrawing_[id.index] = false;
  }
  if (withdrawing_[id.index]) {
    withdraw(battle, id);
    return;
  }
  battle.submit(SetShieldShare{id, rules.fight_shield_share});
  battle.submit(SetFacing{id, std::nullopt});

  const Vec2 center = battle.objective_target()
                          ? battle.ship(*battle.objective_target()).motion.position
                          : battle.bodies().front().position;
  // Seize helpless ships while no working enemy is close enough to interfere.
  const auto nearest = battle.nearest_active_enemy(ship);
  const bool interference =
      nearest && battle.ship(*nearest).can_maneuver() &&
      length(battle.ship(*nearest).motion.position - ship.motion.position) < rules.guard_radius;
  // A prize can wait until the target is held, and is not worth sailing under a station's guns for.
  if (ship.boarding_craft > 0 && !interference && !holding) {
    const auto prize = choose_prize(battle, ship, rules.prize_distance);
    if (prize && !(plan == Plan::kRaid && under_station_guns(battle, battle.ship(*prize)))) {
      battle.submit(SetTarget{id, std::nullopt});
      battle.submit(HoldRange{id, *prize, battle.rules().boarding.range / 2.0});
      return;
    }
  }

  std::optional<ShipId> prey;
  constexpr double kAnywhere = std::numeric_limits<double>::infinity();
  if (plan == Plan::kGuard) {
    // Reinforcements arrive to hunt, so they ignore the guard radius.
    const bool hunting = ship.arrives_at_seconds > 0.0;
    prey = choose_prey(battle, ship, hunting ? kAnywhere : rules.guard_radius, center,
                       rules.focus_fire);
  } else if (plan == Plan::kHunt) {
    prey = choose_prey(battle, ship, kAnywhere, center, rules.focus_fire);
    // Stations cannot maneuver and are not prey, so finish with whatever still works.
    if (!prey) prey = battle.nearest_active_enemy(ship);
  } else {
    // Deal with nearby guards first, then go for the target.
    if (plan == Plan::kRaid || holding) {
      prey = choose_prey(battle, ship, ship.ship_class.longest_range(), ship.motion.position,
                         rules.focus_fire);
    }
    if (!prey && holding) {
      battle.submit(SetTarget{id, std::nullopt});
      battle.submit(
          HoldRange{id, *battle.objective_target(), battle.objective()->hold_radius / 2.0});
      return;
    }
    if (!prey) prey = battle.objective_target();
  }

  if (plan == Plan::kRaid && should_lure(battle, ship, prey, rules.lure_reach)) {
    const double reach = battle.ship(*battle.objective_target()).ship_class.longest_range();
    battle.submit(SetTarget{id, prey == battle.objective_target() ? std::nullopt : prey});
    battle.submit(HoldRange{id, *battle.objective_target(), reach * rules.lure_reach});
  } else if (prey) {
    battle.submit(SetTarget{id, prey});
    const double share =
        prey == battle.objective_target() ? rules.siege_range_share : rules.engage_range_share;
    battle.submit(HoldRange{id, *prey, ship.ship_class.longest_range() * share});
  } else {
    battle.submit(SetTarget{id, std::nullopt});
    // An orbit is steadier, but circles whatever body is strongest here. Far from the station that
    // could be a moon, so return first.
    constexpr double kNearStation = 40.0;
    if (battle.objective_target() && length(center - ship.motion.position) > kNearStation) {
      battle.submit(HoldRange{id, *battle.objective_target(), kNearStation / 2.0});
    } else {
      battle.submit(HoldOrbit{id, length(center - battle.bodies().front().position)});
    }
  }
}

bool Commander::can_rest(const Battle& battle, ShipId id) const {
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const Ship& other = battle.ships()[i];
    if (i != id.index && other.side == side_ && other.active() && other.can_maneuver() &&
        !withdrawing_[i] && !other.shields_down) {
      return true;
    }
  }
  return false;
}

bool Commander::mission_over(const Battle& battle, Plan plan) const {
  // The enemy only leaves if it came to raid. Otherwise it stays to drive the player off.
  return (side_ == Side::kPlayer || plan == Plan::kRaid) &&
         battle.objective_status() != ObjectiveStatus::kPending;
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
  const CommanderRules& rules = rules_for(battle);
  battle.submit(SetShieldShare{id, rules.withdraw_shield_share});
  battle.submit(SetTarget{id, std::nullopt});
  battle.submit(HoldRange{id, *nearest, rules.withdraw_distance});
  // A new course clears the facing, so this comes last.
  if (rules.guard_stern) {
    const Vec2 to_enemy = battle.ship(*nearest).motion.position - ship.motion.position;
    battle.submit(SetFacing{id, std::atan2(to_enemy.y, to_enemy.x)});
  }
}

Commander make_raider(Tactic tactic, CommanderRules rules) {
  switch (tactic) {
    case Tactic::kStandard:
      break;
    case Tactic::kNoRotation:
      rules.withdraw_power = 0.0;
      break;
    case Tactic::kBrawl:
      rules.lure_reach = 0.0;
      rules.siege_range_share = rules.engage_range_share;
      break;
    case Tactic::kRush:
      rules.siege_range_share = rules.rush_range_share;
      return {Side::kPlayer, Plan::kRush, rules};
  }
  return {Side::kPlayer, Plan::kRaid, rules};
}

}  // namespace sim
