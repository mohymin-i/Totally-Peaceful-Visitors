// Runs a scripted scenario without graphics and prints the result.

#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>

#include "sim/core/random.hpp"
#include "sim/fleet/scenario.hpp"
#include "sim/fleet/scenario_runner.hpp"

int main(int argc, char** argv) {
  if (argc != 4) {
    std::cerr << "usage: run_scenario <data-dir> <scenario> <seed>\n";
    return EXIT_FAILURE;
  }
  try {
    const sim::Scenario scenario = sim::load_scenario(argv[1], argv[2]);
    sim::Random random(std::stoull(argv[3]));
    sim::ScenarioRunner runner(scenario, random);
    while (!runner.finished()) runner.step();

    const sim::Battle& battle = runner.battle();
    std::cout << std::fixed << std::setprecision(3);
    for (const sim::Ship& ship : battle.ships()) {
      const sim::Motion& motion = ship.motion;
      std::cout << ship.name << " (" << ship.ship_class.id << "): position " << motion.position.x
                << ", " << motion.position.y << "  velocity " << motion.velocity.x << ", "
                << motion.velocity.y << (ship.destroyed ? "  destroyed" : "") << '\n';
    }
    std::cout << "ticks " << battle.tick() << "  state " << std::hex << battle.state_hash() << '\n';
  } catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
