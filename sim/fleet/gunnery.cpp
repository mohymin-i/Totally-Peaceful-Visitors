#include "sim/fleet/gunnery.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sim {

double ShipClass::longest_range() const {
  double longest = 0.0;
  for (const Battery& battery : batteries) longest = std::max(longest, battery.weapon.range);
  return longest;
}

bool bears(Arc arc, double relative_bearing, const GunneryRules& rules) {
  const double off_bow = std::abs(relative_bearing);
  switch (arc) {
    case Arc::kAll:
      return true;
    case Arc::kBow:
      return off_bow <= rules.bow_arc;
    case Arc::kBroadside:
      return std::abs(off_bow - std::numbers::pi / 2.0) <= rules.broadside_arc;
  }
  return false;
}

double hit_chance(const Weapon& weapon, const Ship& shooter, const Ship& target,
                  const GunneryRules& rules) {
  const double distance = length(target.motion.position - shooter.motion.position);
  if (distance > weapon.range) return 0.0;
  const double range_factor = 1.0 - rules.range_accuracy_loss * distance / weapon.range;
  const double steadiness = 1.0 - rules.maneuver_accuracy_loss * shooter.thrust_used;
  // Thrust spent on a maneuver or on fighting gravity is not available for evasion.
  const bool evading = target.active() && target.under_control();
  const double exposure = evading ? 1.0 - rules.evasion * (1.0 - target.thrust_used) : 1.0;
  return std::clamp(weapon.accuracy * range_factor * steadiness * exposure, 0.0, 1.0);
}

HitSide struck_side(const Ship& target, Vec2 shooter, const GunneryRules& rules) {
  const double off_bow =
      std::abs(angle_difference(target.heading, angle_of(shooter - target.motion.position)));
  if (off_bow <= rules.facing_arc) return HitSide::kBow;
  if (off_bow >= std::numbers::pi - rules.facing_arc) return HitSide::kStern;
  return HitSide::kFlank;
}

double hit_damage(const Weapon& weapon, const Ship& shooter, const Ship& target,
                  const GunneryRules& rules) {
  const Vec2 to_shooter = shooter.motion.position - target.motion.position;
  const double range_factor =
      1.0 - rules.range_damage_loss * std::min(1.0, length(to_shooter) / weapon.range);
  const double power_factor = weapon.powered ? powered_gun_strength(shooter) : 1.0;

  const HitSide side = struck_side(target, shooter.motion.position, rules);
  double facing_factor = 1.0;
  if (side == HitSide::kBow) facing_factor = rules.bow_damage;
  if (side == HitSide::kStern) facing_factor = rules.stern_damage;

  return weapon.damage * range_factor * power_factor * facing_factor;
}

bool caught_in_crossfire(const Ship& ship, const PowerRules& rules) {
  for (const Attack& a : ship.attacks) {
    for (const Attack& b : ship.attacks) {
      if (std::abs(angle_difference(a.bearing, b.bearing)) >= rules.crossfire_angle) return true;
    }
  }
  return false;
}

double shield_absorption(const Ship& ship, const PowerRules& rules) {
  if (!ship.active() || ship.shields_down) return 0.0;
  const double strength = 2.0 * ship.shield_share;
  const double weakening = ship.in_crossfire ? 1.0 - rules.crossfire_loss : 1.0;
  return weakening * std::min(rules.max_absorption, ship.ship_class.shield_rating * strength);
}

double powered_gun_strength(const Ship& ship) {
  return 2.0 * (1.0 - ship.shield_share) * ship.power_fraction();
}

double boarding_odds(const Ship& target, const Rules& rules) {
  const BoardingRules& boarding = rules.boarding;
  if (target.status == ShipStatus::kSurrendered) return 1.0;
  const double damage = 1.0 - std::clamp(target.hull_fraction(), 0.0, 1.0);
  const double fighters_aboard = target.active() && target.ship_class.fighters > 0.0
                                     ? std::min(1.0, target.fighters / target.ship_class.fighters)
                                     : 0.0;
  if (target.failed[Gauge::kDefenders]) return boarding.max_odds;
  const double defenders = target.gauge_fraction(Gauge::kDefenders);
  const double odds = boarding.base_odds - target.ship_class.boarding_defense * defenders +
                      boarding.undefended_bonus * (1.0 - defenders) -
                      rules.fighters.boarding_defense * fighters_aboard +
                      (target.active() ? 0.0 : boarding.disabled_bonus) +
                      boarding.hull_damage_bonus * damage;
  return std::clamp(odds, boarding.min_odds, boarding.max_odds);
}

double air_defense(const Ship& ship, const FighterRules& rules) {
  if (!ship.active()) return 0.0;
  return ship.ship_class.anti_aircraft + rules.defense_aboard * ship.fighters;
}

}  // namespace sim
