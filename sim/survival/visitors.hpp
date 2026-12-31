#pragma once

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <span>
#include <string>
#include <vector>

#include "sim/core/random.hpp"
#include "sim/fleet/scenario.hpp"
#include "sim/survival/content.hpp"

namespace sim::survival {

// Ships with fittings, who turns up, and where. Shared by runs in waves and endless ones.

// Classes, fittings and the like are kept by id, so that saved runs outlast changes to the data.
struct HostShip {
  std::string name;
  std::string ship_class;
  std::vector<std::string> fittings;
  ShipCondition condition;
};

struct Visitor {
  std::string name;
  std::string ship_class;
  std::vector<std::string> fittings;
  std::size_t group = 0;
};

// Visitors who arrive together.
struct Group {
  double angle = 0.0;  // Seen from the first body.
  double arrives_seconds = 0.0;
};

// A party at the door.
struct Party {
  std::string kind;
  std::vector<Group> groups;
  std::vector<Visitor> ships;
};

// In every battle of survival, the station comes before all other ships.
inline constexpr ShipId kStation{0};

std::size_t pick(std::size_t count, Random& random);

// One of `items`, more often the greater its weight.
template <typename Item>
const Item& pick_weighted(const std::vector<const Item*>& items, Random& random) {
  const double total =
      std::accumulate(items.begin(), items.end(), 0.0,
                      [](double sum, const Item* item) { return sum + item->weight; });
  double left = random.uniform(0.0, total);
  for (const Item* item : items) {
    left -= item->weight;
    if (left < 0.0) return *item;
  }
  return *items.back();
}

// The class of a ship with its fittings.
ShipClass outfitted(const Content& content, const std::string& ship_class,
                    std::span<const std::string> fittings);
double worth_of(const ShipClass& type, const ShipCondition& condition, const PointsRules& rules);
// Moves every part of a condition a share of the way to another.
ShipCondition mended(const ShipCondition& now, const ShipCondition& goal, double share);
ShipCondition visitor_condition(const VisitorKind& kind, const ShipClass& type);

struct PartyLimits {
  double points = 0.0;
  int most_ships = 0;
  int most_fittings = 0;  // For each ship.
};
// Puts a party together. Adds the names of its ships to those already taken.
Party gather(const Content& content, const VisitorKind& kind, const PartyLimits& limits,
             std::vector<std::string>& taken, Random& random);

// A place with the host's ships at their posts, before anyone has come. The station is the first.
Scenario receiving(const Content& content, const Place& place, std::span<const HostShip> ships);
// Where and when each ship of a party turns up, group by group.
std::vector<ShipSetup> arrivals(const Content& content, const Place& place, const Party& party);

}  // namespace sim::survival
