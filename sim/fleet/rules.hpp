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
  // How many people a full gauge of crew or defenders stands for.
  double crew = 0.0;
  double defenders = 0.0;
  // Everyone else aboard. New crew comes from among them.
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
  // How far a ship may stray from a sharp corner of its course. More means faster and wider turns.
  double corner_room = 0.0;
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

// What becomes of the people aboard. Amounts of morale are in the same units as its gauge.
struct PeopleRules {
  // How much longer guns take to reload, and the share of repair speed left, with nearly no crew.
  double short_handed_reload = 0.0;
  double short_handed_repairs = 0.0;
  // Time to replace a whole crew from the population, while nobody is shooting at the ship.
  double recruit_seconds = 0.0;
  // Share of the crew that lives on in sealed compartments when the air is gone.
  double vital_crew_share = 0.0;
  // Gunfire never kills more defenders than this while the ship holds together.
  double defender_floor = 0.0;
  // Share of a full crew that is armed by one order, what one of them is worth beside a trained
  // defender, and the share of the crew that has to stay at its work.
  double arm_share = 0.0;
  double arm_worth = 0.0;
  double arm_crew_left = 0.0;
  // Share of accuracy left when morale is nearly gone.
  double weak_aim = 0.0;
  // Morale lost: for a whole crew, when the shields collapse, each second in crossfire, and for a
  // friendly ship put out of action nearby.
  double casualties = 0.0;
  double shields_down = 0.0;
  double crossfire_per_second = 0.0;
  double friend_lost = 0.0;
  // Morale gained for an enemy put out of action nearby.
  double enemy_beaten = 0.0;
  double news_distance = 0.0;
  // Morale regained each second at rest, and how much faster that goes beside a friendly ship.
  double rest_per_second = 0.0;
  double company_bonus = 0.0;
  double company_distance = 0.0;
  // Broken morale counts as restored from this share.
  double rally_share = 0.0;
};

// How a faction treats people at its mercy, from 0 to 1.
struct Humaneness {
  double quarter = 0.0;  // How ready it is to accept a surrender.
  double custody = 0.0;  // The share of a crew that survives being boarded by it.
};

// How things stand between the player and everyone else. Both numbers run from -100 to 100.
struct Standing {
  double opinion = 0.0;  // What the enemy in this battle thinks of the player.
  // What all factions think of the player on average. The player's own crews have heard it too.
  double reputation = 0.0;
  Humaneness enemy;
};

struct SurrenderRules {
  // How long a crew with broken morale holds out under fire.
  double warning_seconds = 0.0;
  // A crew that has not been shot at for this long stops thinking about surrender for now.
  double peace_seconds = 0.0;
  // How long a mutiny can go on before it ends by itself.
  double mutiny_seconds = 0.0;
  // Below this opinion enemies never surrender. Below this reputation the player's crews mutiny.
  double despised_below = 0.0;
  // Share of morale at which enemies give up who think as well of the player as possible.
  double early_share = 0.0;
  // Share of lost morale that enemies shrug off who think as badly of the player as possible.
  double defiance = 0.0;
  // Strength of a full crew in mutiny next to a full force of defenders.
  double mutineer_strength = 0.0;
  double max_quell_odds = 0.0;
  // What fighting a mutiny costs, as shares of a full crew and force, and the morale it leaves.
  double quell_crew_lost = 0.0;
  double quell_defenders_lost = 0.0;
  double quelled_morale = 0.0;
  // How often a ship lost to a mutiny is lost for good, or goes over to the enemy. Otherwise it is
  // only lost for this battle.
  double lost_for_good = 0.0;
  double defects = 0.0;
  // Change in the enemy's opinion for each ship fired on after its surrender, or taken peacefully.
  double refused_opinion = 0.0;
  double spared_opinion = 0.0;
  // For battles that do not set their own, and for the player's boarders.
  Humaneness neutral;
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

// For ships that are told to pull back, whatever their stance.
struct RetreatRules {
  // Below this share of its power, a ship under fire should pull back.
  double warning_power = 0.0;
  // How far it keeps from its enemies, as a share of their reach.
  double safe_reach_share = 0.0;
  // The order ends at this share of power.
  double rested_power = 0.0;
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
  // Added when hardly any defenders are left.
  double undefended_bonus = 0.0;
  // What a party that fails still does: the shares of the defenders and crew it kills, and of one
  // machine that it wrecks.
  double defenders_killed = 0.0;
  double crew_killed = 0.0;
  double sabotage = 0.0;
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
  double crew = 0.0;        // Per person, like the next two.
  double defenders = 0.0;
  double population = 0.0;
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
  // Ships also pull back when morale falls below this share.
  double withdraw_morale = 0.0;
  // Below this share of their defenders, ships arm crew if a possible boarder is this close.
  double arm_defenders = 0.0;
  double arm_distance = 0.0;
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
  // Seconds of battle per real second at 1x. Only the client uses it.
  double pace = 1.0;
  FlightRules flight;
  GunneryRules gunnery;
  ConditionRules condition;
  PeopleRules people;
  SurrenderRules surrender;
  PowerRules power;
  StanceRules stance;
  RetreatRules retreat;
  BoardingRules boarding;
  FighterRules fighters;
  ScoreRules score;
  PointsRules points;
  CommanderRules commander;
};

}  // namespace sim
