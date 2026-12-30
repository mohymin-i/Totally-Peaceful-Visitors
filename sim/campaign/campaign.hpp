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

  // What happened on the last day, wherever it was. Nobody in the game sees this. Use news().
  std::span<const Event> events() const { return events_; }

  // What reached anyone on the last day, by whom it reached. Events carry the day they happened.
  std::span<const Message> news() const { return news_; }
  // What a party knows of a system, and since when.
  const Sighting& known(PartyId party, SystemId system) const {
    return state_.parties[party.index].known[system.index];
  }
  // Whether news of that day has reached the party.
  bool has_heard(PartyId party, SystemId at, int day) const { return known(party, at).day >= day; }

  // How things stand in a battle between the player and this party.
  Standing standing(PartyId enemy) const;
  // How willing a holder is to give things back to someone, from 0 to 1.
  double gives_back(PartyId holder, PartyId to) const;
  double prisoners_held(PartyId holder, PartyId people_of) const;
  // What a holder would ask for a ship or for prisoners.
  double ship_price(const LostShip& ship) const;
  double prisoner_price(PartyId holder, PartyId people_of) const;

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
  Result apply(PartyId from, const ReleasePrisoners& command);
  Result apply(PartyId from, const PressPrisoners& command);
  Result apply(PartyId from, const RansomPrisoners& command);
  Result apply(PartyId from, const BuyBackPrisoners& command);
  Result apply(PartyId from, const BuyBackShip& command);

  void move_fleets();
  void deliver_orders();
  void finish_work();
  void pay_everyone();
  void raise_militia();
  void answer_offers();
  // Decides on an offer that has arrived, and carries out the other party's part of it.
  bool answer(const Offer& offer);
  void send_offer(Offer offer);
  // Writes down how every system looks now.
  void record_history();
  // Brings every party up to date with whatever can have reached it.
  void spread_news();
  // Something the player did, at the place where they are.
  void add_act(SystemId at, int day, PartyId victim, double amount);
  void add_prisoners(const Prisoners& taken);
  // Removes them all, and returns how many there were.
  double take_prisoners(PartyId holder, PartyId people_of);
  const Disappearance* unheard_disappearance(PartyId owner, std::int64_t number) const;
  void depart(Fleet& fleet);
  void change_owner(SystemId system, PartyId owner);
  void remove_empty_fleets();
  void retreat(Fleet& fleet);
  // The share of a helpless crew that a captor takes alive.
  double custody(PartyId captor, PartyId of) const;
  const LostShip* find_lost_ship(PartyId lost_by, ShipNumber number) const;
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
  std::vector<Message> news_;
  // The system that the player's flagship passed through on this day without stopping.
  std::optional<SystemId> called_at_;
};

}  // namespace sim::campaign
