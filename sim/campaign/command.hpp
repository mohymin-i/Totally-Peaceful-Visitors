#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "sim/campaign/content.hpp"

namespace sim::campaign {

// Fleets and ships come and go, so they are numbered in the order they appear and numbers are never
// used again.
struct FleetId {
  std::int64_t number = 0;
  friend bool operator==(FleetId, FleetId) = default;
};
struct ShipNumber {
  std::int64_t number = 0;
  friend bool operator==(ShipNumber, ShipNumber) = default;
};

// Travels by the shortest way. A fleet between systems turns at the next one.
struct MoveFleet {
  FleetId fleet;
  SystemId to;
};

// Moves a ship to another fleet in the same place, or into a new one of its own.
struct TransferShip {
  ShipNumber ship;
  std::optional<FleetId> to;
};

// Repairs this share of all the damage, in a system the owner holds.
struct RepairShip {
  ShipNumber ship;
  double share = 1.0;
};

struct BuildShip {
  SystemId at;
  std::size_t ship_class = 0;
  std::string name;
};

// The player's orders come from the flagship. This makes another ship the flagship, once the
// admiral is in the same place.
struct NameFlagship {
  ShipNumber ship;
};

// Hands a system over to somebody else.
struct CedeSystem {
  SystemId system;
  PartyId to;
};

// What to do with everyone held from one party. Releasing them pleases all, and pressing them into
// the Holds gives Manpower but angers all.
struct ReleasePrisoners {
  PartyId people_of;
};
struct PressPrisoners {
  PartyId people_of;
};
// Offers them to their own party for Materiel. They stay put until it answers.
struct RansomPrisoners {
  PartyId people_of;
};

// Both send the price along, and get it back if the holder refuses.
struct BuyBackPrisoners {
  PartyId holder;
};
struct BuyBackShip {
  ShipNumber lost;
};

using Command =
    std::variant<MoveFleet, TransferShip, RepairShip, BuildShip, NameFlagship, CedeSystem,
                 ReleasePrisoners, PressPrisoners, RansomPrisoners, BuyBackPrisoners, BuyBackShip>;

enum class Result {
  kAccepted,
  kUnknownFleet,
  kUnknownShip,
  kUnknownSystem,
  kUnknownParty,
  kInvalidValue,
  kAlreadyThere,
  kInTransit,
  kInDock,
  kNotTogether,
  kUnfitToTravel,
  kNotYourSystem,
  kNothingToRepair,
  kCannotAfford,
  kNoShipyard,
  kCannotBeBuilt,
  kNameTaken,
  kOnlyFlagship,
  kNoPrisoners,
  kAlreadyOffered,
};

// In plain words, for players and logs.
const char* describe(Result result);

}  // namespace sim::campaign
