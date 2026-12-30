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

// The next three are for a fleet in port, against whoever else is there.
struct AttackFleet {
  FleetId fleet;
  FleetId target;
};
// Robs the system. No other fleet may be left to defend it.
struct RaidSystem {
  FleetId fleet;
};
// Takes the system. The same applies.
struct ConquerSystem {
  FleetId fleet;
};

// Sends Materiel to the people of a system that belongs to a faction or an independent world, which
// makes them like the player more.
struct SendAid {
  SystemId system;
  double materiel = 0.0;
};
// Tells the people of a faction's system to rise up. Their ruler has a while to send a fleet.
struct CallRevolt {
  SystemId system;
};

// Letters to an independent world. An ally stays independent, but opens its docks to the player.
struct OfferAlliance {
  PartyId party;
};
// The other three ask it to join. Its people have the last word in a referendum.
struct OfferTreaty {
  PartyId party;
};
struct OfferPurchase {
  PartyId party;
};
struct AskReferendum {
  PartyId party;
};
// Sends the supplies that an independent world has asked for.
struct GrantFavor {
  PartyId party;
};

// Spends one Intel to find out where a band hides.
struct LocateBand {
  PartyId band;
};

// Breaks a ship up in a dock for what its parts are worth. Its crew goes back to Manpower. The way
// out when there are more ships than money.
struct ScrapShip {
  ShipNumber ship;
};

// Accepts the peace that ends the story, once it has been offered.
struct SignPeace {};

// Goes on with a campaign that cannot be won, to the bitter end.
struct FightOn {};

using Command = std::variant<MoveFleet, TransferShip, RepairShip, BuildShip, NameFlagship,
                             CedeSystem, ReleasePrisoners, PressPrisoners, RansomPrisoners,
                             BuyBackPrisoners, BuyBackShip, AttackFleet, RaidSystem, ConquerSystem,
                             SendAid, CallRevolt, OfferAlliance, OfferTreaty, OfferPurchase,
                             AskReferendum, GrantFavor, LocateBand, ScrapShip, SignPeace, FightOn>;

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
  kInBattle,
  kNoTarget,
  kNobodyToFight,
  kDefended,
  kYourOwnSystem,
  kRaidedLately,
  kNotEnoughSupport,
  kAlreadyInRevolt,
  kCannotRevolt,
  kNotIndependent,
  kPiratesRefuse,
  kAlreadyAllied,
  kNoFavorAsked,
  kAlreadyKnown,
  kNoPeaceOffered,
  kStillHope,
};

// In plain words, for players and logs.
const char* describe(Result result);

}  // namespace sim::campaign
