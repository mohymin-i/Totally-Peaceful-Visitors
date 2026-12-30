// The part of Campaign that runs the pirate bands. Their captains decide on the spot, but use the
// same commands as everyone else.

#include <algorithm>
#include <utility>

#include "sim/campaign/campaign.hpp"

namespace sim::campaign {

Result Campaign::apply(PartyId from, const LocateBand& command) {
  PartyState& band = state_.parties[command.band.index];
  if (band.lair_known) return Result::kAlreadyKnown;
  Purse& purse = state_.parties[from.index].purse;
  if (purse.intel < 1.0) return Result::kCannotAfford;
  purse.intel -= 1.0;
  band.lair_known = true;
  return Result::kAccepted;
}

bool Campaign::is_prey(PartyId band, PartyId owner) const {
  return !is_pirate(content_.parties[owner.index].kind) &&
         !(content_.parties[band.index].patron == owner);
}

std::optional<SystemId> Campaign::pick_victim(PartyId band) {
  const Party& info = content_.parties[band.index];
  double own = 0.0;
  for (const Fleet& fleet : state_.fleets) {
    if (fleet.owner == band) own += strength(fleet);
  }
  std::vector<std::pair<double, SystemId>> options;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    const SystemId id{i};
    const SystemView& view = known(band, id).view;
    // Robbing the neighbors would give the lair away.
    if (id == info.capital || !is_prey(band, view.owner)) continue;
    if (content_.courier_days(info.capital, id) > content_.bands.reach_days) continue;
    double guards = 0.0;
    for (const SeenFleet& fleet : view.fleets) {
      if (!(fleet.owner == view.owner)) continue;
      for (const SeenShip& ship : fleet.ships) guards += ship.points;
    }
    if (guards < own) options.emplace_back(content_.systems[i].materiel, id);
  }
  if (options.empty()) return std::nullopt;
  // Richer systems are likelier, but not certain, so that nobody can be sure of being left alone.
  double total = 0.0;
  for (const auto& [worth, id] : options) total += worth;
  double roll = draw(0.0, total);
  for (const auto& [worth, id] : options) {
    roll -= worth;
    if (roll <= 0.0) return id;
  }
  return options.back().second;
}

void Campaign::send_guards_home() {
  for (const Fleet& fleet : std::vector(state_.fleets)) {
    const SystemId home = content_.parties[fleet.owner.index].capital;
    if (!is_independent(content_.parties[fleet.owner.index].kind) || !fleet.in_port()) continue;
    if (fleet.at == home || !(state_.systems[home.index].owner == fleet.owner)) continue;
    execute(fleet.owner, MoveFleet{fleet.id, home});
  }
}

void Campaign::run_bands() {
  for (std::size_t i = 0; i < content_.parties.size(); ++i) {
    if (content_.parties[i].kind != PartyKind::kBand) continue;
    const PartyId band{i};
    const SystemId lair = content_.parties[i].capital;
    std::vector<FleetId> fleets;
    for (const Fleet& fleet : state_.fleets) {
      if (fleet.owner == band && fleet.in_port() && !in_battle(fleet.id))
        fleets.push_back(fleet.id);
    }
    for (const FleetId id : fleets) {
      if (find_fleet(id) == nullptr) continue;
      const SystemId at = find_fleet(id)->at;
      if (at == lair) {
        bool busy = false;
        for (const CampaignShip& ship : std::vector(find_fleet(id)->ships)) {
          if (ship.dock_until > state_.day) busy = true;
          if (ship.condition.hull >= content_.bands.repair_below * ship_class(ship).hull) continue;
          execute(band, RepairShip{ship.number, 1.0});
          busy = true;  // Even without the money, it is not going out like this.
        }
        PartyState& state = state_.parties[i];
        if (busy || state.next_plan_day > state_.day) continue;
        state.next_plan_day = state_.day + content_.bands.rest_days;
        const auto victim = pick_victim(band);
        if (victim) execute(band, MoveFleet{id, *victim});
        continue;
      }
      const SystemState& system = state_.systems[at.index];
      if (is_prey(band, system.owner) && system.raided_until <= state_.day) {
        const auto guard = defender(system.owner, at);
        if (!guard) {
          execute(band, RaidSystem{id});
        } else if (!is_story_force(*guard) &&
                   strength(*find_fleet(id)) > strength(*find_fleet(*guard)) &&
                   !in_battle(*guard)) {
          execute(band, AttackFleet{id, *guard});
          continue;
        }
      }
      if (find_fleet(id) != nullptr) execute(band, MoveFleet{id, lair});
      state_.parties[i].next_plan_day = state_.day + content_.bands.rest_days;
    }
  }
}

}  // namespace sim::campaign
