#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "sim/fleet/rules.hpp"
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

enum class PartyKind { kPlayer, kFaction, kIndependent, kPirates };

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
  // Where its orders come from. The player's come from the flagship.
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
  EconomyRules economy;
  RepairRules repairs;
  AftermathRules aftermath;
  OpinionRules opinions;
  PrisonerRules prisoners;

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
