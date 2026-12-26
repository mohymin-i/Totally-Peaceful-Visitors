#include "sim/fleet/scenario.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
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

Vec2 vec2(const Json& json, const char* key) {
  const Json& value = json.at(key);
  require(value.is_array() && value.size() == 2, std::string(key) + " must be [x, y]");
  return {value[0].get<double>(), value[1].get<double>()};
}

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

std::vector<ShipClass> read_ship_classes(const Json& json) {
  std::vector<ShipClass> classes;
  for (const auto& [id, entry] : json.items()) {
    classes.push_back({id, positive(entry, "max_acceleration")});
  }
  return classes;
}

ShipClass find_class(const std::vector<ShipClass>& classes, const std::string& id) {
  const auto found = std::ranges::find(classes, id, &ShipClass::id);
  require(found != classes.end(), "unknown ship class: " + id);
  return *found;
}

ShipId find_ship(const std::vector<ShipSetup>& ships, const std::string& name) {
  const auto found = std::ranges::find(ships, name, &ShipSetup::name);
  require(found != ships.end(), "unknown ship: " + name);
  return {static_cast<std::size_t>(found - ships.begin())};
}

Command read_command(const Json& json, const std::vector<ShipSetup>& ships) {
  const auto kind = json.at("command").get<std::string>();
  require(kind == "burn", "unknown command: " + kind);
  return Burn{find_ship(ships, json.at("ship").get<std::string>()), vec2(json, "velocity_change")};
}

Scenario read_scenario(const Json& json, double tick_seconds,
                       const std::vector<ShipClass>& classes) {
  const auto to_ticks = [&](double seconds) { return std::llround(seconds / tick_seconds); };

  Scenario scenario;
  scenario.tick_seconds = tick_seconds;
  scenario.duration_ticks = to_ticks(positive(json, "duration_seconds"));
  scenario.start_scatter = not_negative(json, "start_scatter");

  for (const Json& body : json.at("bodies")) {
    scenario.bodies.push_back(
        {vec2(body, "position"), positive(body, "mu"), positive(body, "radius")});
  }
  for (const Json& ship : json.at("ships")) {
    const auto name = ship.at("name").get<std::string>();
    require(std::ranges::find(scenario.ships, name, &ShipSetup::name) == scenario.ships.end(),
            "duplicate ship name: " + name);
    scenario.ships.push_back({name,
                              find_class(classes, ship.at("class").get<std::string>()),
                              {vec2(ship, "position"), vec2(ship, "velocity")}});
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
  const double tick_seconds = read_file(data_dir / "simulation.json", [](const Json& json) {
    return 1.0 / positive(json, "ticks_per_second");
  });
  const auto classes = read_file(data_dir / "ship_classes.json", read_ship_classes);
  return read_file(data_dir / "scenarios" / (name + ".json"),
                   [&](const Json& json) { return read_scenario(json, tick_seconds, classes); });
}

}  // namespace sim
