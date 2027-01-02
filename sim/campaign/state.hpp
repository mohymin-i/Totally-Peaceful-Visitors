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
  // Set when the owner changes. New systems pay nothing at first. Lies ahead after a conquest.
  int joined_day = 0;
  // How much its people would like to join the player, from 0 to 100.
  double support = 0.0;
  // A revolt ends on this day, one way or the other. A vote is counted on this day.
  std::optional<int> revolt_ends = std::nullopt;
  std::optional<int> vote_day = std::nullopt;
  // It is too poor to be robbed again before this day.
  int raided_until = 0;
};

struct Purse {
  double materiel = 0.0;
  double manpower = 0.0;
  double intel = 0.0;
};

// What a traveler can see in a system: who rules it, and the fleets in port.
struct SeenShip {
  ShipNumber number;
  std::string name;
  std::size_t ship_class = 0;
  // In whole percent.
  int hull = 100;
  int dock_until = 0;
  // What it still seems to be worth, because damage shows. Zero if it cannot fight.
  double points = 0.0;
  friend bool operator==(const SeenShip&, const SeenShip&) = default;
};
struct SeenFleet {
  FleetId id;
  PartyId owner;
  std::vector<SeenShip> ships;
  friend bool operator==(const SeenFleet&, const SeenFleet&) = default;
};
// What the ruler who sits in a system thinks of the player.
struct Attitude {
  PartyId ruler;
  double opinion = 0.0;
  bool ally = false;
  friend bool operator==(const Attitude&, const Attitude&) = default;
};
struct SystemView {
  PartyId owner;
  std::vector<SeenFleet> fleets;
  std::vector<Attitude> attitudes;
  double support = 0.0;
  bool in_revolt = false;
  friend bool operator==(const SystemView&, const SystemView&) = default;
};

// How a system looked on a certain day.
struct Sighting {
  int day = 0;
  SystemView view;
};

// Something an independent world has asked of the player.
struct Favor {
  // Without a band to beat, it wants supplies.
  std::optional<PartyId> band;
  double materiel = 0.0;
  int asked_day = 0;
  int until_day = 0;
};

// What a faction has sent a fleet to do. Until it should be over, the fleet gets no other orders.
struct Mission {
  FleetId fleet;
  SystemId to;
  double points = 0.0;
  int over_day = 0;
};

struct PartyState {
  Purse purse;
  // What it thinks of the player.
  double opinion = 0.0;
  // Where orders come from. The player's flagship goes before this while there is one.
  SystemId seat;
  int unpaid_days = 0;
  int days_without_ships = 0;
  // How it stands with the player.
  bool at_war = false;
  bool ally = false;
  std::optional<Favor> favor;
  // When it will next ask for a favor, go out to rob somebody, or plan a war.
  int next_plan_day = 0;
  std::vector<Mission> missions;
  // Its headquarters plan nothing against the player before this day. See PowerRules::regroup_days.
  int strikes_from_day = 0;
  // Whether the player knows where this band hides.
  bool lair_known = false;
  // The latest news from every system. A party knows nothing that happened later than its date.
  std::vector<Sighting> known;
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
  // Where and when it set out, which decides when it passes the systems in between.
  SystemId sent_from = {};
  int sent_day = 0;
  // Whether an enemy has caught it. The sender only notices once no answer comes.
  bool caught = false;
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
  kShipReturned,
  kPrisonersTaken,
  kPrisonersReturned,
  kOfferAccepted,
  kOfferRefused,
  kRevoltBegan,
  kRevoltCrushed,
  kVoteLost,
  kRaided,
  kAllied,
  kFavorAsked,
  kFavorDone,
  kBandDestroyed,
  // The rest are for the player. The detail is the id of the act or battle.
  kActBegan,
  kKeyBattleNear,
  kKeyBattleWon,
  kKeyBattleLost,
  kPeaceOffered,
  kPeaceSigned,
  // The player has been too weak to go on for a long time. See HopelessRules.
  kHopeless,
  // An order never arrived. This happens where and when it should have.
  kOrderLost,
  // Only for whoever caught it. The detail is where a fleet was to go, if that was the order.
  kCourierCaught,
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

// An event on its way to someone who cares about it.
struct Message {
  PartyId reader;
  Event event;
};

// An event, and the day the player heard of it.
struct HeardNews {
  int day = 0;
  Event event;
};

// Something the player did that changes opinions once people hear of it.
struct Act {
  SystemId at;
  int day = 0;
  PartyId victim;
  double amount = 0.0;
  // For everyone who is not the victim.
  double others = 0.0;
  // Parties that have not heard of it yet.
  std::vector<PartyId> unaware;
};

struct Prisoners {
  PartyId holder;
  PartyId people_of;
  double people = 0.0;
  // Where and when the last of them were taken.
  SystemId at;
  int day = 0;
};

enum class OfferKind {
  kRansom,
  kBuyPrisoners,
  kBuyShip,
  kAlliance,
  kTreaty,
  kPurchase,
  kReferendum,
  kSupplies,
};

// Travels to the other party, and then back with the answer.
struct Offer {
  OfferKind kind = OfferKind::kRansom;
  PartyId from;
  PartyId to;
  double price = 0.0;
  double people = 0.0;
  ShipNumber ship;
  bool answered = false;
  bool accepted = false;
  int arrives_day = 0;
};

// Two fleets that are about to fight. Time stands still while the player is one of them.
struct Encounter {
  FleetId attacker;
  FleetId defender;
};

// What people somewhere will feel or do once they hear of something.
struct Rumor {
  SystemId at;
  int day = 0;
  double support = 0.0;
  // Set if this system gives up fighting for one party and goes over to another.
  std::optional<PartyId> abandons;
  PartyId joins;
  // Whether it does so even with a guard, who then leaves.
  bool certain = false;
};

// A ship that was captured, which its former owner may want back.
struct LostShip {
  ShipNumber number;
  std::string name;
  std::size_t ship_class = 0;
  PartyId lost_by;
  PartyId taken_by;
  SystemId at;
  int day = 0;
};

// A fleet or ship that no longer answers to its owner. Orders for it are accepted until the owner
// hears of this, or the refusal would give the news away.
struct Disappearance {
  std::int64_t number = 0;
  PartyId owner;
  SystemId at;
  int day = 0;
};

// Whom the player plays, and how.
struct Admiral {
  std::string name;
  // Subject, object and possessive, such as "they", "them" and "their".
  std::vector<std::string> pronouns;
  // Whether this campaign can be saved freely. The rules are the same.
  bool relaxed = false;
  // Whether people remember the last stand of an earlier campaign. See OpinionRules::legend.
  bool legend = false;
  // Tells the saves of one campaign from those of another.
  std::int64_t campaign = 0;
};

// Where the player last sent a fleet, which is all they know until somebody sees it there.
struct Dispatch {
  FleetId fleet;
  SystemId to;
  int day = 0;
  std::vector<SeenShip> ships;  // As last seen at the time.
};

enum class StoryPhase {
  kWaiting,  // The next key battle has not come up yet.
  kNotice,   // The squadron is getting ready to attack.
  kOpen,     // It is on its way, or waiting for the player.
  kPeaceOffered,
  kPeace,
};

// Whether the player still has a chance.
enum class Hope {
  kSome,
  kNone,       // The player has been told, and has yet to choose.
  kLastStand,  // The player fights on, and the enemy comes to end it.
};

struct Story {
  std::size_t act = 0;
  std::size_t battle = 0;
  int attempt = 0;  // From 0.
  StoryPhase phase = StoryPhase::kWaiting;
  int next_day = 0;  // When the current phase is over, if it has an end.
  std::optional<FleetId> force;
  bool force_attacks = false;
  // Where and when the latest turn became known to anyone.
  SystemId at;
  int day = 0;
  Hope hope = Hope::kSome;
  // Since when the player has been too weak for the next key battle, if they are.
  std::optional<int> weak_since;
  // Whether the player has ever chosen a last stand. This is what the next campaign remembers.
  bool fought_on = false;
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
  // How each system has looked, oldest first, as far back as news still on its way needs.
  std::vector<std::vector<Sighting>> history;
  std::vector<Message> mail;
  std::vector<Act> acts;
  std::vector<Prisoners> prisoners;
  std::vector<Offer> offers;
  std::vector<LostShip> lost_ships;
  std::vector<Disappearance> disappearances;
  std::vector<Encounter> encounters;
  std::vector<Rumor> rumors;
  Story story;
  Admiral admiral;
  std::vector<Dispatch> dispatches;
  // The latest news that reached the player, oldest first.
  std::vector<HeardNews> log;
};

}  // namespace sim::campaign
