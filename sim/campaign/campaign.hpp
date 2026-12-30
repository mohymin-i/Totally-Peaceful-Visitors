#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "sim/campaign/content.hpp"
#include "sim/campaign/state.hpp"
#include "sim/core/random.hpp"
#include "sim/fleet/battle_result.hpp"
#include "sim/fleet/scenario.hpp"

namespace sim::campaign {

enum class Outcome { kOngoing, kLost };

struct RepairEstimate {
  double materiel = 0.0;
  double manpower = 0.0;
  int days = 0;
};

// Runs a campaign one day at a time. Everything here is the truth, which nobody in the game sees
// all of.
class Campaign {
 public:
  // Keeps a copy of the content. The generator decides the weather.
  Campaign(Content content, Random random);
  // Continues from a saved state. See save.hpp.
  Campaign(Content content, State state);

  // The only way to act. Orders to somewhere distant are carried by the fastest ship, and accepted
  // as long as they make sense. If they cannot be carried out on arrival, an event says why.
  Result submit(PartyId from, const Command& command);

  // Advances the campaign by one day.
  void step();

  // What happened on the last day, wherever it was.
  std::span<const Event> events() const { return events_; }

  // The player has lost once both the flagship and the last system are gone.
  Outcome outcome() const;

  // A fleet as it would enter a battle now, without ships that are in dock or unfit to fight.
  std::vector<FleetShip> battle_fleet(FleetId fleet) const;

  // Applies a battle in which `player_side` fought as Side::kPlayer. Ships are matched by name.
  // Throws std::runtime_error if a fleet does not exist.
  void conclude_battle(FleetId player_side, FleetId enemy_side, const BattleResult& result);

  int day() const { return state_.day; }
  const State& state() const { return state_; }
  const Content& content() const { return content_; }
  const Fleet* find_fleet(FleetId id) const;
  const CampaignShip* find_ship(ShipNumber number) const;
  const Purse& purse(PartyId party) const { return state_.parties[party.index].purse; }

  // Where a party gives orders and hears news. Between systems, this is the next one and the day
  // it gets there.
  struct Seat {
    SystemId at;
    int day = 0;
  };
  Seat seat(PartyId party) const;

  // Materiel gained or lost per month, and Manpower gained.
  double monthly_materiel(PartyId party) const;
  double monthly_manpower(PartyId party) const;
  // For repairing `share` of the damage.
  RepairEstimate estimate_repairs(const CampaignShip& ship, double share) const;
  const ShipClass& ship_class(const CampaignShip& ship) const {
    return content_.ship_classes[ship.ship_class];
  }

 private:
  Result check(PartyId from, const Command& command) const;
  Result execute(PartyId from, const Command& command);
  Result apply(PartyId from, const MoveFleet& command);
  Result apply(PartyId from, const TransferShip& command);
  Result apply(PartyId from, const RepairShip& command);
  Result apply(PartyId from, const BuildShip& command);
  Result apply(PartyId from, const NameFlagship& command);
  Result apply(PartyId from, const CedeSystem& command);

  void move_fleets();
  void deliver_orders();
  void finish_work();
  void pay_everyone();
  void raise_militia();
  void depart(Fleet& fleet);
  void change_owner(SystemId system, PartyId owner);
  void remove_empty_fleets();
  void retreat(Fleet& fleet);
  // The nearest system of a party, or nothing if it has none.
  std::optional<SystemId> nearest_home(PartyId party, SystemId from) const;
  // Lets the crew mend what it can without a dock, enough to get home.
  void patch_up(CampaignShip& ship) const;

  Fleet* fleet_of(ShipNumber number);
  Fleet* own_fleet(PartyId owner, FleetId id);
  const Fleet* own_fleet_of(PartyId owner, ShipNumber number) const;
  // The fleet an order is meant for, if it is meant for one.
  const Fleet* recipient(PartyId from, const Command& command) const;
  CampaignShip* own_ship(PartyId owner, ShipNumber number);
  Fleet& add_fleet(PartyId owner, SystemId at);
  // Joins a fleet of the same owner that is there, or forms a new one.
  void station(PartyId owner, SystemId at, CampaignShip ship);
  CampaignShip new_ship(std::size_t ship_class, const std::string& name);
  bool name_taken(const std::string& name) const;
  bool fit(const CampaignShip& ship) const;
  void report(EventKind kind, SystemId at, PartyId who, PartyId other, std::string detail = {});

  Content content_;
  State state_;
  std::vector<Event> events_;
};

}  // namespace sim::campaign
