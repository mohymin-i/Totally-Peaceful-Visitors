#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "sim/fleet/command.hpp"
#include "sim/physics/orbit.hpp"

namespace sim {

struct ShipClass {
  std::string id;
  double max_acceleration = 0.0;
};

struct Body {
  Vec2 position;
  double mu = 0.0;
  double radius = 0.0;
};

struct ShipSetup {
  std::string name;
  ShipClass ship_class;
  Motion motion;
};

struct ScriptedCommand {
  std::int64_t tick = 0;
  Command command;
};

struct Scenario {
  double tick_seconds = 0.0;
  std::int64_t duration_ticks = 0;
  // Each ship starts up to this far from its listed position on each axis.
  double start_scatter = 0.0;
  std::vector<Body> bodies;
  std::vector<ShipSetup> ships;
  // Ordered by tick.
  std::vector<ScriptedCommand> script;
};

// Reads `data_dir`/scenarios/`name`.json and the shared files it depends on.
// Throws std::runtime_error naming the file if anything is missing or invalid.
Scenario load_scenario(const std::filesystem::path& data_dir, const std::string& name);

}  // namespace sim
