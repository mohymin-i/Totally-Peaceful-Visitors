#pragma once

#include <string>
#include <vector>

#include "sim/core/random.hpp"
#include "sim/fleet/battle.hpp"
#include "sim/fleet/scenario.hpp"
#include "sim/fleet/scenario_runner.hpp"
#include "sim/survival/content.hpp"
#include "sim/survival/visitors.hpp"

namespace sim::survival {

// One wave that never ends: visitors turn up one by one at first, then in ever larger groups of
// ever stronger ships, until the station falls or nobody is left to defend it. There is no lull, so
// nothing is repaired or bought.
//
// Groups are put together while the battle goes on. Listing all of them beforehand was the
// alternative, but a list has an end, and the next group could not come early once the last one is
// beaten.
class Endless {
 public:
  Endless(Content content, Place place, Random random);

  // The battle before anybody has come.
  Scenario scenario() const;

  // Call before every step. Announces the next group once it is due: some time after the last one,
  // or at once if nobody is left. While too many visitors are here, the others wait.
  void update(ScenarioRunner& runner);

  // How many groups were announced so far, and the last of them.
  int groups() const { return groups_; }
  const Party& last_group() const { return last_group_; }

  const Content& content() const { return content_; }

  // What group number `group` may be, and how long after it the next one comes.
  PartyLimits limits(int group) const;
  double gap_seconds(int group) const;

 private:
  const VisitorKind& choose_kind(int group);

  Content content_;
  Place place_;
  Random random_;
  int groups_ = 0;
  Party last_group_;
  double next_seconds_ = 0.0;
  std::vector<std::string> names_;
};

// Whether the station has fallen or nobody is left to defend it.
bool has_fallen(const Battle& battle);

// How the player has done so far.
struct EndlessTally {
  int present = 0;     // Visitors who are here and still at it.
  int beaten = 0;      // Put out of action, seized ones included.
  int seized = 0;
  int driven_off = 0;  // Went home again.
};
EndlessTally tally(const Battle& battle);

// How visitors fight when nothing ends their visit: as well as ever, but nobody goes home because
// it is getting late, and nobody gives up their place at the door to rest. With reinforcements
// always on the way, a side that takes turns resting would hardly lose a ship.
CommanderRules tireless(CommanderRules rules);

}  // namespace sim::survival
