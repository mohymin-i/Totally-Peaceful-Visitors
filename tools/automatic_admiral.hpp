#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "sim/campaign/campaign.hpp"

// Plays the player's side of a campaign, to measure its balance. It knows only what a player would,
// and acts only through commands.
struct Strategy {
  std::string name;
  // How much stronger than the enemy it wants to be before it attacks.
  double attack_ratio = 1.0;
  // Repairs ships with less of their hull than this before the next battle.
  double repair_below = 1.0;
  // Whether it deals with independent worlds.
  bool diplomacy = true;
};

const std::vector<Strategy>& strategies();

class AutomaticAdmiral {
 public:
  AutomaticAdmiral(sim::campaign::Campaign& campaign, Strategy strategy)
      : campaign_(campaign), strategy_(std::move(strategy)) {}

  // Gives the orders of one day. Battles are left to the caller.
  void act();

 private:
  using Report = sim::campaign::Campaign::FleetReport;

  std::optional<Report> main_fleet() const;
  void gather(const Report& main);
  void lead(const Report& main);
  // Orders repairs, and returns whether the fleet has to wait for them.
  bool repair(const Report& main);
  void build();
  // Whether it has ships enough to spend Materiel on anything else.
  bool has_spare() const;
  // Breaks up what it cannot pay for, the most damaged first.
  void save_money(const Report& main);
  // Helps colonies of an enemy to rise, or takes a system by force if it has none left.
  void free_colonies();
  bool take_a_home(const Report& main);
  bool has_yard() const;
  void deal_with_independents();
  void deal_with_captors();
  bool attack(const Report& main, sim::campaign::SystemId at);
  void go(const Report& fleet, sim::campaign::SystemId to);
  bool has_dock(sim::campaign::SystemId system) const;
  // The nearest system that satisfies a condition.
  template <typename Condition>
  std::optional<sim::campaign::SystemId> nearest(sim::campaign::SystemId from,
                                                 Condition condition) const;
  double known_enemy(sim::campaign::PartyId enemy, sim::campaign::SystemId at) const;
  bool holds_any() const;

  sim::campaign::Campaign& campaign_;
  Strategy strategy_;
  int built_ = 0;
  int next_build_day_ = 0;
  // When it last wrote to each party, so that it does not write every day.
  std::map<std::size_t, int> wrote_;
};
