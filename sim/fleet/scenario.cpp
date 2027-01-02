#include "sim/fleet/scenario.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

#include "sim/core/json_reader.hpp"
#include "sim/fleet/points.hpp"

namespace sim {
namespace {

using namespace json_reader;

// One value for each of `kinds`, and none for anything else.
PerGauge<double> gauges(const Json& json, const char* key, std::span<const Gauge> kinds) {
  const Json& entry = json.at(key);
  PerGauge<double> values;
  for (const Gauge gauge : kinds) values[gauge] = not_negative(entry, name(gauge));
  require(entry.size() == kinds.size(), std::string(key) + " lists something unknown");
  return values;
}

// From -100, the worst, to 100.
double opinion(const Json& json, const char* key) {
  const double value = json.at(key).get<double>();
  require(value >= -100.0 && value <= 100.0, std::string(key) + " must be from -100 to 100");
  return value;
}

Humaneness read_humaneness(const Json& json) {
  return {share(json, "quarter"), share(json, "custody")};
}

CommanderRules read_commander(const Json& json) {
  CommanderRules rules;
  rules.decision_seconds = positive(json, "decision_seconds");
  rules.guard_radius = positive(json, "guard_radius");
  rules.prize_distance = positive(json, "prize_distance");
  rules.engage_range_share = share(json, "engage_range_share");
  rules.siege_range_share = share(json, "siege_range_share");
  rules.rush_range_share = share(json, "rush_range_share");
  rules.lure_reach = not_negative(json, "lure_reach");
  rules.withdraw_power = share(json, "withdraw_power");
  rules.return_power = share(json, "return_power");
  rules.withdraw_morale = share(json, "withdraw_morale");
  rules.arm_defenders = share(json, "arm_defenders");
  rules.arm_distance = positive(json, "arm_distance");
  rules.withdraw_distance = positive(json, "withdraw_distance");
  rules.strike_share = share(json, "strike_share");
  rules.strike_distance = positive(json, "strike_distance");
  rules.intercept_distance = positive(json, "intercept_distance");
  rules.leave_hull = share(json, "leave_hull");
  rules.leave_seconds = positive(json, "leave_seconds");
  rules.give_up_seconds = positive(json, "give_up_seconds");
  rules.focus_fire = not_negative(json, "focus_fire");
  rules.fight_shield_share = share(json, "fight_shield_share");
  rules.withdraw_shield_share = share(json, "withdraw_shield_share");
  rules.guard_stern = json.at("guard_stern").get<bool>();
  require(rules.withdraw_power <= rules.return_power, "withdraw_power is above return_power");
  return rules;
}

Rules read_rules(const Json& json) {
  Rules rules;
  rules.tick_seconds = 1.0 / positive(json, "ticks_per_second");
  rules.pace = positive(json, "pace");

  const Json& flight = json.at("flight");
  rules.flight.response_seconds = positive(flight, "response_seconds");
  rules.flight.braking_share = share(flight, "braking_share");
  rules.flight.gravity_compensation = share(flight, "gravity_compensation");
  rules.flight.safe_altitude = positive(flight, "safe_altitude");
  rules.flight.arrival_distance = positive(flight, "arrival_distance");
  rules.flight.corner_room = positive(flight, "corner_room");
  rules.flight.boundary_margin = share(flight, "boundary_margin");
  require(rules.flight.safe_altitude > 1.0, "safe_altitude must be above 1");

  const Json& gunnery = json.at("gunnery");
  rules.gunnery.bow_arc = radians(gunnery, "bow_arc_degrees");
  rules.gunnery.broadside_arc = radians(gunnery, "broadside_arc_degrees");
  rules.gunnery.range_accuracy_loss = share(gunnery, "range_accuracy_loss");
  rules.gunnery.range_damage_loss = share(gunnery, "range_damage_loss");
  rules.gunnery.maneuver_accuracy_loss = share(gunnery, "maneuver_accuracy_loss");
  rules.gunnery.evasion = share(gunnery, "evasion");
  rules.gunnery.facing_arc = radians(gunnery, "facing_arc_degrees");
  rules.gunnery.bow_damage = positive(gunnery, "bow_damage");
  rules.gunnery.stern_damage = positive(gunnery, "stern_damage");
  rules.gunnery.wreck_hull_share = positive(gunnery, "wreck_hull_share");

  const Json& condition = json.at("condition");
  rules.condition.untouched = positive(condition, "untouched");
  const Json& exposure = condition.at("exposure");
  rules.condition.exposure = {gauges(exposure, "bow", kHittable),
                              gauges(exposure, "flank", kHittable),
                              gauges(exposure, "stern", kHittable)};
  rules.condition.restart_share = share(condition, "restart_share");
  rules.condition.repair_seconds = positive(condition, "repair_seconds");
  rules.condition.repair_rest_multiplier = positive(condition, "repair_rest_multiplier");
  rules.condition.repair_limit = share(condition, "repair_limit");
  rules.condition.thin_air_repairs = share(condition, "thin_air_repairs");
  rules.condition.weak_acceleration = share(condition, "weak_acceleration");
  rules.condition.weak_agility = share(condition, "weak_agility");
  rules.condition.weak_reactor = share(condition, "weak_reactor");
  rules.condition.reload_penalty = not_negative(condition, "reload_penalty");
  rules.condition.air_reserve_seconds = positive(condition, "air_reserve_seconds");
  rules.condition.vital_crew_seconds = positive(condition, "vital_crew_seconds");
  require(rules.condition.restart_share < rules.condition.repair_limit,
          "restart_share must be below repair_limit");

  const Json& people = json.at("people");
  rules.people.short_handed_reload = not_negative(people, "short_handed_reload");
  rules.people.short_handed_repairs = share(people, "short_handed_repairs");
  rules.people.recruit_seconds = positive(people, "recruit_seconds");
  rules.people.vital_crew_share = share(people, "vital_crew_share");
  rules.people.defender_floor = share(people, "defender_floor");
  rules.people.arm_share = share(people, "arm_share");
  rules.people.arm_worth = share(people, "arm_worth");
  rules.people.arm_crew_left = share(people, "arm_crew_left");
  rules.people.weak_aim = share(people, "weak_aim");
  const Json& morale = people.at("morale");
  rules.people.casualties = not_negative(morale, "casualties");
  rules.people.shields_down = not_negative(morale, "shields_down");
  rules.people.crossfire_per_second = not_negative(morale, "crossfire_per_second");
  rules.people.friend_lost = not_negative(morale, "friend_lost");
  rules.people.enemy_beaten = not_negative(morale, "enemy_beaten");
  rules.people.news_distance = positive(morale, "news_distance");
  rules.people.rest_per_second = not_negative(morale, "rest_per_second");
  rules.people.company_bonus = positive(morale, "company_bonus");
  rules.people.company_distance = positive(morale, "company_distance");
  rules.people.rally_share = share(morale, "rally_share");
  require(rules.people.vital_crew_share > 0.0, "vital_crew_share must be positive");
  require(rules.people.arm_crew_left > 0.0, "arm_crew_left must be positive");

  const Json& surrender = json.at("surrender");
  rules.surrender.warning_seconds = positive(surrender, "warning_seconds");
  rules.surrender.peace_seconds = positive(surrender, "peace_seconds");
  rules.surrender.mutiny_seconds = positive(surrender, "mutiny_seconds");
  rules.surrender.despised_below = opinion(surrender, "despised_below");
  rules.surrender.early_share = share(surrender, "early_share");
  rules.surrender.defiance = share(surrender, "defiance");
  rules.surrender.mutineer_strength = positive(surrender, "mutineer_strength");
  rules.surrender.max_quell_odds = share(surrender, "max_quell_odds");
  rules.surrender.quell_crew_lost = share(surrender, "quell_crew_lost");
  rules.surrender.quell_defenders_lost = share(surrender, "quell_defenders_lost");
  rules.surrender.quelled_morale = share(surrender, "quelled_morale");
  rules.surrender.lost_for_good = share(surrender, "lost_for_good");
  rules.surrender.defects = share(surrender, "defects");
  require(rules.surrender.lost_for_good + rules.surrender.defects <= 1.0,
          "lost_for_good and defects add up to more than 1");
  rules.surrender.refused_opinion = not_negative(surrender, "refused_opinion");
  rules.surrender.spared_opinion = not_negative(surrender, "spared_opinion");
  rules.surrender.neutral = read_humaneness(surrender.at("neutral"));

  const Json& power = json.at("power");
  rules.power.max_absorption = share(power, "max_absorption");
  rules.power.power_per_damage_absorbed = not_negative(power, "power_per_damage_absorbed");
  rules.power.shield_restart_power = share(power, "shield_restart_power");
  rules.power.rest_multiplier = positive(power, "rest_multiplier");
  rules.power.rest_delay_seconds = not_negative(power, "rest_delay_seconds");
  rules.power.crossfire_angle = radians(power, "crossfire_angle_degrees");
  rules.power.crossfire_seconds = positive(power, "crossfire_seconds");
  rules.power.crossfire_loss = share(power, "crossfire_loss");

  const Json& stance = json.at("stance");
  rules.stance.cautious_range_share = share(stance, "cautious_range_share");
  rules.stance.aggressive_range_share = share(stance, "aggressive_range_share");
  rules.stance.withdraw_power = share(stance, "withdraw_power");
  rules.stance.return_power = share(stance, "return_power");

  const Json& retreat = json.at("retreat");
  rules.retreat.warning_power = share(retreat, "warning_power");
  rules.retreat.safe_reach_share = positive(retreat, "safe_reach_share");
  rules.retreat.rested_power = share(retreat, "rested_power");

  const Json& boarding = json.at("boarding");
  rules.boarding.range = positive(boarding, "range");
  rules.boarding.leash = positive(boarding, "leash");
  rules.boarding.max_relative_speed = positive(boarding, "max_relative_speed");
  rules.boarding.max_target_power = share(boarding, "max_target_power");
  rules.boarding.duration_seconds = positive(boarding, "duration_seconds");
  rules.boarding.max_active_parties = count(boarding, "max_active_parties");
  rules.boarding.base_odds = share(boarding, "base_odds");
  rules.boarding.disabled_bonus = share(boarding, "disabled_bonus");
  rules.boarding.hull_damage_bonus = share(boarding, "hull_damage_bonus");
  rules.boarding.undefended_bonus = share(boarding, "undefended_bonus");
  rules.boarding.defenders_killed = share(boarding, "defenders_killed");
  rules.boarding.crew_killed = share(boarding, "crew_killed");
  rules.boarding.sabotage = share(boarding, "sabotage");
  rules.boarding.min_odds = share(boarding, "min_odds");
  rules.boarding.max_odds = share(boarding, "max_odds");

  const Json& fighters = json.at("fighters");
  rules.fighters.speed = positive(fighters, "speed");
  rules.fighters.acceleration = positive(fighters, "acceleration");
  rules.fighters.endurance_seconds = positive(fighters, "endurance_seconds");
  rules.fighters.rearm_seconds = not_negative(fighters, "rearm_seconds");
  rules.fighters.strike_range = positive(fighters, "strike_range");
  rules.fighters.damage_per_second = positive(fighters, "damage_per_second");
  rules.fighters.anti_aircraft_range = positive(fighters, "anti_aircraft_range");
  rules.fighters.defense_aboard = not_negative(fighters, "defense_aboard");
  rules.fighters.dogfight_range = positive(fighters, "dogfight_range");
  rules.fighters.dogfight_rate = positive(fighters, "dogfight_rate");
  rules.fighters.guard_distance = positive(fighters, "guard_distance");
  rules.fighters.boarding_defense = share(fighters, "boarding_defense");
  rules.fighters.effects = gauges(fighters, "effects", kHittable);

  const Json& score = json.at("score");
  rules.score.objective = not_negative(score, "objective");
  rules.score.enemy_losses = not_negative(score, "enemy_losses");
  rules.score.own_losses = not_negative(score, "own_losses");
  rules.score.seized = share(score, "seized");
  rules.score.destroyed = share(score, "destroyed");
  rules.score.disabled = share(score, "disabled");
  require(std::abs(rules.score.objective + rules.score.enemy_losses + rules.score.own_losses -
                   100.0) < 1e-9,
          "score weights must add up to 100");

  const Json& points = json.at("points");
  rules.points.hull = not_negative(points, "per_hull");
  rules.points.shields = not_negative(points, "per_shield");
  rules.points.firepower = not_negative(points, "per_firepower");
  rules.points.anti_aircraft = not_negative(points, "per_anti_aircraft");
  rules.points.fighter = not_negative(points, "per_fighter");
  rules.points.boarding_craft = not_negative(points, "per_boarding_craft");
  rules.points.acceleration = not_negative(points, "per_acceleration");
  rules.points.crew = not_negative(points, "per_thousand_crew") / 1e3;
  rules.points.defenders = not_negative(points, "per_thousand_defenders") / 1e3;
  rules.points.population = not_negative(points, "per_million_people") / 1e6;

  rules.commander = read_commander(json.at("commander"));
  return rules;
}

template <typename Item>
Item find_by_id(const std::vector<Item>& items, const std::string& id, const std::string& kind) {
  const auto found = std::ranges::find(items, id, &Item::id);
  require(found != items.end(), "unknown " + kind + ": " + id);
  return *found;
}

std::vector<Weapon> read_weapons(const Json& json) {
  std::vector<Weapon> weapons;
  for (const auto& [id, entry] : json.items()) {
    Weapon weapon;
    weapon.id = id;
    weapon.powered = entry.at("powered").get<bool>();
    weapon.damage = positive(entry, "damage");
    weapon.range = positive(entry, "range");
    weapon.accuracy = share(entry, "accuracy");
    weapon.reload_seconds = positive(entry, "reload_seconds");
    weapon.power_per_shot = not_negative(entry, "power_per_shot");
    weapon.effects = gauges(entry, "effects", kHittable);
    weapons.push_back(weapon);
  }
  return weapons;
}

Arc read_arc(const std::string& name) {
  if (name == "bow") return Arc::kBow;
  if (name == "broadside") return Arc::kBroadside;
  require(name == "all", "unknown arc: " + name);
  return Arc::kAll;
}

std::vector<ShipClass> read_ship_classes(const Json& json, const std::vector<Weapon>& weapons,
                                         const PointsRules& points) {
  std::vector<ShipClass> classes;
  for (const auto& [id, entry] : json.items()) {
    ShipClass ship_class;
    ship_class.id = id;
    ship_class.length = positive(entry, "length");
    ship_class.max_acceleration = not_negative(entry, "max_acceleration");
    ship_class.cruise_speed = not_negative(entry, "cruise_speed");
    ship_class.turn_rate = radians(entry, "turn_degrees_per_second");
    ship_class.hull = positive(entry, "hull");
    ship_class.gauges = gauges(entry, "gauges", kGauges);
    for (const Gauge gauge : kGauges) {
      const bool needed = gauge != Gauge::kEngines || ship_class.max_acceleration > 0.0;
      require((ship_class.gauges[gauge] > 0.0) == needed,
              id + (needed ? " needs " : " must not have ") + name(gauge));
    }
    ship_class.power_capacity = positive(entry, "power_capacity");
    ship_class.reactor_output = not_negative(entry, "reactor_output");
    ship_class.shield_rating = share(entry, "shield_rating");
    ship_class.boarding_craft = count(entry, "boarding_craft");
    ship_class.boarding_defense = share(entry, "boarding_defense");
    ship_class.fighters = not_negative(entry, "fighters");
    ship_class.anti_aircraft = not_negative(entry, "anti_aircraft");
    ship_class.crew = positive(entry, "crew");
    ship_class.defenders = positive(entry, "defenders");
    ship_class.population = not_negative(entry, "population");
    for (const Json& battery : entry.at("batteries")) {
      ship_class.batteries.push_back(
          {find_by_id(weapons, battery.at("weapon").get<std::string>(), "weapon"),
           read_arc(battery.at("arc").get<std::string>()), count(battery, "guns")});
    }
    require(full_points(ship_class, points) > 0.0, id + " is worth no points");
    classes.push_back(ship_class);
  }
  return classes;
}

ShipId find_ship(const std::vector<ShipSetup>& ships, const std::string& name) {
  const auto found = std::ranges::find(ships, name, &ShipSetup::name);
  require(found != ships.end(), "unknown ship: " + name);
  return {static_cast<std::size_t>(found - ships.begin())};
}

// Supports the commands that scripts have needed so far.
Command read_command(const Json& json, const std::vector<ShipSetup>& ships) {
  const auto kind = json.at("command").get<std::string>();
  const ShipId ship = find_ship(ships, json.at("ship").get<std::string>());
  if (kind == "set_course") {
    SetCourse course{ship, {}, {}};
    for (const Json& waypoint : json.at("waypoints")) course.waypoints.push_back(vec2(waypoint));
    return course;
  }
  if (kind == "hold_orbit") return HoldOrbit{ship, positive(json, "radius")};
  require(kind == "hold_range", "unknown command: " + kind);
  return HoldRange{ship, find_ship(ships, json.at("target").get<std::string>()),
                   positive(json, "range")};
}

Objective read_objective(const Json& json, const std::vector<ShipSetup>& ships) {
  const auto type = json.at("type").get<std::string>();
  Objective objective;
  const auto read_target = [&](Side side) {
    objective.target = find_ship(ships, json.at("target").get<std::string>());
    require(ships[objective.target->index].side == side,
            "the target of this objective is on the wrong side");
  };
  if (type == "destroy") {
    objective.kind = ObjectiveKind::kDestroy;
    read_target(Side::kEnemy);
  } else if (type == "protect") {
    objective.kind = ObjectiveKind::kProtect;
    read_target(Side::kPlayer);
    objective.until_seconds = positive(json, "until_seconds");
  } else if (type == "defeat") {
    objective.kind = ObjectiveKind::kDefeat;
  } else if (type == "wound") {
    objective.kind = ObjectiveKind::kWound;
    objective.share = share(json, "share");
    require(objective.share > 0.0, "share must be positive");
  } else {
    require(type == "take", "unknown objective type: " + type);
    objective.kind = ObjectiveKind::kTake;
    read_target(Side::kEnemy);
    objective.hold_seconds = positive(json, "hold_seconds");
    objective.hold_radius = positive(json, "hold_radius");
  }
  objective.must_withdraw = json.value("withdraw", false);
  return objective;
}

Side read_side(const std::string& name) {
  if (name == "player") return Side::kPlayer;
  require(name == "enemy", "unknown side: " + name);
  return Side::kEnemy;
}

// A ship must start in the battle wherever scatter puts it, and be able to stay there.
void check_start(const ShipSetup& setup, const Scenario& scenario) {
  const double scatter = scenario.start_scatter;
  for (const Vec2 corner : {Vec2{scatter, scatter}, Vec2{scatter, -scatter},
                            Vec2{-scatter, scatter}, Vec2{-scatter, -scatter}}) {
    require(boundary_share(scenario.bodies, setup.motion.position + corner) < 1.0,
            setup.name + " may start outside the boundary");
  }
  for (const Body& body : scenario.bodies) {
    require(
        length(setup.motion.position - body.position) - length({scatter, scatter}) > body.radius,
        setup.name + " may start inside a planet or moon");
    // Worn engines must be enough too, so that only a ship whose engines have failed can fall.
    const double weakest =
        setup.ship_class.max_acceleration * scenario.rules.condition.weak_acceleration;
    require(weakest == 0.0 || can_stay_safe(weakest, body, scenario.rules.flight),
            setup.ship_class.id + " is too weak to stay clear of every body");
  }
}

Scenario read_scenario(const Json& json, const Rules& rules,
                       const std::vector<ShipClass>& classes) {
  const auto to_ticks = [&](double seconds) { return std::llround(seconds / rules.tick_seconds); };

  Scenario scenario;
  scenario.rules = rules;
  scenario.title = json.at("title").get<std::string>();
  scenario.briefing = json.at("briefing").get<std::string>();
  scenario.duration_ticks = to_ticks(positive(json, "duration_seconds"));
  scenario.start_scatter = not_negative(json, "start_scatter");

  for (const Json& body : json.at("bodies")) {
    scenario.bodies.push_back({vec2(body, "position"), positive(body, "mu"),
                               positive(body, "radius"), positive(body, "jump_radius")});
    require(can_stay_safe(rules.fighters.acceleration, scenario.bodies.back(), rules.flight),
            "fighters are too weak to stay clear of every body");
    for (std::size_t i = 0; i + 1 < scenario.bodies.size(); ++i) {
      require(far_apart(scenario.bodies[i], scenario.bodies.back(), rules.flight),
              "bodies are too close together");
    }
  }
  require(!scenario.bodies.empty(), "bodies must not be empty");

  for (const Json& ship : json.at("ships")) {
    ShipSetup setup;
    setup.name = ship.at("name").get<std::string>();
    setup.side = read_side(ship.at("side").get<std::string>());
    setup.ship_class = find_by_id(classes, ship.at("class").get<std::string>(), "ship class");
    setup.motion = {vec2(ship, "position"), vec2(ship, "velocity")};
    setup.heading = radians(ship, "heading_degrees");
    if (ship.contains("arrives_at_seconds")) {
      setup.arrives_at_seconds = positive(ship, "arrives_at_seconds");
    }
    add_ship(scenario, setup);
  }
  scenario.standing.enemy = rules.surrender.neutral;
  if (json.contains("standing")) {
    const Json& standing = json.at("standing");
    scenario.standing = {opinion(standing, "opinion"), opinion(standing, "reputation"),
                         read_humaneness(standing.at("enemy"))};
  }
  if (json.contains("objective")) {
    scenario.objective = read_objective(json.at("objective"), scenario.ships);
  }
  for (const Json& entry : json.at("script")) {
    scenario.script.push_back(
        {to_ticks(not_negative(entry, "at_seconds")), read_command(entry, scenario.ships)});
  }
  // Stable, so commands listed for the same tick keep their order in the file.
  std::ranges::stable_sort(scenario.script, {}, &ScriptedCommand::tick);
  return scenario;
}

std::vector<StartPlace> read_places(const Json& json, const char* key) {
  std::vector<StartPlace> places;
  for (const Json& place : json.at(key)) {
    places.push_back(
        {{vec2(place, "position"), vec2(place, "velocity")}, radians(place, "heading_degrees")});
  }
  require(!places.empty(), std::string(key) + " must not be empty");
  return places;
}

// Puts ships in the first free places, in order.
void add_fleet(Scenario& scenario, Side side, const std::vector<StartPlace>& places,
               std::span<const FleetShip> fleet) {
  require(!fleet.empty(), "each side needs a ship");
  require(fleet.size() <= places.size(), "the battle has too few places for this fleet");
  for (std::size_t i = 0; i < fleet.size(); ++i) {
    const FleetShip& ship = fleet[i];
    require(ship.condition.hull > 0.0 && ship.condition.gauges[Gauge::kCrew] > 0.0,
            ship.name + " is in no state to fight");
    add_ship(scenario, {ship.name, side, ship.ship_class, places[i].motion, places[i].heading, 0.0,
                        ship.condition});
  }
}

// Each level lists only what differs from the commander in rules.json.
std::vector<Difficulty> read_difficulties(const Json& json, const Json& base) {
  std::vector<Difficulty> levels;
  for (const Json& entry : json) {
    Json commander = base;
    for (const auto& [key, value] : entry.at("commander").items()) {
      require(base.contains(key), "unknown commander value: " + key);
      commander[key] = value;
    }
    levels.push_back({entry.at("id").get<std::string>(), entry.at("name").get<std::string>(),
                      entry.at("description").get<std::string>(), read_commander(commander)});
    require(std::ranges::count(levels, levels.back().id, &Difficulty::id) == 1,
            "duplicate difficulty: " + levels.back().id);
  }
  require(!levels.empty(), "there must be at least one difficulty");
  return levels;
}

}  // namespace

void add_ship(Scenario& scenario, const ShipSetup& setup) {
  require(std::ranges::find(scenario.ships, setup.name, &ShipSetup::name) == scenario.ships.end(),
          "duplicate ship name: " + setup.name);
  check_start(setup, scenario);
  scenario.ships.push_back(setup);
}

std::vector<Difficulty> load_difficulties(const std::filesystem::path& data_dir) {
  const Json base = read_file(data_dir / "rules.json",
                              [](const Json& json) { return Json(json.at("commander")); });
  return read_file(data_dir / "difficulties.json",
                   [&](const Json& json) { return read_difficulties(json, base); });
}

Rules load_rules(const std::filesystem::path& data_dir) {
  return read_file(data_dir / "rules.json", read_rules);
}

std::vector<ShipClass> load_ship_classes(const std::filesystem::path& data_dir) {
  const PointsRules points = load_rules(data_dir).points;
  const auto weapons = read_file(data_dir / "weapons.json", read_weapons);
  return read_file(data_dir / "ship_classes.json",
                   [&](const Json& json) { return read_ship_classes(json, weapons, points); });
}

Scenario load_scenario(const std::filesystem::path& data_dir, const std::string& name) {
  const Rules rules = load_rules(data_dir);
  const auto classes = load_ship_classes(data_dir);
  return read_file(data_dir / "scenarios" / (name + ".json"),
                   [&](const Json& json) { return read_scenario(json, rules, classes); });
}

Scenario read_level(const std::filesystem::path& data_dir, const std::string& text) {
  const Json json = Json::parse(text, nullptr, false);
  require(json.is_object(), "this is not a level");
  const Scenario level = [&] {
    try {
      return read_scenario(json, load_rules(data_dir), load_ship_classes(data_dir));
    } catch (const Json::exception& error) {
      throw std::runtime_error(std::string("something in the level is missing or damaged: ") +
                               error.what());
    }
  }();
  require(level.objective.has_value(), "the level has no objective");
  require(std::ranges::any_of(level.ships,
                              [](const ShipSetup& ship) {
                                return ship.side == Side::kPlayer &&
                                       ship.arrives_at_seconds <= 0.0 &&
                                       ship.ship_class.max_acceleration > 0.0;
                              }),
          "you need a ship that can move and is there from the start");
  require(std::ranges::find(level.ships, Side::kEnemy, &ShipSetup::side) != level.ships.end(),
          "there is no enemy");
  return level;
}

BattleTemplate load_battle_template(const std::filesystem::path& file,
                                    const std::filesystem::path& data_dir) {
  const Rules rules = load_rules(data_dir);
  const auto classes = load_ship_classes(data_dir);
  return read_file(file, [&](const Json& json) {
    BattleTemplate battle{read_scenario(json, rules, classes), read_places(json, "player_places"),
                          read_places(json, "enemy_places")};
    // Any class may be sent anywhere, so every place has to suit all of those that can fly.
    for (const ShipClass& ship_class : classes) {
      if (ship_class.max_acceleration <= 0.0) continue;
      for (const auto* places : {&battle.player_places, &battle.enemy_places}) {
        for (const StartPlace& place : *places) {
          check_start({ship_class.id, Side::kPlayer, ship_class, place.motion, place.heading, 0.0,
                       std::nullopt},
                      battle.scenario);
        }
      }
    }
    return battle;
  });
}

Scenario build_scenario(const BattleTemplate& battle, std::span<const FleetShip> player,
                        std::span<const FleetShip> enemy, const Standing& standing) {
  Scenario scenario = battle.scenario;
  scenario.standing = standing;
  add_fleet(scenario, Side::kPlayer, battle.player_places, player);
  add_fleet(scenario, Side::kEnemy, battle.enemy_places, enemy);
  return scenario;
}

}  // namespace sim
