#pragma once

// Who gives up, who fights on, and how captors treat the crew. Pure rules without chance.

#include "sim/fleet/rules.hpp"
#include "sim/fleet/ship.hpp"

namespace sim {

// Whether crews of this side never surrender and would rather scuttle a ship than lose it.
bool never_surrenders(Side side, const Standing& standing, const SurrenderRules& rules);

// Whether crews of this side turn on their officers when their morale breaks.
bool would_mutiny(Side side, const Standing& standing, const SurrenderRules& rules);

// Crews of this side start to waver when their morale is down to this share.
double giving_up_share(Side side, const Standing& standing, const SurrenderRules& rules);

// How hard bad news hits crews of this side, relative to neutral ones.
double morale_loss_factor(Side side, const Standing& standing, const SurrenderRules& rules);

// Whether the enemy accepts the surrender of the player's ships.
bool enemy_gives_quarter(const Standing& standing);

// Share of a resisting crew that `captor` takes alive.
double custody(const Ship& captor, const Standing& standing, const SurrenderRules& rules);

// Chance that the defenders put down a mutiny.
double quell_odds(const Ship& ship, const SurrenderRules& rules);

}  // namespace sim
