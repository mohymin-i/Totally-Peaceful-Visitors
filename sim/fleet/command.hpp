#pragma once

#include <cstddef>
#include <optional>
#include <variant>
#include <vector>

#include "sim/fleet/gauge.hpp"
#include "sim/physics/vec2.hpp"

namespace sim {

// Position of a ship in Battle::ships(). It stays valid for the whole battle.
struct ShipId {
  std::size_t index = 0;
  friend bool operator==(ShipId, ShipId) = default;
};

enum class Stance { kCautious, kStandard, kAggressive };

// Follow a drawn path, then hold at its end. A path that crosses the boundary leaves the battle.
struct SetCourse {
  ShipId ship;
  std::vector<Vec2> waypoints;
  std::optional<double> final_heading;
};

// Keep a set distance from another ship and match its velocity.
struct HoldRange {
  ShipId ship;
  ShipId target;
  double range = 0.0;
};

// Circle the planet or moon that pulls on the ship most.
struct HoldOrbit {
  ShipId ship;
  double radius = 0.0;
};

// Drop direct orders. The ship acts on its stance.
struct ClearOrder {
  ShipId ship;
};

// The only order that lets a working ship hit a planet or moon. Uses the one that pulls most.
struct CrashIntoPlanet {
  ShipId ship;
};

// Fly out of reach of every enemy and rest there. The order ends once the ship has its power back.
struct PullBack {
  ShipId ship;
};

// Without a heading, the crew turns the ship to bring its guns to bear.
struct SetFacing {
  ShipId ship;
  std::optional<double> heading;
};

// Without a target, crews fire at the nearest working enemy. Naming a disabled ship finishes it.
struct SetTarget {
  ShipId ship;
  std::optional<ShipId> target;
};

// 0 favors powered guns, 1 favors shields.
struct SetShieldShare {
  ShipId ship;
  double share = 0.5;
};

struct SetStance {
  ShipId ship;
  Stance stance = Stance::kStandard;
};

struct SendBoardingParty {
  ShipId ship;
  ShipId target;
};

// Sends fighters as one swarm. An enemy target is attacked; a friendly one is guarded against enemy
// fighters. Fighters that stay aboard protect their own ship.
struct LaunchFighters {
  ShipId ship;
  ShipId target;
  // Share of the fighters now aboard, above 0 and up to 1.
  double share = 1.0;
};

struct RecallFighters {
  ShipId ship;
};

// Crews repair one gauge at a time. Without one, or once it is as good as they can make it, they
// choose for themselves.
struct SetRepairs {
  ShipId ship;
  std::optional<Gauge> gauge;
};

// Arms part of the crew as defenders. They fight less well, and are missed at their work.
struct ArmCrew {
  ShipId ship;
};

// Gives the ship up. This cannot be undone.
struct Surrender {
  ShipId ship;
};

// Sends the defenders against the ship's own crew. There is only one chance.
struct QuellMutiny {
  ShipId ship;
};

// Whether the ship spares enemies who have surrendered. Guns and boarders both obey.
struct SetQuarter {
  ShipId ship;
  bool give = true;
};

// Ends a battle that is decided and does not need a withdrawal. The player's ships stay where they
// are, and keep what they have won.
struct EndBattle {};

// Every action by the player, the AI or a script is one of these. Add new kinds to the variant;
// the compiler then points out each place that must handle them.
using Command =
    std::variant<SetCourse, HoldRange, HoldOrbit, ClearOrder, CrashIntoPlanet, SetFacing, SetTarget,
                 SetShieldShare, SetStance, SendBoardingParty, LaunchFighters, RecallFighters,
                 SetRepairs, ArmCrew, Surrender, QuellMutiny, SetQuarter, EndBattle,
                 PullBack>;

enum class CommandResult {
  kAccepted,
  kUnknownShip,
  kShipNotInAction,
  kCannotManeuver,
  kEnginesFailed,
  kInvalidValue,
  kInvalidTarget,
  kDefendersComplete,
  kNoCrewToSpare,
  kNoMutiny,
  kHasSurrendered,
  kNoBoardingCraft,
  kTooManyParties,
  kOutOfBoardingRange,
  kTooFastToBoard,
  kTargetDefended,
  kNoFighters,
  kFightersRearming,
  kNotDecided,
  kMustWithdraw,
  kPartyAboard,
};

const char* describe(CommandResult result);

}  // namespace sim
