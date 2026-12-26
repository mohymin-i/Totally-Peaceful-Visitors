#pragma once

#include <string>
#include <vector>

namespace sim {

// Everything in this file is loaded from data/. Distances are game units, times are seconds and
// angles are radians.

struct Weapon {
  std::string id;
  // Powered guns weaken with the ship's power and spend it. Projectile guns ignore it.
  bool powered = false;
  double damage = 0.0;
  double range = 0.0;
  double accuracy = 0.0;
  double reload_seconds = 0.0;
  double power_per_shot = 0.0;
};

enum class Arc { kBow, kBroadside, kAll };

// A group of identical guns that fire together. A broadside battery serves either side.
struct Battery {
  Weapon weapon;
  Arc arc = Arc::kBroadside;
  int guns = 0;
};

struct ShipClass {
  std::string id;
  double length = 0.0;
  // Zero for stations, which cannot maneuver.
  double max_acceleration = 0.0;
  double cruise_speed = 0.0;
  double turn_rate = 0.0;
  double hull = 0.0;
  double power_capacity = 0.0;
  double reactor_output = 0.0;
  // Share of damage that shields absorb at an even power split, until they collapse.
  double shield_rating = 0.0;
  int boarding_craft = 0;
  // Lowers the odds of parties sent against this ship.
  double boarding_defense = 0.0;
  double fighters = 0.0;
  // Enemy fighters shot down per second by anti-aircraft batteries.
  double anti_aircraft = 0.0;
  // Weight of this ship in the battle score.
  double score_value = 0.0;
  std::vector<Battery> batteries;

  double longest_range() const;
};

struct FlightRules {
  // How quickly the flight computer corrects velocity errors.
  double response_seconds = 0.0;
  // Share of engine power assumed available for braking.
  double braking_share = 0.0;
  // Share of gravity the flight computer cancels in advance. Lower values bend courses more.
  double gravity_compensation = 0.0;
  // Ships under control stay above this many body radii.
  double safe_altitude = 0.0;
  double arrival_distance = 0.0;
  // Non-leaving ships stay within this share of the boundary radius.
  double boundary_margin = 0.0;
};

struct GunneryRules {
  double bow_arc = 0.0;        // Half-angle in which bow guns bear.
  double broadside_arc = 0.0;  // Half-angle around straight abeam in which broadsides bear.
  double range_accuracy_loss = 0.0;
  double range_damage_loss = 0.0;
  double maneuver_accuracy_loss = 0.0;
  // Chance to be missed when all of the engine's power is free for evasion.
  double evasion = 0.0;
  double facing_arc = 0.0;  // Half-angle of the bow and stern when taking hits.
  double bow_damage = 0.0;
  double stern_damage = 0.0;
  // A disabled ship breaks up after taking this share of its full hull again.
  double wreck_hull_share = 0.0;
  // Engines are lost after the stern takes this share of the ship's full hull in damage.
  double engine_hull_share = 0.0;
};

struct PowerRules {
  double max_absorption = 0.0;
  // At an even power split. Favoring shields makes the same power last longer.
  double power_per_damage_absorbed = 0.0;
  // Collapsed shields come back once the ship has this share of its power again.
  double shield_restart_power = 0.0;
  // Reactor output multiplier once nobody has shot at the ship for `rest_delay_seconds`.
  double rest_multiplier = 0.0;
  double rest_delay_seconds = 0.0;
};

struct StanceRules {
  double cautious_range_share = 0.0;
  double aggressive_range_share = 0.0;
  double withdraw_power = 0.0;
  double return_power = 0.0;
};

struct BoardingRules {
  double range = 0.0;
  double leash = 0.0;
  double max_relative_speed = 0.0;
  // The target must be disabled or below this share of its power.
  double max_target_power = 0.0;
  double duration_seconds = 0.0;
  int max_active_parties = 0;
  double base_odds = 0.0;
  double disabled_bonus = 0.0;
  double hull_damage_bonus = 0.0;
  double min_odds = 0.0;
  double max_odds = 0.0;
};

struct FighterRules {
  double speed = 0.0;
  double acceleration = 0.0;
  // Seconds a swarm can stay out before it must return.
  double endurance_seconds = 0.0;
  double rearm_seconds = 0.0;
  // Distance at which a swarm can shoot at a ship.
  double strike_range = 0.0;
  double damage_per_second = 0.0;  // Per fighter.
  double anti_aircraft_range = 0.0;
  // Enemy fighters shot down per second by each fighter still aboard its ship.
  double defense_aboard = 0.0;
  double dogfight_range = 0.0;
  // Enemy fighters shot down per second by each fighter in open space.
  double dogfight_rate = 0.0;
  // How far a guarding swarm will go from its ship to meet enemy fighters.
  double guard_distance = 0.0;
  // Lowers the odds of being boarded while every fighter is aboard.
  double boarding_defense = 0.0;
};

struct ScoreRules {
  double objective = 0.0;
  double enemy_losses = 0.0;
  double own_losses = 0.0;
  // How much of a ship's value counts as lost in each state.
  double seized = 0.0;
  double destroyed = 0.0;
  double disabled = 0.0;
};

struct CommanderRules {
  double decision_seconds = 0.0;
  double guard_radius = 0.0;
  // How far the AI will go to seize a disabled ship.
  double prize_distance = 0.0;
  double engage_range_share = 0.0;
  double withdraw_power = 0.0;
  double return_power = 0.0;
  double withdraw_distance = 0.0;
  // Share of the fighters aboard sent out at a time.
  double strike_share = 0.0;
  double strike_distance = 0.0;
  // Distance at which approaching enemy fighters are met with fighters.
  double intercept_distance = 0.0;
  // Raiders leave once fewer than this share of their hull remains.
  double leave_hull = 0.0;
  double leave_seconds = 0.0;
};

struct Rules {
  double tick_seconds = 0.0;
  FlightRules flight;
  GunneryRules gunnery;
  PowerRules power;
  StanceRules stance;
  BoardingRules boarding;
  FighterRules fighters;
  ScoreRules score;
  CommanderRules commander;
};

}  // namespace sim
