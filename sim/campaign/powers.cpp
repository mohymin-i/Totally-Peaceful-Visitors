// The part of Campaign that plays the three factions.
//
// There are two levels, because news is slow. Headquarters plan once a month by what they know,
// which may be months old, and their orders travel by courier like anyone else's. Captains act on
// what they see where they are. A single planner that sees everything would be simpler and
// stronger, but the player could then never surprise it.

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/points.hpp"

namespace sim::campaign {

double Campaign::seen_points(const CampaignShip& ship) const {
  if (ship.dock_until > state_.day || !fit(ship)) return 0.0;
  const ShipClass& type = ship_class(ship);
  return std::round(full_points(type, content_.battle_rules.points) * ship.condition.hull /
                    type.hull);
}

bool Campaign::hostile(PartyId power, PartyId other) const {
  if (power == other) return false;
  if (other == kPlayer) return state_.parties[power.index].at_war;
  if (content_.parties[other.index].kind == PartyKind::kBand) return true;
  const std::vector<PartyId>& enemies = content_.parties[power.index].enemies;
  return std::ranges::find(enemies, other) != enemies.end();
}

double Campaign::desire(PartyId power, SystemId system, PartyId owner) const {
  const PowerRules& rules = content_.powers;
  if (content_.systems[system.index].owner == power) return rules.own_worth;
  const std::vector<SystemId>& aims = content_.parties[power.index].aims;
  if (std::ranges::find(aims, system) != aims.end()) return 1.0;
  // In a war with the player, whatever is theirs is worth taking.
  return owner == kPlayer ? rules.player_worth : 0.0;
}

std::optional<FleetId> Campaign::enemy_in_sight(PartyId power, SystemId at) const {
  const Fleet* strongest = nullptr;
  for (const Fleet& fleet : state_.fleets) {
    if (!fleet.in_port() || !(fleet.at == at) || !hostile(power, fleet.owner)) continue;
    const Party& owner = content_.parties[fleet.owner.index];
    if (owner.kind == PartyKind::kBand && owner.capital == at) continue;  // It is hiding.
    if (is_story_force(fleet.id) || in_battle(fleet.id) || battle_fleet(fleet.id).empty()) continue;
    if (strongest == nullptr || strength(fleet) > strength(*strongest)) strongest = &fleet;
  }
  return strongest == nullptr ? std::nullopt : std::optional(strongest->id);
}

std::string Campaign::unused_name(PartyId party) const {
  const std::vector<std::string>& names = content_.parties[party.index].ship_names;
  for (int round = 1;; ++round) {
    for (const std::string& name : names) {
      const std::string full = round == 1 ? name : name + " " + std::to_string(round);
      if (!name_taken(full)) return full;
    }
  }
}

void Campaign::run_powers() {
  if (content_.story.acts.empty() || state_.story.phase == StoryPhase::kPeace) return;
  for (std::size_t i = 0; i < content_.parties.size(); ++i) {
    if (content_.parties[i].kind != PartyKind::kFaction) continue;
    std::vector<FleetId> fleets;
    for (const Fleet& fleet : state_.fleets) {
      if (fleet.owner == PartyId{i} && fleet.in_port()) fleets.push_back(fleet.id);
    }
    for (const FleetId fleet : fleets) lead_fleet({i}, fleet);
    PartyState& state = state_.parties[i];
    if (state.next_plan_day > state_.day) continue;
    state.next_plan_day = state_.day + content_.powers.plan_days;
    plan_war({i});
  }
}

void Campaign::lead_fleet(PartyId power, FleetId id) {
  // An earlier battle on this day may have ended this fleet or driven it away.
  const Fleet* fleet = find_fleet(id);
  if (fleet == nullptr || !(fleet->owner == power) || !fleet->in_port()) return;
  if (is_story_force(id) || in_battle(id)) return;
  const SystemId at = fleet->at;
  const PartyId owner = state_.systems[at.index].owner;
  const auto enemy = enemy_in_sight(power, at);
  if (enemy) {
    const double needed = content_.powers.attack_ratio * strength(*find_fleet(*enemy));
    if (strength(*fleet) >= needed) execute(power, AttackFleet{id, *enemy});
    return;
  }
  const std::vector<CampaignShip> ships = fleet->ships;
  const auto damaged = [&](const CampaignShip& ship) {
    return !fit(ship) || ship.condition.hull < content_.powers.repair_below * ship_class(ship).hull;
  };
  // A few wrecks, such as prizes, are no reason to leave an undefended system alone. Once it is
  // taken, they can be repaired there.
  double whole = 0.0;
  double worn = 0.0;
  for (const CampaignShip& ship : ships) {
    (damaged(ship) ? worn : whole) += full_points(ship_class(ship), content_.battle_rules.points);
  }
  if (whole > worn && hostile(power, owner) && desire(power, at, owner) > 0.0 &&
      execute(power, ConquerSystem{id}) == Result::kAccepted) {
    return;
  }
  if (std::ranges::any_of(ships, damaged)) {
    if (owner == power) {
      for (const CampaignShip& ship : ships) {
        if (damaged(ship)) execute(power, RepairShip{ship.number, 1.0});
      }
    } else if (const auto home = nearest_home(power, at)) {
      execute(power, MoveFleet{id, *home});
    }
  }
}

void Campaign::plan_war(PartyId power) {
  const PowerRules& rules = content_.powers;
  PartyState& state = state_.parties[power.index];
  std::erase_if(state.missions,
                [&](const Mission& mission) { return mission.over_day <= state_.day; });

  // The latest known place of every fleet, whoever owns it.
  struct Known {
    PartyId owner;
    SystemId at;
    double points = 0.0;
    int day = 0;
  };
  std::map<std::int64_t, Known> fleets;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    const Sighting& sighting = known(power, {i});
    for (const SeenFleet& fleet : sighting.view.fleets) {
      // The squadrons of the story belong to somebody else's plan.
      if (fleet.owner == power && is_story_force(fleet.id)) continue;
      double points = 0.0;
      for (const SeenShip& ship : fleet.ships) points += ship.points;
      const auto [entry, first] = fleets.try_emplace(fleet.id.number);
      if (first || sighting.day > entry->second.day) {
        entry->second = {fleet.owner, {i}, points, sighting.day};
      }
    }
  }
  const auto on_mission = [&](std::int64_t fleet) {
    return std::ranges::any_of(
        state.missions, [&](const Mission& mission) { return mission.fleet.number == fleet; });
  };

  double own_strength = 0.0;
  for (const auto& [number, fleet] : fleets) {
    if (fleet.owner == power && !on_mission(number)) own_strength += fleet.points;
  }
  for (const Mission& mission : state.missions) own_strength += mission.points;
  plan_ships(power, own_strength);

  for (const auto& [number, fleet] : fleets) {
    if (!(fleet.owner == power) || fleet.points < rules.smallest_fleet || on_mission(number)) {
      continue;
    }
    std::optional<SystemId> target;
    double best = 0.0;
    for (std::size_t i = 0; i < state_.systems.size(); ++i) {
      const SystemId place{i};
      const PartyId owner = known(power, place).view.owner;
      double guards = 0.0;
      bool only_player = true;
      for (const auto& [other_number, other] : fleets) {
        if (!(other.at == place) || !hostile(power, other.owner)) continue;
        guards += other.points;
        if (!(other.owner == kPlayer)) only_player = false;
      }
      double worth = 0.0;
      if (owner == power && guards > 0.0) {
        worth = rules.defense_worth;
      } else if (hostile(power, owner) && desire(power, place, owner) > 0.0) {
        // The day is part of the news that it changed hands, so nothing is given away here.
        const SystemState& system = state_.systems[i];
        const bool fresh = system.owner == owner && known(power, place).day >= system.joined_day &&
                           state_.day < system.joined_day + rules.regroup_days;
        if (!fresh) worth = desire(power, place, owner);
      }
      const bool against_player = owner == kPlayer || (owner == power && only_player);
      if (against_player && state_.day < state.strikes_from_day) continue;
      const int days = content_.courier_days(fleet.at, place);
      const bool taken = std::ranges::any_of(
          state.missions, [&](const Mission& mission) { return mission.to == place; });
      if (worth <= 0.0 || taken || place == fleet.at || days > rules.reach_days) continue;
      if (fleet.points < rules.attack_ratio * guards) continue;
      worth *= content_.systems[i].materiel / (days + rules.distance_days);
      if (worth <= best) continue;
      best = worth;
      target = place;
    }
    // With nothing to do, it goes home to be found again.
    if (!target && !(known(power, fleet.at).view.owner == power)) target = state.seat;
    if (!target) continue;
    const FleetId id{number};
    if (submit(power, MoveFleet{id, *target}) != Result::kAccepted) continue;
    const double days = content_.courier_days(state.seat, fleet.at) +
                        content_.courier_days(fleet.at, *target) * content_.worst_weather +
                        content_.courier_days(*target, state.seat) + rules.slack_days;
    state.missions.push_back(
        {id, *target, fleet.points, state_.day + static_cast<int>(std::ceil(days))});
  }
}

void Campaign::plan_ships(PartyId power, double strength) {
  const PowerRules& rules = content_.powers;
  const std::size_t type = content_.economy.militia_class;
  const std::optional<ShipPrice>& price = content_.economy.classes[type].price;
  if (!price) return;
  const double each = full_points(content_.ship_classes[type], content_.battle_rules.points);
  for (const Construction& work : state_.constructions) {
    if (work.owner == power) strength += each;
  }
  const SystemId seat = state_.parties[power.index].seat;
  double yield = 0.0;
  double feared = 0.0;
  std::optional<SystemId> yard;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    const SystemView& view = known(power, {i}).view;
    for (const SeenFleet& fleet : view.fleets) {
      if (!(fleet.owner == kPlayer) || !hostile(power, kPlayer)) continue;
      for (const SeenShip& ship : fleet.ships) feared += ship.points;
    }
    if (!(view.owner == power)) continue;
    yield += content_.systems[i].materiel;
    if (!content_.systems[i].shipyard) continue;
    if (!yard || content_.courier_days(seat, {i}) < content_.courier_days(seat, *yard)) {
      yard = SystemId{i};
    }
  }
  const double most = std::max(rules.strength_per_materiel * yield, rules.response * feared);
  const Purse& purse = state_.parties[power.index].purse;
  if (!yard || strength + each > most || purse.materiel < price->materiel ||
      purse.manpower < price->manpower) {
    return;
  }
  submit(power, BuildShip{*yard, type, unused_name(power)});
}

}  // namespace sim::campaign
