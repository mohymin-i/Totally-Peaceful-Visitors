#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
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

// Reads `data_dir`/scenarios/`name`.json and the shared files it depends on.
// Throws std::runtime_error naming the file if anything is missing or invalid.
Scenario load_scenario(const std::filesystem::path& data_dir, const std::string& name);

// Reads `data_dir`/difficulties.json, from easiest to hardest. Throws like load_scenario.
std::vector<Difficulty> load_difficulties(const std::filesystem::path& data_dir);

}  // namespace sim
