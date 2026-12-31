#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sim/fleet/rules.hpp"
#include "sim/fleet/scenario.hpp"
#include "sim/physics/vec2.hpp"

// The campaign between battles. It uses the battle simulation, which knows nothing about it.
namespace sim::campaign {

// Positions in Content. They stay valid for the whole campaign.
struct SystemId {
  std::size_t index = 0;
  friend bool operator==(SystemId, SystemId) = default;
};
struct PartyId {
  std::size_t index = 0;
  friend bool operator==(PartyId, PartyId) = default;
};
// The player always comes first.
constexpr PartyId kPlayer{0};

// Pirates rule a system. Bands only have a lair in somebody else's.
enum class PartyKind { kPlayer, kFaction, kIndependent, kPirates, kBand };

constexpr bool is_pirate(PartyKind kind) {
  return kind == PartyKind::kPirates || kind == PartyKind::kBand;
}
// Whether it rules one system of its own and belongs to nobody.
constexpr bool is_independent(PartyKind kind) {
  return kind == PartyKind::kIndependent || kind == PartyKind::kPirates;
}

// Anyone who can own systems and ships.
struct Party {
  std::string id;
  std::string name;
  PartyKind kind = PartyKind::kIndependent;
  Humaneness humaneness;
  // How willing it is to give back ships and people, from 0 to 1.
  double gives_back = 0.0;
  // At the start of the campaign:
  double opinion = 0.0;
  double materiel = 0.0;
  double manpower = 0.0;
  // How much people in its systems would like to join the player, from 0 to 100.
  double support = 0.0;
  // Whether it is already at war with the player.
  bool at_war = false;
  std::string about;  // For bands only.
  std::vector<std::string> ship_names;  // For ships that nobody else names.
  // For factions: whom it always fights, and what it wants to take. It also wants back whatever it
  // held at the start.
  std::vector<PartyId> enemies;
  std::vector<SystemId> aims;
  // Whom a band never robs, if anyone.
  std::optional<PartyId> patron;
  // Where its orders come from. The player's come from the flagship, and a band's from its lair.
  SystemId capital;
};

struct StarSystem {
  std::string id;
  std::string name;  // A nickname. The planet's designation is the official one.
  std::string star;
  std::string planet;
  std::vector<std::string> star_types;  // One for each star of the system.
  std::string world;
  std::string note;
  std::string ruler;  // For independent worlds only.
  Vec2 position;
  PartyId owner;  // At the start of the campaign.
  // Income per month.
  double materiel = 0.0;
  double manpower = 0.0;
  bool shipyard = false;
};

struct Route {
  SystemId a;
  SystemId b;
  // For the fastest ships in good weather. Nothing travels faster, news included.
  int days = 0;
};

struct ShipPrice {
  double materiel = 0.0;
  double manpower = 0.0;
  int days = 0;
};

// What a class costs, in the order of Content::ship_classes.
struct ClassCosts {
  double upkeep = 0.0;  // Per month.
  // Relics have none, because nobody can build them.
  std::optional<ShipPrice> price;
};

struct EconomyRules {
  int days_per_month = 0;
  // Nobody earns less than this per month, before upkeep, so recovery is always possible.
  double minimum_materiel = 0.0;
  double minimum_manpower = 0.0;
  // Running n systems costs this times n * (n - 1) per month.
  double administration = 0.0;
  // A new system pays nothing for this long.
  int settling_days = 0;
  std::vector<ClassCosts> classes;
  // Crews are at their worst after this long without pay.
  int unpaid_days = 0;
  double lowest_morale = 0.0;
  // Whoever has a system but no ships is given one of these after a while.
  std::size_t militia_class = 0;
  int militia_days = 0;
};

struct RepairRules {
  // Repairing a ship from nothing costs this share of its value.
  double cost_share = 0.0;
  // How much of the damage is the hull. The rest is machinery.
  double hull_weight = 0.0;
  int days = 0;
  // How far crews can repair machinery without a dock.
  double field_limit = 0.0;
  // Ships with less of their hull left cannot fight or travel far.
  double smallest_hull = 0.0;
};

struct AftermathRules {
  // Share of a wreck's value that whoever holds the field recovers.
  double salvage = 0.0;
  // Share of the crew still alive on a ship that had to be recovered.
  double drifting_crew = 0.0;
  // Share of a full crew that the captor can spare.
  double prize_crew = 0.0;
  double intel_per_boarding = 0.0;
};

struct OpinionRules {
  // How much an act counts for everyone it was not done to.
  double others_share = 0.0;
  // For each thousand prisoners released or pressed into the Holds.
  double release_per_thousand = 0.0;
  double press_per_thousand = 0.0;
  // No treatment of prisoners changes an opinion by more than this at once.
  double largest_change = 0.0;
  // How much better everyone thinks of a player who is remembered for a last stand.
  double legend = 0.0;
};

// When the player is told that they cannot win anymore: after so many days in a row on which their
// prospects are below a share of what the next key battle takes.
struct HopelessRules {
  double share = 0.0;
  int months = 0;
  int days = 0;
};

struct PrisonerRules {
  double ransom_per_thousand = 0.0;  // In Materiel.
  double press_manpower_per_thousand = 0.0;
  // Holders ask for this many times the value, less their willingness to give things back.
  double price_without_return = 0.0;
  // A captured ship is priced at this share of its value when new.
  double ship_price_share = 0.0;
  // Holders less willing than this never give anything back.
  double smallest_return = 0.0;
};

// How attacks change opinions, and what they gain.
struct WarRules {
  // Changes in the victim's opinion of the player.
  double first_strike = 0.0;  // The first attack on anyone not yet at war with the player.
  double betrayal = 0.0;      // The same, on an ally.
  double conquest = 0.0;
  double raid = 0.0;
  // Change in everyone else's opinion when the player beats pirates.
  double beaten_pirates = 0.0;
  // A raid takes this many months of a system's income, and no other can follow for a while.
  double raid_months = 0.0;
  int raid_pause_days = 0;
  // Conquered systems take this much longer to pay.
  int conquest_settling_days = 0;
  // A faction that loses ships worth this much in one battle gives up some systems nearby.
  double major_loss = 0.0;
  int systems_given_up = 0;
};

// What it takes for a system to join the player. Support and opinions are in points.
struct JoiningRules {
  double support_per_materiel = 0.0;
  // What a ruler thinks of aid to its subjects.
  double aid_opinion = 0.0;
  double revolt_support = 0.0;
  int revolt_days = 0;
  double crushed_support = 0.0;
  // What people nearby feel when a system joins the player freely, or is conquered.
  double hope = 0.0;
  double dread = 0.0;
  int hope_days = 0;  // How far away they still care.
  double alliance_opinion = 0.0;
  double treaty_opinion = 0.0;
  // Points of the player's ships that must be this close, so that a treaty is worth something.
  double protection = 0.0;
  int protection_days = 0;
  double purchase_opinion = 0.0;
  double purchase_months = 0.0;
  double vote_opinion = 0.0;
  int vote_days = 0;
  // A vote can differ from the true support by up to this much.
  double vote_uncertainty = 0.0;
  double lost_vote_support = 0.0;
};

// What independent worlds ask of the player.
struct FavorRules {
  int pause_days = 0;
  int patience_days = 0;
  // How often they want a band beaten, rather than supplies.
  double band_share = 0.0;
  double smallest_supplies = 0.0;
  double largest_supplies = 0.0;
  double supplies_opinion = 0.0;
  double pirates_opinion = 0.0;
};

struct BandRules {
  int rest_days = 0;
  int reach_days = 0;
  // A band stays in its lair while a ship has less than this share of its hull.
  double repair_below = 0.0;
};

// How the factions plan and fight.
struct PowerRules {
  int plan_days = 0;  // Between one plan and the next.
  // How much stronger they want to be than whatever is in the way.
  double attack_ratio = 1.0;
  // Weaker fleets, in points, stay where they are as guards.
  double smallest_fleet = 0.0;
  int reach_days = 0;
  // How much more a system counts if it was theirs, or if it is theirs and in danger.
  double own_worth = 1.0;
  double defense_worth = 1.0;
  // The same for a system of the player that it has no other claim to.
  double player_worth = 0.0;
  // The larger this is, the less distance matters.
  double distance_days = 0.0;
  int slack_days = 0;  // How much longer than planned a mission may take.
  // Between losing a system and planning to take it back, and between the beginning of an act and
  // the first plan against the player. Until then, only the squadrons of the story come.
  int regroup_days = 0;
  double repair_below = 0.0;
  // A faction keeps this many points of ships here for each Materiel its systems yield in a month,
  // or this share of the player's known strength in a war against them, whichever is more.
  double strength_per_materiel = 0.0;
  double response = 0.0;
  // Materiel beyond this goes to the rest of the faction, outside the arm.
  double largest_store = 0.0;
};

// A battle the story depends on, against a squadron from outside the arm that fights only the
// player. Losing it leads to another attempt against a stronger squadron.
struct KeyBattle {
  std::string id;
  std::string title;
  std::string briefing;
  std::string won;
  std::string lost;
  SystemId at;
  // Set if the squadron comes from there to attack. Otherwise it waits to be attacked.
  std::optional<SystemId> from;
  // Ship classes.
  std::vector<std::size_t> force;
  std::vector<std::size_t> reinforcements;
  std::vector<std::size_t> allies;  // Join the player at the place of the battle.
  std::vector<SystemId> rises;      // Join the player before it.
  std::vector<SystemId> gains;      // Join the player once they hear of a victory.
  double materiel = 0.0;
  double intel = 0.0;
};

struct StoryAct {
  std::string id;
  std::string title;
  std::string opening;
  PartyId against;
  std::vector<PartyId> truce;  // These stop fighting the player when it begins.
  std::vector<KeyBattle> battles;
};

// Without acts there is no story, and the factions keep still.
struct StoryInfo {
  int first_day = 0;
  int pause_days = 0;
  int notice_days = 0;  // Between word of an attack and its departure.
  int retry_days = 0;
  std::vector<StoryAct> acts;
  std::string peace;
  std::vector<std::string> terms;
  // Who holds what once peace is signed. Independent worlds are not part of it.
  std::vector<std::pair<SystemId, PartyId>> borders;
};

struct StartShip {
  std::string name;
  std::size_t ship_class = 0;
  bool flagship = false;
};
struct StartFleet {
  PartyId owner;
  SystemId at;
  std::vector<StartShip> ships;
};

// Everything about a campaign that never changes.
struct Content {
  Rules battle_rules;
  std::vector<ShipClass> ship_classes;
  std::vector<Party> parties;
  std::vector<StarSystem> systems;
  std::vector<Route> routes;
  std::vector<StartFleet> fleets;
  double worst_weather = 1.0;
  // How often an enemy fleet catches a courier that passes the system it is in.
  double couriers_caught = 0.0;
  EconomyRules economy;
  RepairRules repairs;
  AftermathRules aftermath;
  OpinionRules opinions;
  PrisonerRules prisoners;
  WarRules war;
  JoiningRules joining;
  FavorRules favors;
  BandRules bands;
  PowerRules powers;
  HopelessRules hopeless;
  StoryInfo story;
  // Where fleets meet, unless a battle has a place of its own.
  BattleTemplate meeting;

  // Days the fastest ship needs, by the shortest way.
  int courier_days(SystemId from, SystemId to) const;
  // The systems to pass through, ending with `to`. Empty if already there.
  std::vector<SystemId> path(SystemId from, SystemId to) const;
  // Throws std::runtime_error if the two are not neighbors.
  const Route& route(SystemId a, SystemId b) const;

  // Both throw std::runtime_error if there is no such id.
  SystemId find_system(const std::string& id) const;
  PartyId find_party(const std::string& id) const;

  // Worked out when loading: days between any two systems, and the first step on the way.
  std::vector<std::vector<int>> days_between;
  std::vector<std::vector<std::size_t>> first_step;
};

// Reads `data_dir`/campaign and the shared files. Throws std::runtime_error naming the file if
// anything is missing or invalid.
Content load_content(const std::filesystem::path& data_dir);

}  // namespace sim::campaign
