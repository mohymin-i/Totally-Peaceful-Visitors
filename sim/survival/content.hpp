#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "sim/fleet/rules.hpp"
#include "sim/physics/boundary.hpp"

namespace sim::survival {

// Everything in this file is loaded from data/. See data/survival.json.

// What a fitting can change about a ship.
enum class Stat {
  kHull,
  kEngines,
  kPower,
  kReactor,
  kRange,
  kReload,
  kAntiAircraft,
  kFighters,
  kCrew,
  kDefenders,
  kBoardingCraft,
};

// Equipment that improves one ship for the rest of the run. Visitors use the same ones.
struct Fitting {
  std::string id;
  std::string name;
  std::string description;
  // As a share of what the ship is worth, so that equipping a cruiser costs more.
  double price = 0.0;
  // Each multiplies a value of the ship's class, except boarding craft, which are added.
  std::vector<std::pair<Stat, double>> changes;
};

// What a party of visitors is after.
enum class Aim { kShips, kStation };

struct ClassWeight {
  std::string ship_class;
  double weight = 0.0;
};

// One way of turning up uninvited.
struct VisitorKind {
  std::string id;
  std::string name;
  // Tells the player what to expect.
  std::string note;
  Aim aim = Aim::kShips;
  // The first wave it can come in, and how often compared with others.
  int from_wave = 1;
  double weight = 0.0;
  // If not zero, it always comes in every wave that this divides, and in no other.
  int every = 0;
  std::vector<ClassWeight> classes;
  // Times the points and the pay that are usual for the wave.
  double points = 1.0;
  double pay = 1.0;
  // In how many groups it comes. Zero gives every ship one of its own.
  int groups = 1;
  // Whether the groups come from evenly spaced directions instead of any.
  bool around = false;
  double gap_seconds = 0.0;
  // Share of hull, equipment and people that its ships still have.
  double condition = 1.0;
  // What it thinks of the player, which decides who gives up and who shows mercy.
  double opinion = 0.0;
  // A fitting that all of its ships have, or nothing.
  std::string fitting;
};

// Somewhere to receive visitors: a station that circles the first body.
struct Place {
  std::string id;
  std::string name;  // Of the station too.
  std::string note;
  std::vector<Body> bodies;
  Vec2 station;
  // Which way everyone circles: +1 counterclockwise, -1 clockwise.
  double turn = 1.0;
};

struct Tuning {
  double visiting_seconds = 0.0;
  // Points that visitors of the first wave are worth, and how much more each wave brings.
  double first_points = 0.0;
  double growth = 0.0;
  int most_visitors = 0;
  // Different parties at the door at the same time.
  int parties = 0;
  // Fittings for sale between two waves, and how many one ship has room for.
  int offers = 0;
  int most_fittings = 0;
  int most_ships = 0;

  double start_materiel = 0.0;
  // For every wave survived.
  double wage = 0.0;
  // Shares of what a ship is worth: for one in pieces, a disabled one, and one that was seized.
  double debris = 0.0;
  double wreck = 0.0;
  double prize = 0.0;
  // Shares of what a ship is worth, for replacing all of it and for hiring a new one.
  double repair = 0.0;
  double hire = 0.0;
  std::string hire_class;

  // What a crew gets back for free between waves: hull that is patched, and people who join.
  double patched_hull = 0.0;
  double recruited = 0.0;
  // Share of its crew that a seized ship sails with.
  double prize_crew = 0.0;

  // Where visitors appear, as a share of the way to the boundary, how far apart, and how fast.
  double arrival_share = 0.0;
  double arrival_spacing = 0.0;
  double arrival_speed = 0.0;
  double start_scatter = 0.0;
};

// The one wave that never ends. See endless.hpp.
struct EndlessTuning {
  std::string briefing;
  // Points that the first group is worth, and how much more each group brings.
  double first_points = 0.0;
  double growth = 0.0;
  // How many more ships each group may have than the one before, usually less than one.
  double more_ships = 0.0;
  int most_ships = 0;     // In one group.
  int most_present = 0;   // Of all groups, so that a battle stays readable.
  int most_fittings = 0;  // For each ship.
  // From the news of a group to its first ship, and from each of its ships to the next.
  double warning_seconds = 0.0;
  double stagger_seconds = 0.0;
  // From one group to the next, by which share that shrinks each time, and the least it can be.
  double gap_seconds = 0.0;
  double gap_shrink = 0.0;
  double least_gap_seconds = 0.0;
  // Kinds that come. Some only make sense where the player can choose, or read about them first.
  std::vector<std::string> visitors;
};

struct FirstShip {
  std::string name;
  std::string ship_class;
};

// Where a ship waits for visitors, compared with the station: further out, and further along the
// orbit.
struct Post {
  double out = 0.0;
  double along = 0.0;
};

struct Content {
  Rules rules;
  std::vector<ShipClass> ship_classes;
  std::string station_class;
  Tuning tuning;
  EndlessTuning endless;
  std::vector<Fitting> fittings;
  std::vector<VisitorKind> visitors;
  std::vector<Place> places;
  std::vector<FirstShip> first_ships;
  std::vector<Post> posts;
  std::vector<std::string> visitor_names;
  std::vector<std::string> hired_names;

  // All throw std::runtime_error if there is no such id.
  const ShipClass& ship_class(const std::string& id) const;
  const Fitting& fitting(const std::string& id) const;
  const VisitorKind& visitor(const std::string& id) const;
  const Place& place(const std::string& id) const;
};

// Reads `data_dir`/survival.json and the shared files. Throws std::runtime_error naming the file if
// anything is missing or invalid.
Content load_content(const std::filesystem::path& data_dir);

}  // namespace sim::survival
