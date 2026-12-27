#pragma once

#include "sim/fleet/rules.hpp"
#include "sim/fleet/ship.hpp"

namespace sim {

// Pure rules for guns, shields and boarding odds. Battle applies the results.

bool bears(Arc arc, double relative_bearing, const GunneryRules& rules);

// Chance that one shot hits, from 0 to 1.
double hit_chance(const Weapon& weapon, const Ship& shooter, const Ship& target,
                  const GunneryRules& rules);

enum class HitSide { kBow, kFlank, kStern };
HitSide struck_side(const Ship& target, Vec2 shooter, const GunneryRules& rules);

// Damage of one hit before shields, including range, power and the side of the target it strikes.
double hit_damage(const Weapon& weapon, const Ship& shooter, const Ship& target,
                  const GunneryRules& rules);

// Whether recent attacks came from directions far enough apart. One ship alone never causes it,
// however fast it circles.
bool caught_in_crossfire(const Ship& ship, const PowerRules& rules);

// Share of incoming damage the ship's shields absorb right now. They hold at full strength for as
// long as there is power, then collapse. Crossfire weakens them.
double shield_absorption(const Ship& ship, const PowerRules& rules);

// Strength of powered guns relative to full power at an even split.
double powered_gun_strength(const Ship& ship);

// Fighters still aboard help repel boarders.
double boarding_odds(const Ship& target, const Rules& rules);

// Enemy fighters a ship shoots down per second, using its batteries and the fighters aboard.
double air_defense(const Ship& ship, const FighterRules& rules);

}  // namespace sim
