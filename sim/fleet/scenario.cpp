#include "sim/fleet/scenario.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <numbers>
#include <stdexcept>

namespace sim {
namespace {

using Json = nlohmann::json;

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

double positive(const Json& json, const char* key) {
  const double value = json.at(key).get<double>();
  require(value > 0.0, std::string(key) + " must be positive");
  return value;
}

double not_negative(const Json& json, const char* key) {
  const double value = json.at(key).get<double>();
  require(value >= 0.0, std::string(key) + " must not be negative");
  return value;
}

// A share, chance or other value from 0 to 1.
double share(const Json& json, const char* key) {
  const double value = json.at(key).get<double>();
  require(value >= 0.0 && value <= 1.0, std::string(key) + " must be from 0 to 1");
  return value;
}

int count(const Json& json, const char* key) {
  const int value = json.at(key).get<int>();
  require(value >= 0, std::string(key) + " must not be negative");
  return value;
}

// Data files use degrees because they are easier to read and edit.
double radians(const Json& json, const char* key) {
  return json.at(key).get<double>() * std::numbers::pi / 180.0;
}

Vec2 vec2(const Json& value) {
  require(value.is_array() && value.size() == 2, "expected [x, y]");
  return {value[0].get<double>(), value[1].get<double>()};
}

Vec2 vec2(const Json& json, const char* key) { return vec2(json.at(key)); }

// Parses a file and passes it to `read`, adding the file name to any error.
template <typename Read>
auto read_file(const std::filesystem::path& path, Read read) {
  try {
    std::ifstream file(path);
    require(file.is_open(), "cannot open file");
    return read(Json::parse(file));
  } catch (const std::exception& error) {
    throw std::runtime_error(path.string() + ": " + error.what());
  }
}

Rules read_rules(const Json& json) {
  Rules rules;
  rules.tick_seconds = 1.0 / positive(json, "ticks_per_second");

  const Json& flight = json.at("flight");
  rules.flight.response_seconds = positive(flight, "response_seconds");
  rules.flight.braking_share = share(flight, "braking_share");
  rules.flight.gravity_compensation = share(flight, "gravity_compensation");
  rules.flight.safe_altitude = positive(flight, "safe_altitude");
  rules.flight.arrival_distance = positive(flight, "arrival_distance");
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
  rules.gunnery.engine_hull_share = positive(gunnery, "engine_hull_share");

  const Json& power = json.at("power");
  rules.power.max_absorption = share(power, "max_absorption");
  rules.power.power_per_damage_absorbed = not_negative(power, "power_per_damage_absorbed");
  rules.power.shield_restart_power = share(power, "shield_restart_power");
  rules.power.rest_multiplier = positive(power, "rest_multiplier");
  rules.power.rest_delay_seconds = not_negative(power, "rest_delay_seconds");

  const Json& stance = json.at("stance");
  rules.stance.cautious_range_share = share(stance, "cautious_range_share");
  rules.stance.aggressive_range_share = share(stance, "aggressive_range_share");
  rules.stance.withdraw_power = share(stance, "withdraw_power");
  rules.stance.return_power = share(stance, "return_power");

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

  const Json& commander = json.at("commander");
  rules.commander.decision_seconds = positive(commander, "decision_seconds");
  rules.commander.guard_radius = positive(commander, "guard_radius");
  rules.commander.prize_distance = positive(commander, "prize_distance");
  rules.commander.engage_range_share = share(commander, "engage_range_share");
  rules.commander.withdraw_power = share(commander, "withdraw_power");
  rules.commander.return_power = share(commander, "return_power");
  rules.commander.withdraw_distance = positive(commander, "withdraw_distance");
  rules.commander.strike_share = share(commander, "strike_share");
  rules.commander.strike_distance = positive(commander, "strike_distance");
  rules.commander.intercept_distance = positive(commander, "intercept_distance");
  rules.commander.leave_hull = share(commander, "leave_hull");
  rules.commander.leave_seconds = positive(commander, "leave_seconds");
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

std::vector<ShipClass> read_ship_classes(const Json& json, const std::vector<Weapon>& weapons) {
  std::vector<ShipClass> classes;
  for (const auto& [id, entry] : json.items()) {
    ShipClass ship_class;
    ship_class.id = id;
    ship_class.length = positive(entry, "length");
    ship_class.max_acceleration = not_negative(entry, "max_acceleration");
    ship_class.cruise_speed = not_negative(entry, "cruise_speed");
    ship_class.turn_rate = radians(entry, "turn_degrees_per_second");
    ship_class.hull = positive(entry, "hull");
    ship_class.power_capacity = positive(entry, "power_capacity");
    ship_class.reactor_output = not_negative(entry, "reactor_output");
    ship_class.shield_rating = share(entry, "shield_rating");
    ship_class.boarding_craft = count(entry, "boarding_craft");
    ship_class.boarding_defense = share(entry, "boarding_defense");
    ship_class.fighters = not_negative(entry, "fighters");
    ship_class.anti_aircraft = not_negative(entry, "anti_aircraft");
    ship_class.score_value = positive(entry, "score_value");
    for (const Json& battery : entry.at("batteries")) {
      ship_class.batteries.push_back(
          {find_by_id(weapons, battery.at("weapon").get<std::string>(), "weapon"),
           read_arc(battery.at("arc").get<std::string>()), count(battery, "guns")});
    }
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
    require(setup.ship_class.max_acceleration == 0.0 ||
                can_stay_safe(setup.ship_class.max_acceleration, body, scenario.rules.flight),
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
    require(std::ranges::find(scenario.ships, setup.name, &ShipSetup::name) == scenario.ships.end(),
            "duplicate ship name: " + setup.name);
    setup.side = read_side(ship.at("side").get<std::string>());
    setup.ship_class = find_by_id(classes, ship.at("class").get<std::string>(), "ship class");
    setup.motion = {vec2(ship, "position"), vec2(ship, "velocity")};
    setup.heading = radians(ship, "heading_degrees");
    if (ship.contains("arrives_at_seconds")) {
      setup.arrives_at_seconds = positive(ship, "arrives_at_seconds");
    }
    check_start(setup, scenario);
    scenario.ships.push_back(setup);
  }
  if (json.contains("objective")) {
    scenario.objective = find_ship(scenario.ships, json.at("objective").get<std::string>());
  }
  for (const Json& entry : json.at("script")) {
    scenario.script.push_back(
        {to_ticks(not_negative(entry, "at_seconds")), read_command(entry, scenario.ships)});
  }
  // Stable, so commands listed for the same tick keep their order in the file.
  std::ranges::stable_sort(scenario.script, {}, &ScriptedCommand::tick);
  return scenario;
}

}  // namespace

Scenario load_scenario(const std::filesystem::path& data_dir, const std::string& name) {
  const Rules rules = read_file(data_dir / "rules.json", read_rules);
  const auto weapons = read_file(data_dir / "weapons.json", read_weapons);
  const auto classes = read_file(data_dir / "ship_classes.json", [&](const Json& json) {
    return read_ship_classes(json, weapons);
  });
  return read_file(data_dir / "scenarios" / (name + ".json"),
                   [&](const Json& json) { return read_scenario(json, rules, classes); });
}

}  // namespace sim
