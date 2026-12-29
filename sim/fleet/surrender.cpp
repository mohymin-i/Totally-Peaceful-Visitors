#include "sim/fleet/surrender.hpp"

#include <algorithm>

namespace sim {
namespace {

// A faction treats the player better or worse than it usually treats people. The best and worst
// opinions move each value halfway across its range.
double toward_player(double humane, const Standing& standing) {
  return std::clamp(humane + standing.opinion / 200.0, 0.0, 1.0);
}

}  // namespace

bool never_surrenders(Side side, const Standing& standing, const SurrenderRules& rules) {
  return side == Side::kEnemy && standing.opinion < rules.despised_below;
}

bool would_mutiny(Side side, const Standing& standing, const SurrenderRules& rules) {
  return side == Side::kPlayer && standing.reputation < rules.despised_below;
}

double giving_up_share(Side side, const Standing& standing, const SurrenderRules& rules) {
  if (side == Side::kPlayer) return 0.0;
  return rules.early_share * std::max(0.0, standing.opinion) / 100.0;
}

double morale_loss_factor(Side side, const Standing& standing, const SurrenderRules& rules) {
  if (side == Side::kPlayer) return 1.0;
  return 1.0 - rules.defiance * std::max(0.0, -standing.opinion) / 100.0;
}

bool enemy_gives_quarter(const Standing& standing) {
  return toward_player(standing.enemy.quarter, standing) >= 0.5;
}

double custody(const Ship& captor, const Standing& standing, const SurrenderRules& rules) {
  if (!captor.quarter) return 0.0;
  return captor.side == Side::kPlayer ? rules.neutral.custody
                                      : toward_player(standing.enemy.custody, standing);
}

double quell_odds(const Ship& ship, const SurrenderRules& rules) {
  const double defenders = ship.gauge_fraction(Gauge::kDefenders);
  if (defenders <= 0.0) return 0.0;
  const double mutineers = rules.mutineer_strength * ship.gauge_fraction(Gauge::kCrew);
  return std::min(rules.max_quell_odds, defenders / (defenders + mutineers));
}

}  // namespace sim
