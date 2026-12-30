// The part of Campaign in which fleets meet: attacks, raids, and what a victory leads to.

#include <algorithm>
#include <utility>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/points.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace sim::campaign {

double Campaign::strength(const Fleet& fleet) const {
  double total = 0.0;
  for (const FleetShip& ship : battle_fleet(fleet.id)) {
    total += full_points(ship.ship_class, content_.battle_rules.points) * ship.condition.hull /
             ship.ship_class.hull;
  }
  return total;
}

std::optional<FleetId> Campaign::defender(PartyId party, SystemId system) const {
  const Fleet* strongest = nullptr;
  for (const Fleet& fleet : state_.fleets) {
    if (!(fleet.owner == party) || !fleet.in_port() || !(fleet.at == system)) continue;
    if (battle_fleet(fleet.id).empty()) continue;
    if (strongest == nullptr || strength(fleet) > strength(*strongest)) strongest = &fleet;
  }
  return strongest == nullptr ? std::nullopt : std::optional(strongest->id);
}

bool Campaign::in_battle(FleetId fleet) const {
  return std::ranges::any_of(state_.encounters, [&](const Encounter& encounter) {
    return encounter.attacker == fleet || encounter.defender == fleet;
  });
}

void Campaign::drop_stale_encounters() {
  // A ship may have been handed back, or a system sold, since the battle was announced.
  std::erase_if(state_.encounters, [&](const Encounter& encounter) {
    const Fleet* a = find_fleet(encounter.attacker);
    const Fleet* b = find_fleet(encounter.defender);
    return a == nullptr || b == nullptr || a->owner == b->owner || !(a->at == b->at) ||
           !a->in_port() || !b->in_port() || battle_fleet(a->id).empty() ||
           battle_fleet(b->id).empty();
  });
}

std::optional<Encounter> Campaign::waiting_battle() const {
  for (const Encounter& encounter : state_.encounters) {
    const auto [first, second] = sides(encounter);
    const Fleet* fleet = find_fleet(first);
    if (fleet != nullptr && fleet->owner == kPlayer) return encounter;
  }
  return std::nullopt;
}

std::pair<FleetId, FleetId> Campaign::sides(const Encounter& encounter) const {
  const Fleet* defender = find_fleet(encounter.defender);
  if (defender != nullptr && defender->owner == kPlayer) {
    return {encounter.defender, encounter.attacker};
  }
  return {encounter.attacker, encounter.defender};
}

Scenario Campaign::scenario(const Encounter& encounter) const {
  const auto [first, second] = sides(encounter);
  const auto strongest = [&](FleetId id, std::size_t places) {
    std::vector<FleetShip> ships = battle_fleet(id);
    std::ranges::stable_sort(ships, std::greater{}, [&](const FleetShip& ship) {
      return full_points(ship.ship_class, content_.battle_rules.points);
    });
    if (ships.size() > places)
      ships.erase(ships.begin() + static_cast<std::ptrdiff_t>(places), ships.end());
    return ships;
  };
  const PartyId owner = find_fleet(first)->owner;
  const PartyId enemy = find_fleet(second)->owner;
  Standing standing = this->standing(enemy);
  if (!(owner == kPlayer)) {
    // Opinions are about the player, so they do not matter here.
    standing.opinion = 0.0;
    standing.reputation = 0.0;
  }
  Scenario scenario =
      build_scenario(content_.meeting, strongest(first, content_.meeting.player_places.size()),
                     strongest(second, content_.meeting.enemy_places.size()), standing);
  const KeyBattle* battle = key_battle();
  if (battle != nullptr && is_story_force(second)) {
    scenario.title = battle->title;
    scenario.briefing = battle->briefing;
  }
  return scenario;
}

void Campaign::fight(const Encounter& encounter) {
  const auto [first, second] = sides(encounter);
  Random random(state_.random);
  const std::uint64_t seed = random.next();
  state_.random = random.state();
  ScenarioRunner runner(scenario(encounter), Random(seed));
  while (!runner.finished()) runner.step();
  conclude_battle(first, second, battle_result(runner.battle()));
}

void Campaign::start_hostilities(PartyId from, PartyId victim, SystemId at) {
  if (victim == kPlayer) {
    state_.parties[from.index].at_war = true;
    state_.parties[from.index].ally = false;
  }
  if (!(from == kPlayer)) return;
  PartyState& state = state_.parties[victim.index];
  // Nobody minds what happens to pirates, except the pirates.
  const bool pirates = is_pirate(content_.parties[victim.index].kind);
  if (state.ally) {
    add_act(at, state_.day, victim, content_.war.betrayal);
  } else if (!state.at_war && !pirates) {
    add_act(at, state_.day, victim, content_.war.first_strike);
  }
  state.ally = false;
  state.at_war = true;
}

Result Campaign::apply(PartyId from, const AttackFleet& command) {
  const Fleet& fleet = *own_fleet(from, command.fleet);
  if (!fleet.in_port()) return Result::kInTransit;
  const Fleet* target = find_fleet(command.target);
  if (target == nullptr || target->owner == from || !target->in_port() ||
      !(target->at == fleet.at)) {
    return Result::kNoTarget;
  }
  const Party& owner = content_.parties[target->owner.index];
  const bool hidden = owner.kind == PartyKind::kBand && owner.capital == target->at &&
                      !state_.parties[target->owner.index].lair_known;
  if (from == kPlayer && hidden) return Result::kNoTarget;
  if (in_battle(command.target)) return Result::kInBattle;
  if (battle_fleet(fleet.id).empty()) return Result::kUnfitToTravel;
  if (battle_fleet(target->id).empty()) return Result::kNobodyToFight;
  const bool player_involved = from == kPlayer || target->owner == kPlayer;
  start_hostilities(from, target->owner, fleet.at);
  const Encounter encounter{command.fleet, command.target};
  state_.encounters.push_back(encounter);
  if (!player_involved) fight(encounter);
  return Result::kAccepted;
}

Result Campaign::check_assault(PartyId from, FleetId id) const {
  const Fleet& fleet = *find_fleet(id);
  if (!fleet.in_port()) return Result::kInTransit;
  if (battle_fleet(id).empty()) return Result::kUnfitToTravel;
  const PartyId owner = state_.systems[fleet.at.index].owner;
  if (owner == from) return Result::kYourOwnSystem;
  return defender(owner, fleet.at) ? Result::kDefended : Result::kAccepted;
}

Result Campaign::apply(PartyId from, const RaidSystem& command) {
  const Result result = check_assault(from, command.fleet);
  if (result != Result::kAccepted) return result;
  const SystemId at = find_fleet(command.fleet)->at;
  SystemState& system = state_.systems[at.index];
  if (system.raided_until > state_.day) return Result::kRaidedLately;
  const PartyId victim = system.owner;
  Purse& purse = state_.parties[victim.index].purse;
  const double loot =
      std::min(purse.materiel, content_.war.raid_months * content_.systems[at.index].materiel);
  purse.materiel -= loot;
  state_.parties[from.index].purse.materiel += loot;
  system.raided_until = state_.day + content_.war.raid_pause_days;
  start_hostilities(from, victim, at);
  if (from == kPlayer && !is_pirate(content_.parties[victim.index].kind)) {
    add_act(at, state_.day, victim, content_.war.raid);
  }
  report(EventKind::kRaided, at, victim, from);
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const ConquerSystem& command) {
  const Result result = check_assault(from, command.fleet);
  if (result != Result::kAccepted) return result;
  const SystemId at = find_fleet(command.fleet)->at;
  const PartyId victim = state_.systems[at.index].owner;
  start_hostilities(from, victim, at);
  // People who have risen up are being freed, not conquered.
  const bool freed = from == kPlayer && state_.systems[at.index].revolt_ends;
  if (from == kPlayer && !freed && !is_pirate(content_.parties[victim.index].kind)) {
    add_act(at, state_.day, victim, content_.war.conquest);
  }
  join(at, from, freed ? Way::kRevolt : Way::kConquest);
  return Result::kAccepted;
}

void Campaign::after_victory(PartyId winner, PartyId loser, SystemId at, double value_lost) {
  const Party& beaten = content_.parties[loser.index];
  if (winner == kPlayer && is_pirate(beaten.kind)) {
    add_act(at, state_.day, loser, 0.0, content_.war.beaten_pirates);
  }
  if (beaten.kind == PartyKind::kBand &&
      std::ranges::find(state_.fleets, loser, &Fleet::owner) == state_.fleets.end()) {
    report(EventKind::kBandDestroyed, at, winner, loser);
    if (winner == kPlayer && beaten.patron) {
      add_act(at, state_.day, *beaten.patron, -content_.favors.pirates_opinion, 0.0);
    }
    for (std::size_t i = 0; i < state_.parties.size(); ++i) {
      PartyState& party = state_.parties[i];
      if (!party.favor || !(party.favor->band == loser)) continue;
      party.favor.reset();
      party.next_plan_day = state_.day + content_.favors.pause_days;
      if (!(winner == kPlayer)) continue;
      add_act(at, state_.day, {i}, content_.favors.pirates_opinion, 0.0);
      report(EventKind::kFavorDone, at, {i}, kPlayer);
    }
  }
  if (beaten.kind != PartyKind::kFaction || value_lost < content_.war.major_loss) return;
  // Nobody gives up to a band of robbers.
  if (!(winner == kPlayer) && content_.parties[winner.index].kind != PartyKind::kFaction) return;
  // Such a defeat makes the nearest systems give up, once they hear of it. The capital never does.
  std::vector<SystemId> nearby;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    // Another faction only accepts what it wants.
    if (!(winner == kPlayer) && desire(winner, {i}, loser) <= 0.0) continue;
    if (state_.systems[i].owner == loser && !(state_.parties[loser.index].seat == SystemId{i})) {
      nearby.push_back({i});
    }
  }
  const auto days = [&](SystemId system) { return content_.courier_days(at, system); };
  std::ranges::stable_sort(nearby, {}, days);
  nearby.resize(std::min(nearby.size(), static_cast<std::size_t>(content_.war.systems_given_up)));
  for (const SystemId system : nearby) {
    state_.rumors.push_back({system, state_.day + days(system), 0.0, loser, winner});
  }
}

}  // namespace sim::campaign
