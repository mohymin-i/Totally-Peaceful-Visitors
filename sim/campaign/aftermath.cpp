// The part of Campaign that sorts out who keeps which ship after a battle.

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/points.hpp"

namespace sim::campaign {
namespace {

// What happens to a ship once the shooting is over.
enum class Fate { kKept, kRecovered, kCaptured, kGone };

Fate fate_of(const ShipResult& ship, std::optional<Side> holds_field) {
  // With nobody left to claim it, a ship stays with its own people.
  const bool field_is_ours = holds_field.value_or(ship.side) == ship.side;
  if (ship.air_lost) return Fate::kGone;
  switch (ship.status) {
    case ShipStatus::kNotArrived:
    case ShipStatus::kActive:
    case ShipStatus::kDeparted:
      return Fate::kKept;
    case ShipStatus::kDisabled:
    case ShipStatus::kSurrendered:
      return field_is_ours ? Fate::kRecovered : Fate::kCaptured;
    case ShipStatus::kMutinied:
      if (ship.deserted) return Fate::kGone;
      return field_is_ours ? Fate::kRecovered : Fate::kCaptured;
    case ShipStatus::kSeized:
      // A prize crew takes it home, unless it cannot sail and the other side holds the field.
      return ship.can_sail || !field_is_ours ? Fate::kCaptured : Fate::kRecovered;
    case ShipStatus::kDestroyed:
      break;
  }
  return Fate::kGone;
}

}  // namespace

std::vector<FleetShip> Campaign::battle_fleet(FleetId id) const {
  std::vector<FleetShip> ships;
  const Fleet* fleet = find_fleet(id);
  if (fleet == nullptr) return ships;
  // Crews without pay fight with less heart.
  const EconomyRules& rules = content_.economy;
  const double unpaid =
      static_cast<double>(state_.parties[fleet->owner.index].unpaid_days) / rules.unpaid_days;
  const double morale = 1.0 - (1.0 - rules.lowest_morale) * unpaid;
  for (const CampaignShip& ship : fleet->ships) {
    if (ship.dock_until > state_.day || !fit(ship)) continue;
    FleetShip entry{ship.name, ship_class(ship), ship.condition};
    entry.condition.gauges[Gauge::kMorale] *= morale;
    ships.push_back(entry);
  }
  return ships;
}

void Campaign::patch_up(CampaignShip& ship) const {
  const ShipClass& type = ship_class(ship);
  ShipCondition& now = ship.condition;
  now.hull = std::max(now.hull, content_.repairs.smallest_hull * type.hull);
  for (const Gauge gauge : kMachinery) {
    now.gauges[gauge] =
        std::max(now.gauges[gauge], content_.repairs.field_limit * type.gauges[gauge]);
  }
  now.gauges[Gauge::kMorale] = type.gauges[Gauge::kMorale];
}

std::optional<SystemId> Campaign::nearest_home(PartyId party, SystemId from) const {
  std::optional<SystemId> nearest;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    if (!(state_.systems[i].owner == party)) continue;
    if (!nearest || content_.courier_days(from, {i}) < content_.courier_days(from, *nearest)) {
      nearest = SystemId{i};
    }
  }
  return nearest;
}

void Campaign::retreat(Fleet& fleet) {
  // Staying in the same system would not be much of a retreat.
  std::optional<SystemId> to;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    if (!(state_.systems[i].owner == fleet.owner) || SystemId{i} == fleet.at) continue;
    if (!to || content_.courier_days(fleet.at, {i}) < content_.courier_days(fleet.at, *to)) {
      to = SystemId{i};
    }
  }
  if (!to) {
    // Back to the lair, or to any neighbor. Staying would only mean fighting the same battle again.
    const Party& owner = content_.parties[fleet.owner.index];
    if (owner.kind == PartyKind::kBand && !(owner.capital == fleet.at)) {
      to = owner.capital;
    } else {
      const auto route = std::ranges::find_if(content_.routes, [&](const Route& other) {
        return other.a == fleet.at || other.b == fleet.at;
      });
      to = route->a == fleet.at ? route->b : route->a;
    }
  }
  fleet.path = content_.path(fleet.at, *to);
  depart(fleet);
}

void Campaign::conclude_battle(FleetId player_side, FleetId enemy_side,
                               const BattleResult& result) {
  const Fleet* sides[] = {find_fleet(player_side), find_fleet(enemy_side)};
  if (sides[0] == nullptr || sides[1] == nullptr) {
    throw std::runtime_error("a fleet from this battle does not exist");
  }
  std::erase_if(state_.encounters, [&](const Encounter& encounter) {
    return encounter.attacker == player_side || encounter.defender == player_side;
  });
  const SystemId at = sides[0]->at;
  const bool key_battle_fought = is_story_force(enemy_side) && sides[0]->owner == kPlayer;
  const PartyId parties[] = {sides[0]->owner, sides[1]->owner};
  const bool flagship_present = std::ranges::any_of(sides[0]->ships, &CampaignShip::flagship) ||
                                std::ranges::any_of(sides[1]->ships, &CampaignShip::flagship);
  const auto index = [](Side side) { return side == Side::kPlayer ? 0 : 1; };
  const PartyId winner = parties[result.score >= 0.0 ? 0 : 1];
  const PartyId loser = parties[result.score >= 0.0 ? 1 : 0];
  report(EventKind::kBattle, at, winner, loser);

  double salvage = 0.0;
  double opinion_change = result.opinion_change;
  double value_lost[2] = {0.0, 0.0};
  std::vector<CampaignShip> captured[2];  // By the side that now has them.
  for (const ShipResult& ship : result.ships) {
    const int side = index(ship.side);
    std::vector<CampaignShip>& ships =
        own_fleet(parties[side], side == 0 ? player_side : enemy_side)->ships;
    const auto found = std::ranges::find(ships, ship.name, &CampaignShip::name);
    if (found == ships.end()) continue;  // It belongs to the place, not to a fleet.
    const PartyId owner = parties[side];
    const PartyId other = parties[1 - side];
    const ShipClass& type = ship_class(*found);
    found->condition = ship.condition;
    const double crew_left =
        type.crew * ship.condition.gauges[Gauge::kCrew] / type.gauges[Gauge::kCrew];
    const Fate fate = fate_of(ship, result.holds_field);
    if (fate == Fate::kCaptured || fate == Fate::kGone) {
      value_lost[side] += full_points(type, content_.battle_rules.points);
    }
    const auto keep_crew = [&](double most) {
      for (const Gauge gauge : {Gauge::kCrew, Gauge::kDefenders}) {
        found->condition.gauges[gauge] =
            std::min(found->condition.gauges[gauge], most * type.gauges[gauge]);
      }
      // Somebody has to be aboard to sail it home at all.
      double& crew = found->condition.gauges[Gauge::kCrew];
      crew =
          std::max(crew, std::min(most, content_.aftermath.prize_crew) * type.gauges[Gauge::kCrew]);
    };
    switch (fate) {
      case Fate::kKept:
        patch_up(*found);
        break;
      case Fate::kRecovered:
        if (ship.status != ShipStatus::kSurrendered) keep_crew(content_.aftermath.drifting_crew);
        patch_up(*found);
        report(EventKind::kShipRecovered, at, owner, other, ship.name);
        break;
      case Fate::kCaptured: {
        keep_crew(content_.aftermath.prize_crew);
        patch_up(*found);
        CampaignShip prize = std::move(*found);
        ships.erase(found);
        prize.flagship = false;
        state_.disappearances.push_back({prize.number.number, owner, at, state_.day});
        std::erase_if(state_.lost_ships,
                      [&](const LostShip& lost) { return lost.number == prize.number; });
        if (prize.taken_from == other) {
          prize.taken_from.reset();  // It is back where it belongs.
        } else {
          prize.taken_from = owner;
          state_.lost_ships.push_back(
              {prize.number, prize.name, prize.ship_class, owner, other, at, state_.day});
        }
        captured[1 - side].push_back(std::move(prize));
        // Whoever surrendered lives. Of those found on a wreck, it depends on the captor.
        double captives = 0.0;
        if (ship.status == ShipStatus::kSeized) captives = ship.captives;
        if (ship.status == ShipStatus::kSurrendered) captives = crew_left;
        if (ship.status == ShipStatus::kDisabled) captives = crew_left * custody(other, owner);
        add_prisoners({other, owner, captives, at, state_.day});
        if (captives >= 1.0) report(EventKind::kPrisonersTaken, at, other, owner);
        if (ship.status == ShipStatus::kSurrendered && !ship.betrayed && other == kPlayer) {
          opinion_change += content_.battle_rules.surrender.spared_opinion;
        }
        if (ship.status == ShipStatus::kSeized) {
          state_.parties[other.index].purse.intel += content_.aftermath.intel_per_boarding;
        }
        report(EventKind::kShipCaptured, at, other, owner, ship.name);
        break;
      }
      case Fate::kGone:
        // A crew that deserts takes its ship along.
        if (!ship.deserted) {
          salvage += content_.aftermath.salvage * full_points(type, content_.battle_rules.points);
        }
        state_.disappearances.push_back({found->number.number, owner, at, state_.day});
        std::erase_if(state_.lost_ships,
                      [&](const LostShip& lost) { return lost.number == found->number; });
        ships.erase(found);
        report(EventKind::kShipLost, at, owner, other, ship.name);
        break;
    }
  }

  if (result.holds_field) {
    state_.parties[parties[index(*result.holds_field)].index].purse.materiel += salvage;
  }
  for (const int side : {0, 1}) {
    const FleetId id = side == 0 ? player_side : enemy_side;
    const bool beaten = result.holds_field && index(*result.holds_field) != side;
    std::vector<CampaignShip> in_dock;
    {
      std::vector<CampaignShip>& ships = own_fleet(parties[side], id)->ships;
      for (CampaignShip& prize : captured[side]) ships.push_back(std::move(prize));
      if (ships.empty()) report(EventKind::kFleetLost, at, parties[side], parties[1 - side]);
      for (std::size_t i = 0; beaten && i < ships.size();) {
        if (ships[i].dock_until <= state_.day) {
          ++i;
          continue;
        }
        in_dock.push_back(std::move(ships[i]));
        ships.erase(ships.begin() + static_cast<std::ptrdiff_t>(i));
      }
    }
    // Ships in dock cannot flee, so whoever takes the system takes them too.
    if (!in_dock.empty()) add_fleet(parties[side], at).ships = std::move(in_dock);
    Fleet& fleet = *own_fleet(parties[side], id);
    if (beaten && !fleet.ships.empty()) retreat(fleet);
  }
  remove_empty_fleets();

  // An admiral without a flagship escapes to the nearest system that is still theirs.
  const bool flagship_left = std::ranges::any_of(state_.fleets, [](const Fleet& fleet) {
    return std::ranges::any_of(fleet.ships, &CampaignShip::flagship);
  });
  if (flagship_present && !flagship_left) {
    state_.parties[kPlayer.index].seat = nearest_home(kPlayer, at).value_or(at);
  }
  if (parties[0] == kPlayer) add_act(at, state_.day, parties[1], opinion_change);
  if (result.holds_field) {
    const int side = index(*result.holds_field);
    // What follows from a key battle is up to the story.
    after_victory(parties[side], parties[1 - side], at,
                  key_battle_fought ? 0.0 : value_lost[1 - side]);
  }
  if (key_battle_fought) settle_key_battle(player_side, result.holds_field == Side::kPlayer);
  record_history();
  update_known(kPlayer);
}

}  // namespace sim::campaign
