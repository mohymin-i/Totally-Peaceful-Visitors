#include "sim/fleet/scenario_runner.hpp"

#include <stdexcept>
#include <string>

namespace sim {

ScenarioRunner::ScenarioRunner(const Scenario& scenario, Random& random)
    : scenario_(scenario), battle_(scenario, random) {}

void ScenarioRunner::step() {
  while (next_command_ < scenario_.script.size() &&
         scenario_.script[next_command_].tick <= battle_.tick()) {
    if (battle_.submit(scenario_.script[next_command_].command) != CommandResult::kAccepted) {
      throw std::runtime_error("scripted command " + std::to_string(next_command_) +
                               " was rejected at tick " + std::to_string(battle_.tick()));
    }
    ++next_command_;
  }
  battle_.step();
}

}  // namespace sim
