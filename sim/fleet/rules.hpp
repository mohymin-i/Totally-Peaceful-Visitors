#pragma once

#include <array>
#include <string>
#include <vector>

#include "sim/fleet/gauge.hpp"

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
  // How strongly its hits tend toward each gauge. See ConditionRules.
  PerGauge<double> effects;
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
  // Damage each gauge can take. Stations have no engines to lose.
  PerGauge<double> gauges;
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
  // Everyone aboard.
  double population = 0.0;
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
};

// What happens to a ship as its gauges run down, and how they are repaired.
struct ConditionRules {
  // A hit damages the hull, and may damage one gauge by the same amount. The chance of each gauge
  // is the weapon's effect on it times its exposure on the side that was struck, relative to the
  // sum of them all and `untouched`, which stands for damaging nothing else.
  double untouched = 0.0;
  std::array<PerGauge<double>, 3> exposure;  // By HitSide.
  // A gauge that reaches zero fails, and works again only once it is back to this share.
  double restart_share = 0.0;
  // Time to repair a whole gauge under fire. Crews at rest are this many times faster.
  double repair_seconds = 0.0;
  double repair_rest_multiplier = 0.0;
  // Repairs during a battle never go beyond this share.
  double repair_limit = 0.0;
  // Share of repair speed left when the air is nearly gone.
  double thin_air_repairs = 0.0;
  // Shares of acceleration, and of speed and turn rate, left when the engines have nearly failed.
  double weak_acceleration = 0.0;
  double weak_agility = 0.0;
  // Share of its output that a reactor still gives when it has nearly failed.
  double weak_reactor = 0.0;
  // How much longer guns take to reload when they have nearly failed.
  double reload_penalty = 0.0;
  // How long people live without air, and how long the vital crew then keeps the ship working.
  double air_reserve_seconds = 0.0;
  double vital_crew_seconds = 0.0;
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
  // A ship is in crossfire while guns have fired on it from directions at least `crossfire_angle`
  // apart within `crossfire_seconds`. Its shields then absorb this much less.
  double crossfire_angle = 0.0;
  double crossfire_seconds = 0.0;
  double crossfire_loss = 0.0;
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
  // How strongly their attacks tend toward each gauge. They can reach every side.
  PerGauge<double> effects;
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

// Points for one unit of each quality. See points.hpp.
struct PointsRules {
  double hull = 0.0;
  double shields = 0.0;  // Per unit of power capacity times shield rating.
  double firepower = 0.0;
  double anti_aircraft = 0.0;
  double fighter = 0.0;
  double boarding_craft = 0.0;
  double acceleration = 0.0;
  double population = 0.0;  // Per person.
};

struct CommanderRules {
  double decision_seconds = 0.0;
  double guard_radius = 0.0;
  // How far the AI will go to seize a disabled ship.
  double prize_distance = 0.0;
  double engage_range_share = 0.0;
  // The same for the station, which raiders can shell from beyond its reach.
  double siege_range_share = 0.0;
  // The same for raiders who ignore the guards and close right in.
  double rush_range_share = 0.0;
  // Raiders wait this far from the station for its guards to come out, at multiples of its reach.
  // Zero makes them follow guards under the station's guns.
  double lure_reach = 0.0;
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
  // When to leave even with the target nearly dealt with, or with enemies left to hunt.
  double give_up_seconds = 0.0;
  // How strongly ships gang up on an enemy that others already fight. Zero ignores the others.
  double focus_fire = 0.0;
  // Share of power for shields while fighting, and while pulling back.
  double fight_shield_share = 0.0;
  double withdraw_shield_share = 0.0;
  // Whether ships that pull back keep their armored bow toward the enemy instead of their stern.
  bool guard_stern = false;
};

// How well the enemy commander plays. Ships and rules stay the same at every level.
struct Difficulty {
  std::string id;
  std::string name;
  std::string description;
  CommanderRules commander;
};

struct Rules {
  double tick_seconds = 0.0;
  FlightRules flight;
  GunneryRules gunnery;
  ConditionRules condition;
  PowerRules power;
  StanceRules stance;
  BoardingRules boarding;
  FighterRules fighters;
  ScoreRules score;
  PointsRules points;
  CommanderRules commander;
};

}  // namespace sim
