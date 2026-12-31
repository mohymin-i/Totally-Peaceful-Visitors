#pragma once

#include <span>
#include <string>

#include "sim/survival/survival.hpp"

// A simple way to spend a lull, to measure the balance of survival without a player. The battles
// themselves are fought by the automatic commanders.
struct HostStrategy {
  std::string name;
  std::string description;
  // Ships below this share of their worth are repaired before anything is bought.
  double repair_first = 0.0;
  bool buys = true;
  bool keeps_prizes = true;
  // Whether it opens the door to whoever pays more, instead of whoever is worth less.
  bool greedy = false;
};
std::span<const HostStrategy> host_strategies();

// Spends what there is and opens the door.
void spend_lull(sim::survival::Survival& run, const HostStrategy& strategy);

struct Visit {
  sim::survival::Report report;
  double seconds = 0.0;
  // Whether the station has fallen.
  bool station_lost = false;
};
// Fights the battle that is waiting, with automatic commanders on both sides.
Visit play_visit(sim::survival::Survival& run, const sim::CommanderRules& visitors);
