#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "sim/fleet/command.hpp"
#include "sim/fleet/flight.hpp"
#include "sim/fleet/objective.hpp"
#include "sim/fleet/rules.hpp"
#include "sim/fleet/ship.hpp"

namespace sim {

struct ShipSetup {
  std::string name;
  Side side = Side::kPlayer;
  ShipClass ship_class;
  Motion motion;
  double heading = 0.0;
  double arrives_at_seconds = 0.0;
  // As good as new without one.
  std::optional<ShipCondition> condition = std::nullopt;
};

struct ScriptedCommand {
  std::int64_t tick = 0;
  Command command;
};

struct Scenario {
  Rules rules;
  std::string title;
  std::string briefing;
  // Longest time a run without a player may take.
  std::int64_t duration_ticks = 0;
  // Each ship starts up to this far from its listed position on each axis.
  double start_scatter = 0.0;
  // The planet comes first, then its moons. Together they shape the boundary.
  std::vector<Body> bodies;
  std::vector<ShipSetup> ships;
  // Without one, there is no AI and the script alone drives the battle.
  std::optional<Objective> objective;
  // Neutral unless the scenario says otherwise.
  Standing standing;
  // Ordered by tick.
  std::vector<ScriptedCommand> script;
};

struct StartPlace {
  Motion motion;
  double heading = 0.0;
};

// A battle that any two fleets can fight. The scenario already holds the ships that are always
// there, such as a station.
struct BattleTemplate {
  Scenario scenario;
  std::vector<StartPlace> player_places;
  std::vector<StartPlace> enemy_places;
};

struct FleetShip {
  std::string name;
  ShipClass ship_class;
  ShipCondition condition;
};

Rules load_rules(const std::filesystem::path& data_dir);
std::vector<ShipClass> load_ship_classes(const std::filesystem::path& data_dir);

// Reads a template from `file`, and the shared files it depends on from `data_dir`. Throws like
// load_scenario.
BattleTemplate load_battle_template(const std::filesystem::path& file,
                                    const std::filesystem::path& data_dir);

// Throws std::runtime_error if the fleets do not fit the battle or cannot fight.
Scenario build_scenario(const BattleTemplate& battle, std::span<const FleetShip> player,
                        std::span<const FleetShip> enemy, const Standing& standing);

// Adds a ship by the same rules as one from a file. Throws std::runtime_error if its name is taken,
// or if it could not start or stay safely where it is put.
void add_ship(Scenario& scenario, const ShipSetup& setup);

// Reads `data_dir`/scenarios/`name`.json and the shared files it depends on.
// Throws std::runtime_error naming the file if anything is missing or invalid.
Scenario load_scenario(const std::filesystem::path& data_dir, const std::string& name);

// Reads a scenario from text instead of a file, for levels that players make. It must also be
// playable: there is an objective, an enemy, and a ship of the player's that can maneuver and is
// there from the start. Throws std::runtime_error saying what is wrong.
Scenario read_level(const std::filesystem::path& data_dir, const std::string& text);

// Reads `data_dir`/difficulties.json, from easiest to hardest. Throws like load_scenario.
std::vector<Difficulty> load_difficulties(const std::filesystem::path& data_dir);

}  // namespace sim
