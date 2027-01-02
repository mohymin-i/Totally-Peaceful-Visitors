#include "sim/fleet/battle.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "sim/fleet/condition.hpp"
#include "sim/fleet/gunnery.hpp"
#include "sim/fleet/points.hpp"

namespace sim {
namespace {

constexpr int kOutlinePoints = 180;

}  // namespace

Battle::Battle(const Scenario& scenario, Random random)
    : rules_(scenario.rules),
      bodies_(scenario.bodies),
      outline_(boundary_outline(scenario.bodies, kOutlinePoints)),
      objective_(scenario.objective),
      standing_(scenario.standing),
      start_opinion_(scenario.standing.opinion),
      random_(random),
      boarding_seed_(random_.next()) {
  const double scatter = scenario.start_scatter;
  for (ShipSetup setup : scenario.ships) {
    // Stations keep their exact position, because scatter would disturb their orbit.
    if (setup.ship_class.max_acceleration > 0.0) {
      setup.motion.position.x += random_.uniform(-scatter, scatter);
      setup.motion.position.y += random_.uniform(-scatter, scatter);
    }
    add(setup);
  }
}

void Battle::add(const ShipSetup& setup) {
  Ship ship;
  ship.name = setup.name;
  ship.side = setup.side;
  ship.ship_class = setup.ship_class;
  ship.motion = setup.motion;
  ship.heading = angle_difference(0.0, setup.heading);  // Within half a turn either way.
  ship.arrives_at_seconds = setup.arrives_at_seconds;
  ship.status = setup.arrives_at_seconds > 0.0 ? ShipStatus::kNotArrived : ShipStatus::kActive;
  const ShipCondition condition = setup.condition.value_or(new_condition(setup.ship_class));
  ship.hull = condition.hull;
  ship.gauges = condition.gauges;
  ship.population = condition.population;
  ship.boarding_craft = condition.boarding_craft;
  ship.fighters = condition.fighters;
  ship.power = setup.ship_class.power_capacity;
  for (const Gauge gauge : kGauges) {
    // Anything too worn to restart does not work at the start either.
    ship.failed[gauge] = ship.ship_class.gauges[gauge] > 0.0 &&
                         ship.gauge_fraction(gauge) < restart_share(gauge, rules_);
  }
  ship.reloads.assign(setup.ship_class.batteries.size(), 0.0);
  ship.hold_position = ship.motion.position;
  start_points_.push_back(current_points(ship, 0.0, rules_.points));
  ships_.push_back(ship);
}

void Battle::expect(const ShipSetup& setup) {
  add(setup);
  // Even if it is due already, so that its arrival is reported like any other.
  ships_.back().status = ShipStatus::kNotArrived;
}

// --- Commands ---

CommandResult Battle::submit(const Command& command) {
  const auto reported = static_cast<std::ptrdiff_t>(events_.size());
  const CommandResult result =
      std::visit([this](const auto& specific) { return apply(specific); }, command);
  // The events of the last step are already known, so new ones wait for the next.
  pending_events_.insert(pending_events_.end(), events_.begin() + reported, events_.end());
  events_.erase(events_.begin() + reported, events_.end());
  return result;
}

CommandResult Battle::check_ship(ShipId ship) const {
  if (ship.index >= ships_.size()) return CommandResult::kUnknownShip;
  return ships_[ship.index].active() ? CommandResult::kAccepted : CommandResult::kShipNotInAction;
}

CommandResult Battle::check_maneuver(ShipId ship) const {
  const CommandResult result = check_ship(ship);
  if (result != CommandResult::kAccepted) return result;
  if (!ships_[ship.index].can_maneuver()) return CommandResult::kCannotManeuver;
  return ships_[ship.index].under_control() ? result : CommandResult::kEnginesFailed;
}

CommandResult Battle::apply(const EndBattle&) {
  if (!objective_ || objective_status() == ObjectiveStatus::kPending) {
    return CommandResult::kNotDecided;
  }
  if (objective_->must_withdraw) return CommandResult::kMustWithdraw;
  const bool party_aboard = std::ranges::any_of(parties_, [this](const BoardingParty& party) {
    return ships_[party.from.index].side == Side::kPlayer;
  });
  if (party_aboard) return CommandResult::kPartyAboard;
  // Crews now have all the time they need for the repairs they can make without a dock. Otherwise it
  // would pay to wait for them before ending the battle.
  for (Ship& ship : ships_) {
    if (ship.side != Side::kPlayer || !ship.active() || ship.air_lost) continue;
    for (const Gauge gauge : kMachinery) {
      const double total = ship.ship_class.gauges[gauge];
      restore(ship, gauge, total, rules_.condition.repair_limit);
    }
  }
  ended_ = true;
  return CommandResult::kAccepted;
}

CommandResult Battle::apply(const SetCourse& command) {
  const CommandResult result = check_maneuver(command.ship);
  if (result != CommandResult::kAccepted) return result;
  const auto finite = [](Vec2 point) { return std::isfinite(point.x) && std::isfinite(point.y); };
  if (command.waypoints.empty() || !std::ranges::all_of(command.waypoints, finite) ||
      !std::isfinite(command.final_heading.value_or(0.0))) {
    return CommandResult::kInvalidValue;
  }
  CourseOrder course{command.waypoints, 0, command.final_heading,
                     ships_[command.ship.index].motion.position};
  for (Vec2& waypoint : course.waypoints) waypoint = safe_goal(waypoint, bodies_, rules_.flight);
  ships_[command.ship.index].order = course;
  ships_[command.ship.index].ordered_heading.reset();
  return result;
}

CommandResult Battle::apply(const HoldRange& command) {
  const CommandResult result = check_maneuver(command.ship);
  if (result != CommandResult::kAccepted) return result;
  if (command.target.index >= ships_.size() || command.target == command.ship ||
      !ships_[command.target.index].present()) {
    return CommandResult::kInvalidTarget;
  }
  if (!std::isfinite(command.range) || command.range <= 0.0) return CommandResult::kInvalidValue;
  ships_[command.ship.index].order = RangeOrder{command.target, command.range};
  ships_[command.ship.index].ordered_heading.reset();
  return result;
}

CommandResult Battle::apply(const HoldOrbit& command) {
  const CommandResult result = check_maneuver(command.ship);
  if (result != CommandResult::kAccepted) return result;
  if (!std::isfinite(command.radius) || command.radius <= 0.0) return CommandResult::kInvalidValue;
  Ship& ship = ships_[command.ship.index];
  ship.order = orbit_here(ship, command.radius);
  ship.ordered_heading.reset();
  return result;
}

CommandResult Battle::apply(const ClearOrder& command) {
  const CommandResult result = check_maneuver(command.ship);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  ship.order = std::monostate{};
  ship.ordered_heading.reset();
  ship.hold_position = ship.motion.position;
  return result;
}

CommandResult Battle::apply(const PullBack& command) {
  const CommandResult result = check_maneuver(command.ship);
  if (result != CommandResult::kAccepted) return result;
  ships_[command.ship.index].order = RetreatOrder{};
  ships_[command.ship.index].ordered_heading.reset();
  return result;
}

CommandResult Battle::apply(const CrashIntoPlanet& command) {
  const CommandResult result = check_maneuver(command.ship);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  ship.order = CrashOrder{strongest_body(bodies_, ship.motion.position)};
  return result;
}

CommandResult Battle::apply(const SetFacing& command) {
  const CommandResult result = check_maneuver(command.ship);
  if (result != CommandResult::kAccepted) return result;
  if (!std::isfinite(command.heading.value_or(0.0))) return CommandResult::kInvalidValue;
  ships_[command.ship.index].ordered_heading = command.heading;
  return result;
}

CommandResult Battle::apply(const SetTarget& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  if (command.target) {
    if (command.target->index >= ships_.size()) return CommandResult::kInvalidTarget;
    const Ship& ship = ships_[command.ship.index];
    const Ship& target = ships_[command.target->index];
    if (!may_fire_on(ship, target)) {
      return target.status == ShipStatus::kSurrendered && target.side != ship.side
                 ? CommandResult::kHasSurrendered
                 : CommandResult::kInvalidTarget;
    }
  }
  ships_[command.ship.index].target = command.target;
  return result;
}

CommandResult Battle::apply(const SetShieldShare& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  if (!(command.share >= 0.0 && command.share <= 1.0)) return CommandResult::kInvalidValue;
  ships_[command.ship.index].shield_share = command.share;
  return result;
}

CommandResult Battle::apply(const SetStance& command) {
  const CommandResult result = check_ship(command.ship);
  if (result != CommandResult::kAccepted) return result;
  ships_[command.ship.index].stance = command.stance;
  ships_[command.ship.index].withdrawing = false;
  return result;
}

CommandResult Battle::check_boarding(ShipId from, ShipId to) const {
  const CommandResult result = check_ship(from);
  if (result != CommandResult::kAccepted) return result;
  // Boarding craft have engines of their own, so only stations cannot send them.
  if (!ships_[from.index].can_maneuver()) return CommandResult::kCannotManeuver;
  if (to.index >= ships_.size()) return CommandResult::kInvalidTarget;
  const Ship& ship = ships_[from.index];
  const Ship& target = ships_[to.index];
  if (target.side == ship.side || !target.present() || target.status == ShipStatus::kSeized) {
    return CommandResult::kInvalidTarget;
  }
  if (ship.boarding_craft <= 0) return CommandResult::kNoBoardingCraft;
  const auto same_side = [&](const BoardingParty& party) {
    return ships_[party.from.index].side == ship.side;
  };
  if (std::ranges::count_if(parties_, same_side) >= rules_.boarding.max_active_parties) {
    return CommandResult::kTooManyParties;
  }
  if (length(target.motion.position - ship.motion.position) > rules_.boarding.range) {
    return CommandResult::kOutOfBoardingRange;
  }
  if (length(target.motion.velocity - ship.motion.velocity) > rules_.boarding.max_relative_speed) {
    return CommandResult::kTooFastToBoard;
  }
  if (target.active() && target.power_fraction() > rules_.boarding.max_target_power) {
    return CommandResult::kTargetDefended;
  }
  return CommandResult::kAccepted;
}

CommandResult Battle::apply(const SendBoardingParty& command) {
  const CommandResult result = check_boarding(command.ship, command.target);
  if (result != CommandResult::kAccepted) return result;
  Ship& ship = ships_[command.ship.index];
  --ship.boarding_craft;
  // A separate stream per party keeps its result independent of when other shots are fired.
  Random stream(Random(boarding_seed_ + parties_sent_).next());
  ++parties_sent_;
  parties_.push_back({command.ship, command.target, rules_.boarding.duration_seconds,
                      boarding_odds(ships_[command.target.index], rules_), stream});
  // Stay close by default. The player may order the ship away and abandon the party.
  ship.order = RangeOrder{command.target, rules_.boarding.range / 2.0};
  pending_events_.push_back({EventKind::kBoardingStarted, command.ship, command.target});
  return result;
}

// --- Simulation ---

void Battle::step() {
  events_ = std::exchange(pending_events_, {});
  bring_in_arrivals();
  move_ships();
  update_power();
  fire_guns();
  update_fighters();
  update_condition();
  update_boarding();
  update_objective();
  ++tick_;
}

ShipId Battle::id_of(const Ship& ship) const {
  return {static_cast<std::size_t>(&ship - ships_.data())};
}

void Battle::bring_in_arrivals() {
  for (Ship& ship : ships_) {
    if (ship.status == ShipStatus::kNotArrived && seconds() >= ship.arrives_at_seconds) {
      ship.status = ShipStatus::kActive;
      events_.push_back({EventKind::kArrived, id_of(ship), id_of(ship)});
    }
  }
}

void Battle::move_ships() {
  // Decide every maneuver before moving anyone, so the order of ships gives no advantage.
  std::vector<Vec2> engines(ships_.size());
  for (std::size_t i = 0; i < ships_.size(); ++i) {
    Ship& ship = ships_[i];
    ship.thrust_used = 0.0;
    if (!ship.under_control()) continue;
    engines[i] = engine_acceleration(ship);
    ship.thrust_used = length(engines[i]) / flyer_of(ship).max_acceleration;
  }

  for (std::size_t i = 0; i < ships_.size(); ++i) {
    Ship& ship = ships_[i];
    if (!ship.present()) continue;
    if (ship.under_control()) turn(ship);
    Vec2 gravity;
    for (const Body& body : bodies_) {
      gravity = gravity + gravity_acceleration(ship.motion.position - body.position, body.mu);
    }
    ship.motion = step_motion(ship.motion, gravity + engines[i], rules_.tick_seconds);

    const bool crashed = std::ranges::any_of(bodies_, [&](const Body& body) {
      return length(ship.motion.position - body.position) <= body.radius;
    });
    if (crashed) {
      const bool is_news = ship.active() && !ship.air_lost;
      ship.status = ShipStatus::kDestroyed;
      calm(ship);
      events_.push_back({EventKind::kDestroyed, id_of(ship), id_of(ship)});
      if (is_news) mark_lost(ship);
    } else if (ship.active() && boundary_share(bodies_, ship.motion.position) > 1.0) {
      ship.status = ShipStatus::kDeparted;
      calm(ship);
      events_.push_back({EventKind::kDeparted, id_of(ship), id_of(ship)});
    }
  }
}

Flyer Battle::flyer_of(const Ship& ship) const { return flyer(ship, rules_.condition); }

OrbitOrder Battle::orbit_here(const Ship& ship, double radius) const {
  const std::size_t index = strongest_body(bodies_, ship.motion.position);
  const Body& body = bodies_[index];
  const double lowest = length(safe_goal(body.position, bodies_, rules_.flight) - body.position);
  double highest = length(outline_.front() - body.position);
  for (const Vec2 point : outline_) highest = std::min(highest, length(point - body.position));
  highest = std::max(lowest, highest * rules_.flight.boundary_margin);
  const Vec2 offset = ship.motion.position - body.position;
  return {index, std::clamp(radius, lowest, highest),
          cross(offset, ship.motion.velocity) >= 0.0 ? 1.0 : -1.0};
}

Vec2 Battle::engine_acceleration(Ship& ship) const {
  if (const auto* crash = std::get_if<CrashOrder>(&ship.order)) {
    return direction(bodies_[crash->body].position - ship.motion.position) *
           flyer_of(ship).max_acceleration;
  }

  if (auto* course = std::get_if<CourseOrder>(&ship.order)) {
    const Flyer flyer = flyer_of(ship);
    while (!course->on_last() &&
           has_passed(flyer, course->previous(), course->waypoints[course->next],
                      course->waypoints[course->next + 1], rules_.flight)) {
      ++course->next;
    }
    const Vec2 goal = course->waypoints.back();
    if (course->on_last() &&
        length(goal - ship.motion.position) < rules_.flight.arrival_distance) {
      if (course->final_heading) ship.ordered_heading = course->final_heading;
      ship.hold_position = goal;
      ship.order = std::monostate{};
    } else {
      const bool leaving = boundary_share(bodies_, goal) > 1.0;
      Vec2 wanted = fly_course(flyer, course->previous(),
                               std::span(course->waypoints).subspan(course->next), !leaving,
                               bodies_, rules_.flight);
      if (!leaving) wanted = keep_inside(flyer, wanted, bodies_, rules_.flight);
      return keep_safe(flyer, wanted, bodies_, rules_.flight);
    }
  }

  Vec2 wanted;
  if (const auto* range = std::get_if<RangeOrder>(&ship.order);
      range != nullptr && ships_[range->target.index].present()) {
    wanted = hold_range_from(ship, ships_[range->target.index], range->range);
  } else if (const auto* orbit = std::get_if<OrbitOrder>(&ship.order)) {
    wanted = fly_orbit(flyer_of(ship), *orbit, bodies_[orbit->body], rules_.flight);
  } else if (std::holds_alternative<RetreatOrder>(ship.order)) {
    wanted = fly_to_safety(ship);
  } else {
    if (range != nullptr) {  // The target is gone, so the order is over.
      ship.order = std::monostate{};
      ship.hold_position = ship.motion.position;
    }
    wanted = fly_by_stance(ship);
  }
  const Flyer flyer = flyer_of(ship);
  return keep_safe(flyer, keep_inside(flyer, wanted, bodies_, rules_.flight), bodies_,
                   rules_.flight);
}

Vec2 Battle::fly_by_stance(Ship& ship) const {
  const StanceRules& stance = rules_.stance;
  if (ship.stance != Stance::kStandard) {
    if (const auto nearest = nearest_active_enemy(ship)) {
      const Ship& enemy = ships_[nearest->index];
      const double own_reach = ship.ship_class.longest_range();
      if (ship.stance == Stance::kAggressive) {
        return hold_range_from(ship, enemy, own_reach * stance.aggressive_range_share);
      }
      if (ship.power_fraction() < stance.withdraw_power) ship.withdrawing = true;
      if (ship.power_fraction() > stance.return_power) ship.withdrawing = false;
      const double keep_away = ship.withdrawing ? enemy.ship_class.longest_range() * 1.2
                                                : own_reach * stance.cautious_range_share;
      if (length(enemy.motion.position - ship.motion.position) < keep_away) {
        ship.hold_position = ship.motion.position;
        return hold_range_from(ship, enemy, keep_away);
      }
    }
  }
  return stay(ship);
}

Vec2 Battle::stay(const Ship& ship) const {
  return fly_to(flyer_of(ship),
                pull_inside(bodies_, safe_goal(ship.hold_position, bodies_, rules_.flight),
                            rules_.flight.boundary_margin),
                {}, true, bodies_, rules_.flight);
}

Vec2 Battle::fly_to_safety(Ship& ship) const {
  const auto goal = way_out(ship);
  if (!goal) return stay(ship);
  ship.hold_position = ship.motion.position;
  // Without braking, because being slow in reach of the enemy is what the ship must avoid.
  return fly_to(flyer_of(ship),
                pull_inside(bodies_, safe_goal(*goal, bodies_, rules_.flight),
                            rules_.flight.boundary_margin),
                {}, false, bodies_, rules_.flight);
}

std::optional<Vec2> Battle::way_out(const Ship& ship) const {
  // Away from everyone at once. Only avoiding the nearest could lead from one enemy to another.
  Vec2 push;
  double deepest = 0.0;
  for (const Ship& enemy : ships_) {
    if (!enemy.active() || enemy.side == ship.side) continue;
    const Vec2 apart = ship.motion.position - enemy.motion.position;
    const double depth =
        enemy.ship_class.longest_range() * rules_.retreat.safe_reach_share - length(apart);
    if (depth <= 0.0) continue;
    push = push + direction(apart) * depth;
    deepest = std::max(deepest, depth);
  }
  if (deepest <= 0.0) return std::nullopt;
  return ship.motion.position + direction(push) * deepest;
}

Vec2 Battle::hold_range_from(const Ship& ship, const Ship& target, double range) const {
  const Vec2 away = direction(ship.motion.position - target.motion.position);
  const Vec2 goal = target.motion.position + away * range;
  // Two ships that react to each other would otherwise each add their own speed to the other's, and
  // race out of the battle together. Wrecks and stations do not react, so matching them is safe.
  const double top_speed = target.under_control() ? flyer_of(ship).cruise_speed
                                                  : std::numeric_limits<double>::infinity();
  return fly_to(
      flyer_of(ship),
      pull_inside(bodies_, safe_goal(goal, bodies_, rules_.flight), rules_.flight.boundary_margin),
      target.motion.velocity, true, bodies_, rules_.flight, top_speed);
}

Vec2 Battle::nearest_exit(Vec2 position) const {
  constexpr double kBeyond = 30.0;
  const Vec2 edge =
      *std::ranges::min_element(outline_, {}, [&](Vec2 point) { return length(point - position); });
  return edge + room_inside(bodies_, edge, 1.0).outward * kBeyond;
}

void Battle::turn(Ship& ship) const {
  const double step =
      ship.ship_class.turn_rate * agility_left(ship, rules_.condition) * rules_.tick_seconds;
  const double difference = angle_difference(ship.heading, wanted_heading(ship));
  ship.heading = angle_difference(0.0, ship.heading + std::clamp(difference, -step, step));
}

double Battle::wanted_heading(const Ship& ship) const {
  if (ship.ordered_heading) return *ship.ordered_heading;

  std::optional<ShipId> target;
  if (ship.active()) {  // Prize crews only steer.
    target = ship.target;
    if (!target || !ships_[target->index].present()) target = nearest_active_enemy(ship);
  }
  if (target) {
    const Vec2 to_target = ships_[target->index].motion.position - ship.motion.position;
    const auto reaches = [&](Arc arc) {
      return std::ranges::any_of(ship.ship_class.batteries, [&](const Battery& battery) {
        return battery.arc == arc && length(to_target) <= battery.weapon.range;
      });
    };
    if (!reaches(Arc::kBroadside) && reaches(Arc::kBow)) return angle_of(to_target);
    if (length(to_target) <= ship.ship_class.longest_range()) {
      // Whichever broadside needs the smaller turn.
      const double left = angle_of(to_target) - std::numbers::pi / 2.0;
      const double right = angle_of(to_target) + std::numbers::pi / 2.0;
      return std::abs(angle_difference(ship.heading, left)) <=
                     std::abs(angle_difference(ship.heading, right))
                 ? left
                 : right;
    }
  }
  constexpr double kSlow = 0.05;
  return length(ship.motion.velocity) > kSlow ? angle_of(ship.motion.velocity) : ship.heading;
}

bool Battle::in_line_of_sight(const Ship& a, const Ship& b) const {
  return std::ranges::none_of(bodies_, [&](const Body& body) {
    return blocks_line(body, a.motion.position, b.motion.position);
  });
}

std::optional<ShipId> Battle::nearest_active_enemy(const Ship& ship) const {
  std::optional<ShipId> nearest;
  double nearest_distance = 0.0;
  for (const Ship& other : ships_) {
    if (!other.active() || other.side == ship.side) continue;
    const double distance = length(other.motion.position - ship.motion.position);
    if (!nearest || distance < nearest_distance) {
      nearest = id_of(other);
      nearest_distance = distance;
    }
  }
  return nearest;
}

void Battle::update_power() {
  for (Ship& ship : ships_) {
    if (!ship.active()) continue;
    ship.quiet_seconds += rules_.tick_seconds;
    ship.under_fire = ship.quiet_seconds < rules_.power.rest_delay_seconds;
    for (Attack& attack : ship.attacks) attack.seconds_ago += rules_.tick_seconds;
    std::erase_if(ship.attacks, [&](const Attack& attack) {
      return attack.seconds_ago > rules_.power.crossfire_seconds;
    });
    ship.in_crossfire = caught_in_crossfire(ship, rules_.power);
    const double rate =
        reactor_output(ship, rules_.condition) *
        (ship.under_fire ? 1.0 : rules_.power.rest_multiplier);
    ship.power = std::min(ship.ship_class.power_capacity, ship.power + rate * rules_.tick_seconds);
    if (ship.shields_down && ship.power_fraction() >= rules_.power.shield_restart_power) {
      ship.shields_down = false;
      events_.push_back({EventKind::kShieldsRestored, id_of(ship), id_of(ship)});
    }
    if (!ship.shields_down) {
      ship.exposed_seconds = 0.0;
    } else if (ship.under_fire) {
      ship.exposed_seconds += rules_.tick_seconds;
    }
    if (std::holds_alternative<RetreatOrder>(ship.order) && !ship.under_fire &&
        ship.power_fraction() >= rules_.retreat.rested_power && !way_out(ship)) {
      ship.order = std::monostate{};
      ship.hold_position = ship.motion.position;
      events_.push_back({EventKind::kRested, id_of(ship), id_of(ship)});
    }
  }
}

std::optional<ShipId> Battle::pick_target(const Ship& shooter, const Battery& battery) const {
  const auto can_hit = [&](const Ship& target) {
    const Vec2 to_target = target.motion.position - shooter.motion.position;
    return length(to_target) <= battery.weapon.range &&
           bears(battery.arc, angle_difference(shooter.heading, angle_of(to_target)),
                 rules_.gunnery) &&
           in_line_of_sight(shooter, target);
  };
  if (shooter.target) {
    const Ship& ordered = ships_[shooter.target->index];
    if (may_fire_on(shooter, ordered) && can_hit(ordered)) return shooter.target;
  }
  const auto nearest = [&](ShipStatus status) {
    std::optional<ShipId> found;
    double found_distance = 0.0;
    for (const Ship& other : ships_) {
      if (other.status != status || other.side == shooter.side || !can_hit(other)) continue;
      const double distance = length(other.motion.position - shooter.motion.position);
      if (!found || distance < found_distance) {
        found = id_of(other);
        found_distance = distance;
      }
    }
    return found;
  };
  const auto fighting = nearest(ShipStatus::kActive);
  return fighting || shooter.quarter ? fighting : nearest(ShipStatus::kSurrendered);
}

void Battle::fire_guns() {
  struct Hit {
    ShipId target;
    double damage;
    PerGauge<double> weights;
  };
  // Applied after everyone has fired, so firing first gives no advantage.
  std::vector<Hit> hits;

  for (Ship& ship : ships_) {
    if (!ship.active()) continue;
    for (std::size_t i = 0; i < ship.reloads.size(); ++i) {
      double& reload = ship.reloads[i];
      reload = std::max(0.0, reload - rules_.tick_seconds);
      if (reload > 0.0 || ship.failed[Gauge::kGuns] || ship.unrest == Unrest::kMutiny) continue;
      const Battery& battery = ship.ship_class.batteries[i];
      const Weapon& weapon = battery.weapon;
      const double cost = weapon.powered ? weapon.power_per_shot * battery.guns : 0.0;
      if (cost > ship.power) continue;
      const auto target_id = pick_target(ship, battery);
      if (!target_id) continue;

      Ship& target = ships_[target_id->index];
      target.quiet_seconds = 0.0;
      if (target.status == ShipStatus::kSurrendered) betray(ship, target);
      const ShipId shooter = id_of(ship);
      std::erase_if(target.attacks, [&](const Attack& attack) { return attack.from == shooter; });
      target.attacks.push_back(
          {shooter, angle_of(ship.motion.position - target.motion.position), 0.0});
      const double chance =
          hit_chance(weapon, ship, target, rules_.gunnery) * aim_left(ship, rules_.people);
      const double damage = hit_damage(weapon, ship, target, rules_.gunnery);
      int hit_count = 0;
      for (int gun = 0; gun < battery.guns; ++gun) {
        if (random_.uniform(0.0, 1.0) < chance) ++hit_count;
      }
      if (hit_count > 0) {
        const HitSide side = struck_side(target, ship.motion.position, rules_.gunnery);
        hits.push_back({*target_id, damage * hit_count,
                        hit_weights(weapon.effects, side, rules_.condition)});
      }
      ship.power -= cost;
      reload = weapon.reload_seconds * reload_factor(ship, rules_);
      events_.push_back({EventKind::kSalvo, id_of(ship), *target_id, weapon.powered, hit_count});
    }
  }
  for (const Hit& hit : hits) damage(hit.target, hit.damage, hit.weights);
}

void Battle::damage(ShipId id, double amount, const PerGauge<double>& weights) {
  Ship& ship = ships_[id.index];
  double absorbed = amount * shield_absorption(ship, rules_.power);
  const double cost =
      absorbed > 0.0 ? absorbed * rules_.power.power_per_damage_absorbed / (2.0 * ship.shield_share)
                     : 0.0;
  if (cost > 0.0 && cost >= ship.power) {
    absorbed *= ship.power / cost;
    ship.power = 0.0;
    ship.shields_down = true;
    events_.push_back({EventKind::kShieldsDown, id, id});
    drain(ship, Gauge::kMorale, rules_.people.shields_down);
  } else {
    ship.power -= cost;
  }
  ship.hull -= amount - absorbed;
  if (const auto gauge = struck_gauge(weights, random_.uniform(0.0, 1.0), rules_.condition)) {
    drain(ship, *gauge, exposed(ship, *gauge, amount - absorbed, rules_.people));
  }

  if (ship.active() && ship.hull <= 0.0) {
    ship.hull = 0.0;
    disable(ship);
  } else if (!ship.active() && ship.status != ShipStatus::kDestroyed &&
             ship.hull <= -ship.ship_class.hull * rules_.gunnery.wreck_hull_share) {
    ship.status = ShipStatus::kDestroyed;
    events_.push_back({EventKind::kDestroyed, id, id});
  }
}

void Battle::disable(Ship& ship) {
  ship.status = ShipStatus::kDisabled;
  calm(ship);
  // Destroying a helpless ship wastes a prize, so crews stop unless ordered to finish it.
  release_target(id_of(ship));
  events_.push_back({EventKind::kDisabled, id_of(ship), id_of(ship)});
  if (!ship.air_lost) mark_lost(ship);
}

void Battle::release_target(ShipId id) {
  for (Ship& ship : ships_) {
    if (ship.target == id) ship.target.reset();
  }
}

void Battle::update_boarding() {
  for (BoardingParty& party : parties_) {
    party.seconds_remaining -= rules_.tick_seconds;
    const Ship& from = ships_[party.from.index];
    Ship& target = ships_[party.target.index];
    const bool abandoned =
        !from.active() || !target.present() || target.status == ShipStatus::kSeized ||
        length(target.motion.position - from.motion.position) > rules_.boarding.leash;
    if (!abandoned && party.seconds_remaining > 0.0) continue;

    const bool won =
        !abandoned && (party.random.uniform(0.0, 1.0) < party.odds ||
                       target.status == ShipStatus::kSurrendered);
    party.seconds_remaining = 0.0;
    if (won) {
      seize(from, target);
      continue;
    }
    std::optional<Gauge> sabotaged;
    if (!abandoned && target.active()) {
      sabotaged = pick_machine(target, party.random.uniform(0.0, 1.0));
    }
    events_.push_back({.kind = EventKind::kBoardingLost,
                       .ship = party.from,
                       .target = party.target,
                       .gauge = sabotaged});
    if (!abandoned) take_losses(from, target, sabotaged);
  }
  std::erase_if(parties_,
                [](const BoardingParty& party) { return party.seconds_remaining <= 0.0; });
}

// --- Results ---

bool Battle::finished() const {
  return ended_ || std::ranges::none_of(ships_, [](const Ship& ship) {
    return ship.side == Side::kPlayer && ship.active() && ship.can_maneuver();
  });
}

double Battle::value_lost(Side side) const {
  double total = 0.0;
  double lost = 0.0;
  for (const Ship& ship : ships_) {
    const bool is_objective = objective_target() == id_of(ship);
    if (ship.side != side || is_objective || ship.status == ShipStatus::kNotArrived) continue;
    const double value = full_points(ship.ship_class, rules_.points);
    total += value;
    if (ship.status == ShipStatus::kSeized) {
      lost += value * rules_.score.seized;
    } else if (ship.status == ShipStatus::kDestroyed || ship.air_lost || ship.deserted) {
      lost += value * rules_.score.destroyed;
    } else if (ship.present() && !ship.active()) {
      lost += value * rules_.score.disabled;
    }
  }
  return total > 0.0 ? lost / total : 0.0;
}

bool Battle::fleet_lost() const {
  return std::ranges::none_of(ships_, [](const Ship& ship) {
    return ship.side == Side::kPlayer && ship.can_maneuver() && !ship.air_lost &&
           (ship.active() || ship.status == ShipStatus::kDeparted);
  });
}

double Battle::enemy_weakness() const {
  double total = 0.0;
  double strength = 0.0;
  for (const Ship& ship : ships_) {
    const bool is_objective = objective_target() == id_of(ship);
    if (ship.side != Side::kEnemy || is_objective || ship.status == ShipStatus::kNotArrived) {
      continue;
    }
    const double value = full_points(ship.ship_class, rules_.points);
    total += value;
    if (ship.active() && !ship.air_lost) strength += value * ship.hull_fraction();
  }
  return total > 0.0 ? 1.0 - strength / total : 1.0;
}

double Battle::score() const {
  // Who holds the objective: 1 for the player, -1 for the enemy.
  double held = objective_met() ? 1.0 : -1.0;
  // With nobody left to hold it, the enemy's remaining strength decides.
  if (held_without_survivors()) held = 2.0 * enemy_weakness() - 1.0;
  // Both sides gain from enemy losses and from keeping their own ships. The score is the player's
  // points minus the enemy's, so each loss counts with both weights.
  return rules_.score.objective * held + (rules_.score.enemy_losses + rules_.score.own_losses) *
                                             (value_lost(Side::kEnemy) - value_lost(Side::kPlayer));
}

std::vector<std::vector<Vec2>> Battle::predict_paths(double seconds,
                                                     double interval_seconds) const {
  constexpr double kTicksPerStep = 4.0;
  Battle future = *this;
  future.rules_.tick_seconds *= kTicksPerStep;
  const double step_seconds = future.rules_.tick_seconds;
  const auto steps_per_point =
      std::max<std::int64_t>(1, std::llround(interval_seconds / step_seconds));
  const auto steps = std::llround(seconds / step_seconds);

  std::vector<std::vector<Vec2>> paths(ships_.size());
  for (std::int64_t i = 0; i <= steps; ++i) {
    if (i > 0) {
      future.events_.clear();
      future.move_ships();
    }
    if (i % steps_per_point != 0) continue;
    for (std::size_t ship = 0; ship < paths.size(); ++ship) {
      if (future.ships_[ship].present()) paths[ship].push_back(future.ships_[ship].motion.position);
    }
  }
  return paths;
}

std::uint64_t Battle::state_hash() const {
  std::uint64_t hash = 0xCBF29CE484222325ULL;  // FNV-1a, applied to 64-bit words.
  const auto add = [&hash](std::uint64_t word) { hash = (hash ^ word) * 0x100000001B3ULL; };
  const auto add_number = [&add](double value) { add(std::bit_cast<std::uint64_t>(value)); };
  const auto add_vec2 = [&add_number](Vec2 value) {
    add_number(value.x);
    add_number(value.y);
  };
  const auto add_optional = [&](const std::optional<double>& value) {
    add(value ? 1 : 0);
    add_number(value.value_or(0.0));
  };
  const auto add_order = [&](const Order& order) {
    add(order.index());
    if (const auto* course = std::get_if<CourseOrder>(&order)) {
      add(course->next);
      for (const Vec2 waypoint : course->waypoints) add_vec2(waypoint);
      add_optional(course->final_heading);
      add_vec2(course->start);
    } else if (const auto* range = std::get_if<RangeOrder>(&order)) {
      add(range->target.index);
      add_number(range->range);
    } else if (const auto* orbit = std::get_if<OrbitOrder>(&order)) {
      add(orbit->body);
      add_number(orbit->radius);
      add_number(orbit->turn);
    } else if (const auto* crash = std::get_if<CrashOrder>(&order)) {
      add(crash->body);
    }
  };
  add(static_cast<std::uint64_t>(tick_));
  add_number(standing_.opinion);
  add_number(held_seconds_);
  add(secured_ ? 1 : 0);
  add(ended_ ? 1 : 0);
  add(Random(random_).next());
  for (const Ship& ship : ships_) {
    add_vec2(ship.motion.position);
    add_vec2(ship.motion.velocity);
    add_number(ship.heading);
    add_number(ship.hull);
    for (const Gauge gauge : kGauges) {
      add_number(ship.gauges[gauge]);
      add(ship.failed[gauge] ? 1 : 0);
    }
    add(ship.repairs ? static_cast<std::uint64_t>(*ship.repairs) + 1 : 0);
    add_number(ship.airless_seconds);
    add(ship.air_lost ? 1 : 0);
    add_number(ship.population);
    add(static_cast<std::uint64_t>(ship.unrest));
    add_number(ship.unrest_seconds);
    add(ship.quarter ? 1 : 0);
    add(ship.betrayed ? 1 : 0);
    add(ship.deserted ? 1 : 0);
    add_number(ship.captives);
    add_number(ship.power);
    add(ship.shields_down ? 1 : 0);
    add_number(ship.quiet_seconds);
    add_number(ship.exposed_seconds);
    add(ship.loss ? 1 : 0);
    for (const Attack& attack : ship.attacks) {
      add(attack.from.index);
      add_number(attack.bearing);
      add_number(attack.seconds_ago);
    }
    add_number(ship.shield_share);
    add_number(ship.thrust_used);
    for (const double reload : ship.reloads) add_number(reload);
    add(static_cast<std::uint64_t>(ship.status));
    add(static_cast<std::uint64_t>(ship.stance));
    add_order(ship.order);
    add_vec2(ship.hold_position);
    add_optional(ship.ordered_heading);
    add(ship.withdrawing ? 1 : 0);
    add(static_cast<std::uint64_t>(ship.boarding_craft));
    add(ship.target ? ship.target->index + 1 : 0);
    add_number(ship.fighters);
    add_number(ship.rearm_seconds);
  }
  for (const Swarm& swarm : swarms_) {
    add(swarm.home.index);
    add(swarm.target.index);
    add_number(swarm.fighters);
    add_vec2(swarm.motion.position);
    add_vec2(swarm.motion.velocity);
    add_number(swarm.endurance_seconds);
    add(swarm.returning ? 1 : 0);
  }
  for (const BoardingParty& party : parties_) {
    add(party.from.index);
    add(party.target.index);
    add_number(party.seconds_remaining);
    add_number(party.odds);
    add(Random(party.random).next());
  }
  return hash;
}

}  // namespace sim
