#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "sim/core/random.hpp"
#include "sim/fleet/battle.hpp"
#include "sim/fleet/battle_result.hpp"
#include "sim/fleet/scenario.hpp"
#include "sim/survival/content.hpp"

namespace sim::survival {

// A run of survival: wave after wave of visitors, each a battle of its own, and a lull between any
// two for repairs, trade and the choice of who comes in next. Separate battles were preferred over
// one that never ends, because each keeps to the usual length, the run can be saved between them,
// and nothing about the battle rules has to change.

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

enum class Phase {
  kLull,   // The player repairs, trades and chooses who comes in.
  kVisit,  // A battle is waiting to be fought.
  kOver,
};

// What the player has achieved so far.
struct Tally {
  int beaten = 0;  // Visitors put out of action, seized ones included.
  int seized = 0;
  int lost = 0;  // Own ships that are gone.
  double points = 0.0;  // What the beaten visitors were worth.
};

struct State {
  std::uint64_t random = 0;
  std::string difficulty;
  Place place;
  // The wave to come, or the one going on. Every earlier one was survived.
  int wave = 1;
  Phase phase = Phase::kLull;
  double materiel = 0.0;
  // The station always comes first.
  std::vector<HostShip> ships;
  // Seized in the last wave and not dealt with yet.
  std::vector<HostShip> prizes;
  // Fittings for sale in this lull.
  std::vector<std::string> offers;
  std::vector<Party> parties;
  // Which of them came in.
  std::size_t received = 0;
  std::uint64_t battle_seed = 0;
  Tally tally;
};

// Ships are numbered as in State::ships.
struct Repair {
  std::size_t ship = 0;
};
struct Hire {};
struct Fit {
  std::size_t offer = 0;
  std::size_t ship = 0;
};
struct KeepPrize {
  std::size_t prize = 0;
};
struct SellPrize {
  std::size_t prize = 0;
};
struct SellShip {
  std::size_t ship = 0;
};
// Opens the door to one of the parties. Prizes that nobody has dealt with are sold.
struct Receive {
  std::size_t party = 0;
};
using Command = std::variant<Repair, Hire, Fit, KeepPrize, SellPrize, SellShip, Receive>;

enum class Result {
  kAccepted,
  kNotNow,
  kUnknownShip,
  kUnknownOffer,
  kUnknownParty,
  kNothingToRepair,
  kCannotAfford,
  kFleetFull,
  kNoRoom,
  kAlreadyFitted,
  kDoesNotFit,
  kNotTheStation,
  kLastShip,
};

// In plain words, for players and logs.
const char* describe(Result result);

enum class VisitStatus {
  kUnderway,
  kCleared,    // Every visitor is out of action or gone. The player may take their time.
  kOutlasted,  // Visiting hours are over, and whoever is left goes home.
  kLost,       // The station has fallen, or nobody is left to defend it.
};
VisitStatus visit_status(const Battle& battle, double visiting_seconds);
// Whether nothing is left to do. A cleared battle goes on until the player or the clock ends it.
bool visit_over(const Battle& battle, double visiting_seconds);

// What became of one ship after a battle.
enum class Fate {
  kSafe,
  kRecovered,  // Out of action, but towed home.
  kLost,
  kPrize,     // A visitor that was seized.
  kSalvaged,  // A visitor's wreck.
  kEscaped,
};
struct ShipReport {
  std::string name;
  std::string ship_class;
  Side side = Side::kPlayer;
  Fate fate = Fate::kSafe;
};
struct Report {
  VisitStatus status = VisitStatus::kUnderway;
  double wage = 0.0;
  double salvage = 0.0;
  std::vector<ShipReport> ships;
};

class Survival {
 public:
  Survival(Content content, Place place, std::string difficulty, Random random);
  // Continues from a saved state. Throws std::runtime_error if it makes no sense. See save.hpp.
  Survival(Content content, State state);

  // The only way to act during a lull. A rejected command changes nothing.
  Result submit(const Command& command);

  // The battle against the party that came in. Pass it to conclude() once it is over or cleared.
  // Throws std::runtime_error if there is none.
  Scenario scenario() const;
  Report conclude(const Battle& battle);

  const State& state() const { return state_; }
  const Content& content() const { return content_; }

  // The class of a ship with its fittings.
  ShipClass outfitted(const std::string& ship_class, std::span<const std::string> fittings) const;
  ShipClass outfitted(const HostShip& ship) const {
    return outfitted(ship.ship_class, ship.fittings);
  }
  // In points, undamaged and as it is.
  double full_worth(const HostShip& ship) const;
  double worth(const HostShip& ship) const;
  // Of a party that has just arrived.
  double worth(const Party& party) const;

  // In Materiel.
  double repair_price(const HostShip& ship) const;
  double hire_price() const;
  double fitting_price(const Fitting& fitting, const HostShip& ship) const;
  // For a prize or a ship of one's own, by its condition.
  double sale_price(const HostShip& ship) const;

  // The points that visitors of a wave are usually worth.
  double usual_points(int wave) const;

 private:
  Result apply(const Repair& command);
  Result apply(const Hire& command);
  Result apply(const Fit& command);
  Result apply(const KeepPrize& command);
  Result apply(const SellPrize& command);
  Result apply(const SellShip& command);
  Result apply(const Receive& command);

  // Gets everything ready for a lull before the current wave.
  void prepare_lull(Random& random);
  Party gather(const VisitorKind& kind, std::vector<std::string>& taken, Random& random) const;
  std::vector<std::string> names_in_use() const;
  bool has_room(const HostShip& ship) const;
  // What a crew can do without help or Materiel.
  void rest(HostShip& ship) const;
  ShipCondition visitor_condition(const VisitorKind& kind, const ShipClass& type) const;

  Content content_;
  State state_;
};

}  // namespace sim::survival
