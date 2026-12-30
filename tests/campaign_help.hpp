#pragma once

// Shortcuts for tests of the campaign.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace campaign_help {

namespace campaign = sim::campaign;
using campaign::EventKind;
using campaign::kPlayer;
using campaign::Result;

// The whole campaign, with its story and factions at war.
inline const campaign::Content& full_content() {
  static const campaign::Content loaded = campaign::load_content(TPV_DATA_DIR);
  return loaded;
}

// The same without a story, so that nothing happens unless a test makes it happen.
inline const campaign::Content& content() {
  static const campaign::Content quiet = [] {
    campaign::Content copy = full_content();
    copy.story = {};
    return copy;
  }();
  return quiet;
}

inline campaign::Campaign start(std::uint64_t seed = 1) { return {content(), sim::Random(seed)}; }

// A campaign that starts out differently.
inline campaign::Campaign with_state(
    const std::function<void(campaign::State&, const campaign::Content&)>& change) {
  campaign::State state = start().state();
  change(state, content());
  return {content(), state};
}

inline campaign::Fleet& player_fleet(campaign::State& state) {
  return *std::ranges::find(state.fleets, kPlayer, &campaign::Fleet::owner);
}

inline std::size_t class_index(const campaign::Campaign& game, const std::string& id) {
  const auto& classes = game.content().ship_classes;
  return static_cast<std::size_t>(std::ranges::find(classes, id, &sim::ShipClass::id) -
                                  classes.begin());
}

inline campaign::CampaignShip extra_ship(const campaign::Content& data, const std::string& id,
                                         const std::string& name, std::int64_t number) {
  const auto found = std::ranges::find(data.ship_classes, id, &sim::ShipClass::id);
  campaign::CampaignShip ship;
  ship.number = {number};
  ship.name = name;
  ship.ship_class = static_cast<std::size_t>(found - data.ship_classes.begin());
  ship.condition = sim::new_condition(*found);
  return ship;
}

inline const campaign::Fleet* find_fleet_with(const campaign::Campaign& game,
                                              const std::string& ship) {
  for (const auto& fleet : game.state().fleets) {
    if (std::ranges::find(fleet.ships, ship, &campaign::CampaignShip::name) != fleet.ships.end()) {
      return &fleet;
    }
  }
  return nullptr;
}

inline bool has_ship(const campaign::Campaign& game, const std::string& ship) {
  return find_fleet_with(game, ship) != nullptr;
}

inline campaign::FleetId fleet_with(const campaign::Campaign& game, const std::string& ship) {
  const auto* fleet = find_fleet_with(game, ship);
  REQUIRE(fleet != nullptr);
  return fleet->id;
}

inline campaign::PartyId owner_of(const campaign::Campaign& game, const std::string& ship) {
  return game.find_fleet(fleet_with(game, ship))->owner;
}

inline campaign::ShipNumber ship_named(const campaign::Campaign& game, const std::string& name) {
  const auto& ships = game.find_fleet(fleet_with(game, name))->ships;
  return std::ranges::find(ships, name, &campaign::CampaignShip::name)->number;
}

inline campaign::FleetId flagship_fleet(const campaign::Campaign& game) {
  for (const auto& fleet : game.state().fleets) {
    if (std::ranges::any_of(fleet.ships, &campaign::CampaignShip::flagship)) return fleet.id;
  }
  FAIL("there is no flagship");
  return {};
}

inline int count_systems(const campaign::Campaign& game, campaign::PartyId party) {
  return static_cast<int>(
      std::ranges::count(game.state().systems, party, &campaign::SystemState::owner));
}

inline int count_ships(const campaign::Campaign& game, campaign::PartyId party) {
  int ships = 0;
  for (const auto& fleet : game.state().fleets) {
    if (fleet.owner == party) ships += static_cast<int>(fleet.ships.size());
  }
  return ships;
}

inline bool happened(const campaign::Campaign& game, EventKind kind) {
  return std::ranges::find(game.events(), kind, &campaign::Event::kind) != game.events().end();
}

// Orders from the present owner of a system, waiting for them to arrive.
inline bool submit_as_owner(campaign::Campaign& game, const campaign::CedeSystem& order) {
  const auto owner = game.state().systems[order.system.index].owner;
  if (game.submit(owner, order) != Result::kAccepted) return false;
  for (int i = 0; i < 400 && game.state().systems[order.system.index].owner == owner; ++i) {
    game.step();
  }
  return game.state().systems[order.system.index].owner == order.to;
}

// Hands a system over without any time passing.
inline void give_system(campaign::Campaign& game, const std::string& id, campaign::PartyId party) {
  campaign::State state = game.state();
  state.systems[game.content().find_system(id).index] = {party, state.day};
  game = campaign::Campaign(game.content(), state);
}

inline void move_and_wait(campaign::Campaign& game, campaign::FleetId fleet,
                          campaign::SystemId to) {
  REQUIRE(game.submit(kPlayer, campaign::MoveFleet{fleet, to}) == Result::kAccepted);
  while (!game.find_fleet(fleet)->in_port()) REQUIRE(game.step());
}

// Puts the fleet with this enemy ship beside the player's, and returns both.
inline std::pair<campaign::FleetId, campaign::FleetId> meet(campaign::Campaign& game,
                                                            const std::string& enemy_ship) {
  const auto mine = flagship_fleet(game);
  const auto theirs = fleet_with(game, enemy_ship);
  campaign::State state = game.state();
  std::ranges::find(state.fleets, theirs, &campaign::Fleet::id)->at = game.find_fleet(mine)->at;
  game = campaign::Campaign(game.content(), state);
  return {mine, theirs};
}

inline sim::BattleTemplate meeting() {
  const std::filesystem::path data = TPV_DATA_DIR;
  return sim::load_battle_template(data / "campaign/battles/meeting.json", data);
}

// A battle in which nothing happened, for tests to change.
inline sim::BattleResult quiet_result(const campaign::Campaign& game, campaign::FleetId mine,
                                      campaign::FleetId theirs) {
  return sim::battle_result(sim::Battle(
      sim::build_scenario(meeting(), game.battle_fleet(mine), game.battle_fleet(theirs), {}),
      sim::Random(1)));
}

inline sim::ShipResult& result_of(sim::BattleResult& result, const std::string& name) {
  const auto found = std::ranges::find(result.ships, name, &sim::ShipResult::name);
  REQUIRE(found != result.ships.end());
  return *found;
}

}  // namespace campaign_help
