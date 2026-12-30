#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "sim/campaign/command.hpp"
#include "sim/fleet/ship.hpp"

namespace sim::campaign {

struct CampaignShip {
  ShipNumber number;
  std::string name;
  std::size_t ship_class = 0;
  ShipCondition condition;
  bool flagship = false;
  // In dock until this day, when the repaired share of the damage is gone.
  int dock_until = 0;
  double repaired_share = 0.0;
  // Whoever lost the ship to its present owner.
  std::optional<PartyId> taken_from;
};

struct Fleet {
  FleetId id;
  PartyId owner;
  // The system it is in, or the last one it left.
  SystemId at;
  // Systems still to pass through. The first is the next one.
  std::vector<SystemId> path;
  // The day it reaches the next system. Meaningless while the path is empty.
  int arrives_day = 0;
  std::vector<CampaignShip> ships;

  bool in_port() const { return path.empty(); }
};

struct SystemState {
  PartyId owner;
  // Set when the owner changes. New systems pay nothing at first.
  int joined_day = 0;
};

struct Purse {
  double materiel = 0.0;
  double manpower = 0.0;
  double intel = 0.0;
};

struct PartyState {
  Purse purse;
  // What it thinks of the player.
  double opinion = 0.0;
  // Where orders come from. The player's flagship goes before this while there is one.
  SystemId seat;
  int unpaid_days = 0;
  int days_without_ships = 0;
};

// A ship under construction.
struct Construction {
  SystemId at;
  PartyId owner;
  std::size_t ship_class = 0;
  std::string name;
  int ready_day = 0;
};

// An order on its way to a distant fleet or system.
struct Courier {
  PartyId from;
  Command command;
  SystemId to;
  int arrives_day = 0;
};

enum class EventKind {
  kFleetArrived,
  kFleetLost,
  kOrderFailed,
  kShipRepaired,
  kShipBuilt,
  kMilitiaRaised,
  kCrewsUnpaid,
  kSystemChangedHands,
  kBattle,
  kShipLost,
  kShipCaptured,
  kShipRecovered,
};

struct Event {
  EventKind kind = EventKind::kFleetArrived;
  int day = 0;
  SystemId at;
  // Whom it happened to, or who won.
  PartyId who;
  // The other side, if there is one.
  PartyId other;
  // The ship's name, or why an order failed.
  std::string detail = {};
};

// Everything that changes during a campaign, and nothing else, so that saving it saves the
// campaign.
struct State {
  int day = 0;
  std::uint64_t random = 0;
  std::int64_t next_number = 1;
  std::vector<SystemState> systems;
  std::vector<PartyState> parties;
  std::vector<Fleet> fleets;
  std::vector<Construction> constructions;
  std::vector<Courier> couriers;
};

}  // namespace sim::campaign
