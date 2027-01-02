// Runs a scenario without graphics, with the AI on both sides, and prints the result.
// With a battle count, runs that many seeds and prints a summary instead. A tactic
// changes how the player's side fights, and a difficulty how the enemy does.

#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

#include "sim/fleet/scenario.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace {

const char* status_name(sim::ShipStatus status) {
  constexpr std::array kNames{"not arrived", "active",   "disabled",    "destroyed",
                              "seized",      "departed", "surrendered", "mutinied"};
  return kNames[static_cast<std::size_t>(status)];
}

void run_one(const sim::Scenario& scenario, std::uint64_t seed) {
  sim::ScenarioRunner runner(scenario, sim::Random(seed));
  while (!runner.finished()) {
    runner.step();
    const sim::Battle& battle = runner.battle();
    for (const sim::Event& event : battle.events()) {
      constexpr std::array kNames{"arrives",
                                  "",
                                  "is disabled",
                                  "is destroyed",
                                  "leaves",
                                  "boards",
                                  "seizes",
                                  "loses its party on",
                                  "launches fighters toward",
                                  "recovers fighters",
                                  "loses a swarm",
                                  "loses its shields",
                                  "has its shields back",
                                  "can no longer use its",
                                  "has repaired its",
                                  "has only its vital crew left",
                                  "wavers",
                                  "is steady again",
                                  "surrenders",
                                  "mutinies",
                                  "puts down its mutiny",
                                  "is lost to its mutiny",
                                  "fires on the surrendered",
                                  "loses its prize to scuttling,",
                                  "has rested"};
      if (event.kind == sim::EventKind::kSalvo) continue;
      std::cout << std::setw(6) << static_cast<int>(battle.seconds()) << "s  "
                << battle.ship(event.ship).name << ' '
                << kNames[static_cast<std::size_t>(event.kind)];
      if (event.target != event.ship) std::cout << ' ' << battle.ship(event.target).name;
      if (event.gauge) {
        std::cout << (event.kind == sim::EventKind::kBoardingLost ? ", but wrecked its " : " ")
                  << name(*event.gauge);
      }
      std::cout << '\n';
    }
  }
  const sim::Battle& battle = runner.battle();
  for (const sim::Ship& ship : battle.ships()) {
    std::cout << ship.name << " (" << ship.ship_class.id << "): " << status_name(ship.status)
              << ", hull " << static_cast<int>(100.0 * ship.hull_fraction()) << "%, power "
              << static_cast<int>(100.0 * ship.power_fraction()) << '%';
    for (const sim::Gauge gauge : sim::kGauges) {
      std::cout << ", " << name(gauge) << ' '
                << static_cast<int>(100.0 * ship.gauge_fraction(gauge)) << '%';
    }
    std::cout << '\n';
  }
  std::cout << "score " << battle.score() << "  seconds " << battle.seconds() << "  state "
            << std::hex << battle.state_hash() << '\n';
}

sim::Tactic parse_tactic(const std::string& name) {
  if (name == "standard") return sim::Tactic::kStandard;
  if (name == "no_rotation") return sim::Tactic::kNoRotation;
  if (name == "brawl") return sim::Tactic::kBrawl;
  if (name == "rush") return sim::Tactic::kRush;
  throw std::runtime_error("unknown tactic: " + name);
}

sim::CommanderRules find_difficulty(const std::string& data_dir, const std::string& id) {
  for (const sim::Difficulty& level : sim::load_difficulties(data_dir)) {
    if (level.id == id) return level.commander;
  }
  throw std::runtime_error("unknown difficulty: " + id);
}

void run_many(const sim::Scenario& scenario, std::uint64_t first_seed, int count,
              sim::Tactic tactic, const sim::CommanderRules& enemy_rules) {
  int victories = 0;
  int objectives = 0;
  int unfinished = 0;
  int seized = 0;
  int lost = 0;
  double score = 0.0;
  double seconds = 0.0;
  double longest = 0.0;
  sim::PerGauge<int> failures;
  int airless = 0;
  int wavering = 0;
  int surrendered = 0;
  for (int i = 0; i < count; ++i) {
    sim::ScenarioRunner runner(scenario, sim::Random(first_seed + static_cast<std::uint64_t>(i)),
                               sim::PlayerControl::kAutomatic, tactic, enemy_rules);
    while (!runner.finished()) {
      runner.step();
      for (const sim::Event& event : runner.battle().events()) {
        if (event.kind == sim::EventKind::kGaugeFailed) ++failures[*event.gauge];
        if (event.kind == sim::EventKind::kAirLost) ++airless;
        if (event.kind == sim::EventKind::kWavering) ++wavering;
        if (event.kind == sim::EventKind::kSurrendered) ++surrendered;
      }
    }
    const sim::Battle& battle = runner.battle();
    victories += battle.score() > 0.0 ? 1 : 0;
    objectives += battle.objective_met() ? 1 : 0;
    unfinished += battle.finished() ? 0 : 1;
    for (const sim::Ship& ship : battle.ships()) {
      seized += ship.status == sim::ShipStatus::kSeized ? 1 : 0;
      const bool home = ship.active() || ship.status == sim::ShipStatus::kDeparted;
      lost += ship.side == sim::Side::kPlayer && !home ? 1 : 0;
    }
    score += battle.score();
    seconds += battle.seconds();
    longest = std::max(longest, battle.seconds());
  }
  std::cout << "battles " << count << "  victories " << victories << "  objectives " << objectives
            << "  unfinished " << unfinished << "  ships seized " << seized << "  own ships lost "
            << lost << "\nmean score " << score / count << "  mean minutes "
            << seconds / count / 60.0 << "  longest " << longest / 60.0
            << "\nfailures per battle";
  for (const sim::Gauge gauge : sim::kGauges) {
    std::cout << "  " << name(gauge) << ' ' << static_cast<double>(failures[gauge]) / count;
  }
  std::cout << "  ships without air " << static_cast<double>(airless) / count
            << "\ncrews wavering per battle " << static_cast<double>(wavering) / count
            << "  surrendering " << static_cast<double>(surrendered) / count << '\n';
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4 || argc > 7) {
    std::cerr
        << "usage: run_scenario <data-dir> <scenario> <seed> [battle-count [tactic [difficulty]]]\n"
           "tactics: standard, no_rotation, brawl, rush\n";
    return EXIT_FAILURE;
  }
  try {
    const sim::Scenario scenario = sim::load_scenario(argv[1], argv[2]);
    const std::uint64_t seed = std::stoull(argv[3]);
    if (argc >= 5) {
      run_many(scenario, seed, std::max(1, std::stoi(argv[4])),
               parse_tactic(argc >= 6 ? argv[5] : "standard"),
               argc == 7 ? find_difficulty(argv[1], argv[6]) : scenario.rules.commander);
    } else {
      run_one(scenario, seed);
    }
  } catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
