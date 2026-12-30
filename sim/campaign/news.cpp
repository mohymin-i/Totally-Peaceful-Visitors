// The part of Campaign that decides who knows what, and since when.
//
// Everything rests on one date per party and system: that of the latest news from there. What a
// party sees, which messages reach it and what it thinks of the player all follow from it, so that
// nothing can be known too early.

#include <algorithm>
#include <utility>

#include "sim/campaign/campaign.hpp"

namespace sim::campaign {
namespace {

// Who wants to hear of an event besides those it happened to.
bool is_public(EventKind kind) {
  switch (kind) {
    case EventKind::kBattle:
    case EventKind::kSystemChangedHands:
    case EventKind::kRevoltBegan:
    case EventKind::kRevoltCrushed:
    case EventKind::kVoteLost:
    case EventKind::kRaided:
    case EventKind::kAllied:
    case EventKind::kBandDestroyed:
      return true;
    default:
      return false;
  }
}

}  // namespace

void Campaign::report(EventKind kind, SystemId at, PartyId who, PartyId other, std::string detail) {
  const Event event{kind, state_.day, at, who, other, std::move(detail)};
  events_.push_back(event);
  for (std::size_t i = 0; i < state_.parties.size(); ++i) {
    const PartyId reader{i};
    if (is_public(kind) || reader == who || reader == other) state_.mail.push_back({reader, event});
  }
}

void Campaign::record_history() {
  std::vector<SystemView> views(state_.systems.size());
  for (std::size_t i = 0; i < views.size(); ++i) {
    const SystemState& system = state_.systems[i];
    views[i].owner = system.owner;
    views[i].support = system.support;
    views[i].in_revolt = system.revolt_ends.has_value();
  }
  for (const Fleet& fleet : state_.fleets) {
    if (!fleet.in_port()) continue;
    // Bands hide in their lairs, and nobody there will talk about it.
    const Party& owner = content_.parties[fleet.owner.index];
    if (owner.kind == PartyKind::kBand && owner.capital == fleet.at) continue;
    SeenFleet seen{fleet.id, fleet.owner, {}};
    for (const CampaignShip& ship : fleet.ships)
      seen.ships.push_back({ship.name, ship.ship_class, seen_points(ship)});
    views[fleet.at.index].fleets.push_back(std::move(seen));
  }
  int slowest = 0;
  for (const auto& row : content_.days_between) slowest = std::max(slowest, std::ranges::max(row));
  for (std::size_t i = 0; i < views.size(); ++i) {
    std::vector<Sighting>& history = state_.history[i];
    if (history.empty() || !(history.back().view == views[i])) {
      if (!history.empty() && history.back().day == state_.day) history.pop_back();
      history.push_back({state_.day, std::move(views[i])});
    }
    // Forget what has long reached everyone.
    while (history.size() > 1 && history[1].day <= state_.day - slowest) {
      history.erase(history.begin());
    }
  }
}

void Campaign::spread_news() {
  for (std::size_t i = 0; i < state_.parties.size(); ++i) {
    // Nobody hears anything between systems, only when calling at one.
    const Seat here = seat({i});
    const bool passing = PartyId{i} == kPlayer && called_at_ && here.day > state_.day;
    if (here.day > state_.day && !passing) continue;
    const SystemId at = passing ? *called_at_ : here.at;
    for (std::size_t j = 0; j < state_.systems.size(); ++j) {
      Sighting& known = state_.parties[i].known[j];
      const int day = state_.day - content_.courier_days({j}, at);
      if (day < known.day) continue;  // Going away from a place does not make news of it older.
      known.day = day;
      for (const Sighting& past : state_.history[j]) {
        if (past.day <= day) known.view = past.view;
      }
    }
  }

  std::erase_if(state_.mail, [&](const Message& message) {
    if (!has_heard(message.reader, message.event.at, message.event.day)) return false;
    news_.push_back(message);
    return true;
  });

  for (Act& act : state_.acts) {
    std::erase_if(act.unaware, [&](PartyId party) {
      if (!has_heard(party, act.at, act.day)) return false;
      double& opinion = state_.parties[party.index].opinion;
      opinion =
          std::clamp(opinion + (party == act.victim ? act.amount : act.others), -100.0, 100.0);
      return true;
    });
  }
  std::erase_if(state_.acts, [](const Act& act) { return act.unaware.empty(); });
  std::erase_if(state_.disappearances, [&](const Disappearance& gone) {
    return has_heard(gone.owner, gone.at, gone.day);
  });
}

void Campaign::add_act(SystemId at, int day, PartyId victim, double amount) {
  add_act(at, day, victim, amount, content_.opinions.others_share * amount);
}

void Campaign::add_act(SystemId at, int day, PartyId victim, double amount, double others) {
  if (amount == 0.0 && others == 0.0) return;
  Act act{at, day, victim, amount, others, {}};
  for (std::size_t i = 0; i < state_.parties.size(); ++i) {
    if (!(PartyId{i} == kPlayer)) act.unaware.push_back({i});
  }
  state_.acts.push_back(std::move(act));
}

const Disappearance* Campaign::unheard_disappearance(PartyId owner, std::int64_t number) const {
  const auto found = std::ranges::find_if(state_.disappearances, [&](const Disappearance& gone) {
    return gone.number == number && gone.owner == owner && !has_heard(owner, gone.at, gone.day);
  });
  return found == state_.disappearances.end() ? nullptr : &*found;
}

Standing Campaign::standing(PartyId enemy) const {
  // Crews only hear what the great powers say about their admiral.
  double total = 0.0;
  int factions = 0;
  for (std::size_t i = 0; i < content_.parties.size(); ++i) {
    if (content_.parties[i].kind != PartyKind::kFaction) continue;
    total += state_.parties[i].opinion;
    ++factions;
  }
  return {state_.parties[enemy.index].opinion, factions > 0 ? total / factions : 0.0,
          content_.parties[enemy.index].humaneness};
}

}  // namespace sim::campaign
