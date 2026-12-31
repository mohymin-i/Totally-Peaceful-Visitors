#pragma once

#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "sim/campaign/content.hpp"
#include "sim/campaign/state.hpp"
#include "sim/core/random.hpp"
#include "sim/fleet/battle_result.hpp"
#include "sim/fleet/scenario.hpp"

namespace sim::campaign {

enum class Outcome { kOngoing, kLost, kWon };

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

  // Advances the campaign by one day. Does nothing and returns false while the player has a battle
  // to fight. Battles between others are fought at once.
  bool step();

  // The battle waiting for the player, if there is one.
  std::optional<Encounter> waiting_battle() const;
  // Which fleet fights as Side::kPlayer, and which against it. The player always comes first.
  std::pair<FleetId, FleetId> sides(const Encounter& encounter) const;
  // The battle itself, with as many of the strongest ships as there is room for. Pass its result to
  // conclude_battle.
  Scenario scenario(const Encounter& encounter) const;
  // Lets automatic commanders fight it instead, by the same rules.
  void fight(const Encounter& encounter);

  // What happened on the last day, wherever it was. Nobody in the game sees this. Use news().
  std::span<const Event> events() const { return events_; }

  // What reached anyone on the last day, by whom it reached. Events carry the day they happened.
  std::span<const Message> news() const { return news_; }
  // What a party knows of a system, and since when.
  const Sighting& known(PartyId party, SystemId system) const {
    return state_.parties[party.index].known[system.index];
  }
  // Where enemies of a party were last seen on the way of an order it would send now.
  std::vector<SystemId> courier_dangers(PartyId from, SystemId to) const;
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

  // What an independent world asks for joining the player, in Materiel.
  double purchase_price(PartyId party) const;
  // Points of the player's ships that are close enough to protect a system.
  double protection(SystemId system) const;
  // A fleet of this party in the system that is able to fight, if there is one.
  std::optional<FleetId> defender(PartyId party, SystemId system) const;

  // The act and key battle that the story has reached, or nothing once peace is in sight. The
  // player may not have heard of the battle yet. See knows_key_battle.
  const StoryAct* story_act() const;
  const KeyBattle* key_battle() const;
  bool knows_key_battle() const;
  bool is_story_force(FleetId fleet) const { return state_.story.force == fleet; }

  // What the player knows about one of their own fleets.
  struct FleetReport {
    FleetId id;
    // Where it was last seen in port, and when. Nothing if it has left since.
    std::optional<SystemId> seen_at;
    int seen_day = 0;
    std::optional<Dispatch> sent;
    // Whether the admiral is aboard, and so knows everything.
    bool has_admiral = false;
    // For the admiral's own fleet between systems: the next one, and when it gets there.
    std::optional<SystemId> next;
    int arrives_day = 0;
    std::vector<SeenShip> ships;  // As last seen.
  };
  // The admiral's own fleet first. Never shows anything the player has not heard.
  std::vector<FleetReport> own_fleets() const;

  // What the player last heard that a ruler thinks of them, and when. Nothing for bands, who do not
  // write letters.
  struct Mood {
    double opinion = 0.0;
    bool ally = false;
    int day = 0;
  };
  std::optional<Mood> known_mood(PartyId ruler) const;

  // Before the first day. A legend is welcomed from the start.
  void set_admiral(Admiral admiral);

  // The points of ships that the player could bring to a battle within HopelessRules::months, going
  // by what they know and own: ships as they are, and whatever their Materiel can still pay for.
  double prospects() const;

  // The player has won once peace is signed, and lost once both the flagship and the last system
  // are gone.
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
  Result apply(PartyId from, const AttackFleet& command);
  Result apply(PartyId from, const RaidSystem& command);
  Result apply(PartyId from, const ConquerSystem& command);
  Result apply(PartyId from, const SendAid& command);
  Result apply(PartyId from, const CallRevolt& command);
  Result apply(PartyId from, const OfferAlliance& command);
  Result apply(PartyId from, const OfferTreaty& command);
  Result apply(PartyId from, const OfferPurchase& command);
  Result apply(PartyId from, const AskReferendum& command);
  Result apply(PartyId from, const GrantFavor& command);
  Result apply(PartyId from, const LocateBand& command);
  Result apply(PartyId from, const ScrapShip& command);
  Result apply(PartyId from, const SignPeace& command);
  Result apply(PartyId from, const FightOn& command);
  Result propose(OfferKind kind, PartyId from, PartyId to, double price);
  // Why a fleet cannot rob or take the system it is in, if anything stops it.
  Result check_assault(PartyId from, FleetId fleet) const;

  void move_fleets();
  // Lets fleets catch the couriers that pass them today.
  void watch_couriers();
  // Whether fleets of one party stop the couriers of another.
  bool stops_couriers(PartyId watcher, PartyId sender) const;
  void deliver_orders();
  void finish_work();
  void pay_everyone();
  void raise_militia();
  void add_militia(PartyId party, SystemId at);
  void answer_offers();
  // Decides on an offer that has arrived, and carries out the other party's part of it.
  bool answer(const Offer& offer);
  bool answer_proposal(const Offer& offer);

  // How a system joins somebody.
  enum class Way { kRevolt, kTreaty, kConquest, kPurchase, kReferendum, kGivenUp };
  void join(SystemId system, PartyId to, Way way);
  // Gives a fleet to another party, as a prize unless its owner is willing.
  void hand_over(Fleet& fleet, PartyId to, bool willing);
  void settle_revolts_and_votes();
  void spread_rumors();
  void ask_for_favors();
  void run_bands();
  // Brings back the guards of independent worlds after a defeat.
  void send_guards_home();
  void run_story();
  void judge_hope();
  void hunt_player();
  // Takes the player's ships in the system that cannot sail away, because the enemy is there.
  void take_stranded(SystemId at, PartyId power);
  void open_key_battle(const KeyBattle& battle);
  void win_key_battle();
  void lose_key_battle();
  // Makes the squadron as good as new, with reinforcements after a victory.
  void restore_force(SystemId at);
  // Called after any battle against the squadron.
  void settle_key_battle(FleetId player_side, bool player_holds_field);
  // Makes whoever can leave a system leave it.
  void expel(PartyId party, SystemId from);
  // Hands a system over without a fight, with its guards gone.
  void give_up(SystemId system, PartyId to);

  // The factions. Headquarters plan by what they know, and captains by what they see.
  void run_powers();
  void lead_fleet(PartyId power, FleetId fleet);
  void plan_war(PartyId power);
  void plan_ships(PartyId power, double strength);
  bool hostile(PartyId power, PartyId other) const;
  // How much a power wants a system that somebody else holds. Zero if it does not.
  double desire(PartyId power, SystemId system, PartyId owner) const;
  // A fleet that this power may attack here, the strongest first.
  std::optional<FleetId> enemy_in_sight(PartyId power, SystemId at) const;
  std::string unused_name(PartyId party) const;
  double seen_points(const CampaignShip& ship) const;
  // Where a band goes next, going by what it knows.
  std::optional<SystemId> pick_victim(PartyId band);
  // Whether a band would rob this owner.
  bool is_prey(PartyId band, PartyId owner) const;
  // Breaks any alliance and starts a war, with what that does to opinions.
  void start_hostilities(PartyId from, PartyId victim, SystemId at);
  void drop_stale_encounters();
  // What the player will remember about this order, if it moves a fleet.
  std::optional<Dispatch> note(PartyId from, const Command& command) const;
  void remember(const std::optional<Dispatch>& note);
  bool in_battle(FleetId fleet) const;
  void after_victory(PartyId winner, PartyId loser, SystemId at, double value_lost);
  bool has_dock(PartyId party, SystemId system) const;
  double strength(const Fleet& fleet) const;
  double draw(double low, double high);
  void send_offer(Offer offer);
  // Writes down how every system looks now.
  void record_history();
  // Brings every party up to date with whatever can have reached it.
  void spread_news();
  // The same for one party's picture of the map.
  void update_known(PartyId party);
  SeenFleet see(const Fleet& fleet) const;
  // Something the player did, at the place where they are.
  void add_act(SystemId at, int day, PartyId victim, double amount);
  void add_act(SystemId at, int day, PartyId victim, double amount, double others);
  void add_prisoners(const Prisoners& taken);
  // Removes them all, and returns how many there were.
  double take_prisoners(PartyId holder, PartyId people_of);
  const Disappearance* unheard_disappearance(PartyId owner, std::int64_t number) const;
  void depart(Fleet& fleet);
  void change_owner(SystemId system, PartyId owner, std::string how = {});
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
