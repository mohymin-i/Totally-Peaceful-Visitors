// The part of Campaign in which systems join the player or somebody else, by force or by choice.

#include <algorithm>
#include <cmath>
#include <utility>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/points.hpp"

namespace sim::campaign {
namespace {

double limit(double support) { return std::clamp(support, 0.0, 100.0); }

}  // namespace

bool Campaign::has_dock(PartyId party, SystemId system) const {
  const PartyId owner = state_.systems[system.index].owner;
  if (owner == party) return true;
  if (party == kPlayer) return state_.parties[owner.index].ally;
  const Party& info = content_.parties[party.index];
  return info.kind == PartyKind::kBand && info.capital == system;
}

double Campaign::purchase_price(PartyId party) const {
  const double opinion = state_.parties[party.index].opinion / 100.0;
  return content_.joining.purchase_months *
         content_.systems[content_.parties[party.index].capital.index].materiel *
         (content_.prisoners.price_without_return - opinion);
}

double Campaign::protection(SystemId system) const {
  double total = 0.0;
  for (const Fleet& fleet : state_.fleets) {
    if (!(fleet.owner == kPlayer) || !fleet.in_port()) continue;
    if (content_.courier_days(fleet.at, system) > content_.joining.protection_days) continue;
    for (const FleetShip& ship : battle_fleet(fleet.id)) {
      total += full_points(ship.ship_class, content_.battle_rules.points);
    }
  }
  return total;
}

// --- Joining ---

void Campaign::hand_over(Fleet& fleet, PartyId to, bool willing) {
  const PartyId before = fleet.owner;
  const SystemId system = fleet.at;
  fleet.owner = to;
  state_.disappearances.push_back({fleet.id.number, before, system, state_.day});
  for (CampaignShip& ship : fleet.ships) {
    state_.disappearances.push_back({ship.number.number, before, system, state_.day});
    ship.flagship = false;
    if (willing) continue;
    ship.taken_from = before;
    std::erase_if(state_.lost_ships,
                  [&](const LostShip& lost) { return lost.number == ship.number; });
    state_.lost_ships.push_back(
        {ship.number, ship.name, ship.ship_class, before, to, system, state_.day});
    report(EventKind::kShipCaptured, system, to, before, ship.name);
  }
}

void Campaign::join(SystemId system, PartyId to, Way way) {
  constexpr const char* kNames[] = {"revolt",   "treaty",     "conquest",
                                    "purchase", "referendum", "surrender"};
  const PartyId before = state_.systems[system.index].owner;
  const bool willing = way == Way::kTreaty || way == Way::kPurchase || way == Way::kReferendum;
  // The guards come along if their ruler agreed. Otherwise only ships that could not flee are left,
  // and those are prizes.
  for (Fleet& fleet : state_.fleets) {
    if (!(fleet.owner == before) || !fleet.in_port() || !(fleet.at == system)) continue;
    if (is_story_force(fleet.id)) continue;
    hand_over(fleet, to, willing);
  }
  change_owner(system, to, kNames[static_cast<std::size_t>(way)]);
  if (way == Way::kConquest) {
    state_.systems[system.index].joined_day += content_.war.conquest_settling_days;
  }
  if (willing) {
    state_.parties[before.index].ally = false;
    state_.parties[before.index].favor.reset();
  }
  if (!(to == kPlayer)) return;
  // People nearby take heart, or take fright, once they hear of it.
  const double feeling = way == Way::kConquest ? content_.joining.dread : content_.joining.hope;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    const int days = content_.courier_days(system, {i});
    if (SystemId{i} == system || days > content_.joining.hope_days) continue;
    state_.rumors.push_back({{i}, state_.day + days, feeling, std::nullopt, to});
  }
}

void Campaign::settle_revolts_and_votes() {
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    const SystemId id{i};
    SystemState& system = state_.systems[i];
    if (system.revolt_ends && *system.revolt_ends <= state_.day) {
      if (defender(system.owner, id)) {
        system.revolt_ends.reset();
        system.support = std::min(system.support, content_.joining.crushed_support);
        report(EventKind::kRevoltCrushed, id, system.owner, kPlayer);
      } else {
        join(id, kPlayer, Way::kRevolt);
      }
    }
    if (system.vote_day && *system.vote_day <= state_.day) {
      system.vote_day.reset();
      constexpr double kMajority = 50.0;
      const double doubt = content_.joining.vote_uncertainty;
      if (system.support + draw(-doubt, doubt) > kMajority) {
        join(id, kPlayer, Way::kReferendum);
      } else {
        system.support = limit(system.support + content_.joining.lost_vote_support);
        report(EventKind::kVoteLost, id, system.owner, kPlayer);
      }
    }
  }
}

void Campaign::spread_rumors() {
  std::vector<Rumor> due;
  std::erase_if(state_.rumors, [&](const Rumor& rumor) {
    if (rumor.day > state_.day) return false;
    due.push_back(rumor);
    return true;
  });
  for (const Rumor& rumor : due) {
    SystemState& system = state_.systems[rumor.at.index];
    system.support = limit(system.support + rumor.support);
    // Nobody gives up under the guns of their own ruler.
    if (!rumor.abandons || !(system.owner == *rumor.abandons)) continue;
    if (rumor.certain || !defender(system.owner, rumor.at)) give_up(rumor.at, rumor.joins);
  }
}

Result Campaign::apply(PartyId from, const SendAid& command) {
  SystemState& system = state_.systems[command.system.index];
  if (system.owner == from) return Result::kYourOwnSystem;
  Purse& purse = state_.parties[from.index].purse;
  if (purse.materiel < command.materiel) return Result::kCannotAfford;
  purse.materiel -= command.materiel;
  system.support = limit(system.support + command.materiel * content_.joining.support_per_materiel);
  // An independent ruler is glad of it. A foreign one sees it for what it is.
  if (content_.parties[system.owner.index].kind == PartyKind::kFaction) {
    add_act(command.system, state_.day, system.owner, content_.joining.aid_opinion, 0.0);
  }
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const CallRevolt& command) {
  SystemState& system = state_.systems[command.system.index];
  if (system.owner == from) return Result::kYourOwnSystem;
  if (content_.parties[system.owner.index].kind != PartyKind::kFaction) {
    return Result::kCannotRevolt;
  }
  if (system.revolt_ends) return Result::kAlreadyInRevolt;
  if (system.support < content_.joining.revolt_support) return Result::kNotEnoughSupport;
  system.revolt_ends = state_.day + content_.joining.revolt_days;
  start_hostilities(from, system.owner, command.system);
  report(EventKind::kRevoltBegan, command.system, from, system.owner);
  return Result::kAccepted;
}

// --- Letters to independent worlds ---

Result Campaign::propose(OfferKind kind, PartyId from, PartyId to, double price) {
  const auto waiting = [&](const Offer& offer) {
    return offer.kind == kind && offer.from == from && offer.to == to;
  };
  if (std::ranges::any_of(state_.offers, waiting)) return Result::kAlreadyOffered;
  Purse& purse = state_.parties[from.index].purse;
  if (purse.materiel < price) return Result::kCannotAfford;
  purse.materiel -= price;
  send_offer({kind, from, to, price, 0.0, {}});
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const OfferAlliance& command) {
  // While the answer is on its way, the player does not know of the alliance yet.
  const Result result = propose(OfferKind::kAlliance, from, command.party, 0.0);
  if (result != Result::kAccepted || !state_.parties[command.party.index].ally) return result;
  state_.offers.pop_back();
  return Result::kAlreadyAllied;
}

Result Campaign::apply(PartyId from, const OfferTreaty& command) {
  return propose(OfferKind::kTreaty, from, command.party, 0.0);
}

Result Campaign::apply(PartyId from, const OfferPurchase& command) {
  return propose(OfferKind::kPurchase, from, command.party, purchase_price(command.party));
}

Result Campaign::apply(PartyId from, const AskReferendum& command) {
  return propose(OfferKind::kReferendum, from, command.party, 0.0);
}

Result Campaign::apply(PartyId from, const GrantFavor& command) {
  const std::optional<Favor>& favor = state_.parties[command.party.index].favor;
  if (!favor || favor->band ||
      !has_heard(from, content_.parties[command.party.index].capital, favor->asked_day)) {
    return Result::kNoFavorAsked;
  }
  return propose(OfferKind::kSupplies, from, command.party, favor->materiel);
}

bool Campaign::answer_proposal(const Offer& offer) {
  const JoiningRules& rules = content_.joining;
  const SystemId home = content_.parties[offer.to.index].capital;
  PartyState& state = state_.parties[offer.to.index];
  if (!(state_.systems[home.index].owner == offer.to)) return false;  // It has a new ruler.
  switch (offer.kind) {
    case OfferKind::kAlliance:
      if (state.opinion < rules.alliance_opinion) return false;
      state.ally = true;
      state.at_war = false;
      report(EventKind::kAllied, home, offer.to, offer.from);
      return true;
    case OfferKind::kTreaty:
      if (state.opinion < rules.treaty_opinion || protection(home) < rules.protection) return false;
      join(home, offer.from, Way::kTreaty);
      return true;
    case OfferKind::kPurchase:
      if (state.opinion < rules.purchase_opinion) return false;
      state.purse.materiel += offer.price;
      join(home, offer.from, Way::kPurchase);
      return true;
    case OfferKind::kReferendum:
      if (state.opinion < rules.vote_opinion || state_.systems[home.index].vote_day) return false;
      state_.systems[home.index].vote_day = state_.day + rules.vote_days;
      return true;
    case OfferKind::kSupplies:
      if (!state.favor || state.favor->band) return false;
      state.favor.reset();
      state.next_plan_day = state_.day + content_.favors.pause_days;
      add_act(home, state_.day, offer.to, content_.favors.supplies_opinion, 0.0);
      report(EventKind::kFavorDone, home, offer.to, offer.from);
      return true;
    default:
      return false;
  }
}

void Campaign::ask_for_favors() {
  const FavorRules& rules = content_.favors;
  std::vector<PartyId> bands;
  for (std::size_t i = 0; i < content_.parties.size(); ++i) {
    const bool alive =
        std::ranges::find(state_.fleets, PartyId{i}, &Fleet::owner) != state_.fleets.end();
    if (content_.parties[i].kind == PartyKind::kBand && alive) bands.push_back({i});
  }
  for (std::size_t i = 0; i < content_.parties.size(); ++i) {
    const Party& party = content_.parties[i];
    PartyState& state = state_.parties[i];
    if (!is_independent(party.kind) || !(state_.systems[party.capital.index].owner == PartyId{i})) {
      continue;
    }
    if (state.favor && state.favor->until_day <= state_.day) {
      state.favor.reset();
      state.next_plan_day = state_.day + rules.pause_days;
    }
    if (state.favor || state.next_plan_day > state_.day) continue;
    Favor favor;
    favor.asked_day = state_.day;
    favor.until_day = state_.day + rules.patience_days;
    // Pirates do not mind other pirates.
    const bool wants_peace = party.kind == PartyKind::kIndependent && !bands.empty();
    if (wants_peace && draw(0.0, 1.0) < rules.band_share) {
      const double pick = draw(0.0, static_cast<double>(bands.size()));
      favor.band = bands[static_cast<std::size_t>(pick)];
    } else {
      favor.materiel = std::round(draw(rules.smallest_supplies, rules.largest_supplies));
    }
    state.favor = favor;
    report(EventKind::kFavorAsked, party.capital, {i}, kPlayer);
  }
}

}  // namespace sim::campaign
