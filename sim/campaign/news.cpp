// The part of Campaign that decides who knows what, and since when.
//
// Everything rests on one date per party and system: that of the latest news from there. What a
// party sees, which messages reach it and what it thinks of the player all follow from it, so that
// nothing can be known too early.

#include <algorithm>
#include <cmath>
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
    // Whoever catches a courier keeps quiet about it.
    const bool involved = reader == who || (reader == other && kind != EventKind::kCourierCaught);
    if (is_public(kind) || involved) state_.mail.push_back({reader, event});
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
  for (std::size_t i = 1; i < state_.parties.size(); ++i) {
    if (content_.parties[i].kind == PartyKind::kBand) continue;
    const PartyState& ruler = state_.parties[i];
    views[ruler.seat.index].attitudes.push_back({{i}, ruler.opinion, ruler.ally});
  }
  for (const Fleet& fleet : state_.fleets) {
    if (!fleet.in_port()) continue;
    // Bands hide in their lairs, and nobody there will talk about it.
    const Party& owner = content_.parties[fleet.owner.index];
    if (owner.kind == PartyKind::kBand && owner.capital == fleet.at) continue;
    views[fleet.at.index].fleets.push_back(see(fleet));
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

std::vector<SystemId> Campaign::courier_dangers(PartyId from, SystemId to) const {
  std::vector<SystemId> dangers;
  for (const SystemId stop : content_.path(seat(from).at, to)) {
    if (stop == to) break;
    const std::vector<SeenFleet>& fleets = known(from, stop).view.fleets;
    const bool watched = std::ranges::any_of(fleets, [&](const SeenFleet& fleet) {
      const bool able =
          std::ranges::any_of(fleet.ships, [](const SeenShip& ship) { return ship.points > 0.0; });
      return able && stops_couriers(fleet.owner, from);
    });
    if (watched) dangers.push_back(stop);
  }
  return dangers;
}

void Campaign::update_known(PartyId party) {
  // Nobody hears anything between systems, only when calling at one.
  const Seat here = seat(party);
  const bool passing = party == kPlayer && called_at_ && here.day > state_.day;
  if (here.day > state_.day && !passing) return;
  const SystemId at = passing ? *called_at_ : here.at;
  for (std::size_t j = 0; j < state_.systems.size(); ++j) {
    Sighting& known = state_.parties[party.index].known[j];
    const int day = state_.day - content_.courier_days({j}, at);
    if (day < known.day) continue;  // Going away from a place does not make news of it older.
    known.day = day;
    for (const Sighting& past : state_.history[j]) {
      if (past.day <= day) known.view = past.view;
    }
  }
}

SeenFleet Campaign::see(const Fleet& fleet) const {
  SeenFleet seen{fleet.id, fleet.owner, {}};
  for (const CampaignShip& ship : fleet.ships) {
    const double hull = 100.0 * ship.condition.hull / ship_class(ship).hull;
    seen.ships.push_back({ship.number, ship.name, ship.ship_class,
                          static_cast<int>(std::lround(hull)), ship.dock_until, seen_points(ship)});
  }
  return seen;
}

std::optional<Dispatch> Campaign::note(PartyId from, const Command& command) const {
  const auto* move = std::get_if<MoveFleet>(&command);
  if (!(from == kPlayer) || move == nullptr) return std::nullopt;
  Dispatch dispatch{move->fleet, move->to, state_.day, {}};
  for (const FleetReport& report : own_fleets()) {
    if (report.id == move->fleet) dispatch.ships = report.ships;
  }
  return dispatch;
}

void Campaign::remember(const std::optional<Dispatch>& note) {
  if (!note) return;
  std::erase_if(state_.dispatches, [&](const Dispatch& old) { return old.fleet == note->fleet; });
  state_.dispatches.push_back(*note);
}

std::vector<Campaign::FleetReport> Campaign::own_fleets() const {
  std::vector<FleetReport> reports;
  const auto entry = [&](FleetId id) -> FleetReport& {
    const auto found = std::ranges::find(reports, id, &FleetReport::id);
    if (found != reports.end()) return *found;
    FleetReport report;
    report.id = id;
    const auto sent = std::ranges::find(state_.dispatches, id, &Dispatch::fleet);
    if (sent != state_.dispatches.end()) report.sent = *sent;
    reports.push_back(std::move(report));
    return reports.back();
  };
  for (const Fleet& fleet : state_.fleets) {
    if (!(fleet.owner == kPlayer) || std::ranges::none_of(fleet.ships, &CampaignShip::flagship)) {
      continue;
    }
    FleetReport& report = entry(fleet.id);
    report.has_admiral = true;
    report.seen_day = state_.day;
    report.ships = see(fleet).ships;
    if (fleet.in_port()) {
      report.seen_at = fleet.at;
    } else {
      report.next = fleet.path.front();
      report.arrives_day = fleet.arrives_day;
    }
  }
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    const Sighting& sighting = known(kPlayer, {i});
    for (const SeenFleet& fleet : sighting.view.fleets) {
      if (!(fleet.owner == kPlayer)) continue;
      FleetReport& report = entry(fleet.id);
      if (report.has_admiral || (report.seen_at && report.seen_day >= sighting.day)) continue;
      report.seen_at = SystemId{i};
      report.seen_day = sighting.day;
      report.ships = fleet.ships;
    }
  }
  // Fleets on their way somewhere, as far as anyone has heard.
  for (const Dispatch& dispatch : state_.dispatches) {
    const Fleet* fleet = find_fleet(dispatch.fleet);
    const bool exists = fleet != nullptr && fleet->owner == kPlayer;
    if (exists || unheard_disappearance(kPlayer, dispatch.fleet.number) != nullptr) {
      FleetReport& report = entry(dispatch.fleet);
      if (report.ships.empty()) report.ships = dispatch.ships;
    }
  }
  return reports;
}

std::optional<Campaign::Mood> Campaign::known_mood(PartyId ruler) const {
  // Rulers can move, so the latest news from any seat of theirs counts.
  std::optional<Mood> latest;
  for (const Sighting& sighting : state_.parties[kPlayer.index].known) {
    if (latest && latest->day >= sighting.day) continue;
    const auto found = std::ranges::find(sighting.view.attitudes, ruler, &Attitude::ruler);
    if (found != sighting.view.attitudes.end()) {
      latest = Mood{found->opinion, found->ally, sighting.day};
    }
  }
  return latest;
}

void Campaign::spread_news() {
  for (std::size_t i = 0; i < state_.parties.size(); ++i) update_known({i});

  std::erase_if(state_.mail, [&](const Message& message) {
    if (!has_heard(message.reader, message.event.at, message.event.day)) return false;
    news_.push_back(message);
    if (message.reader == kPlayer) state_.log.push_back({state_.day, message.event});
    return true;
  });

  constexpr std::size_t kLongestLog = 400;
  if (state_.log.size() > kLongestLog) {
    state_.log.erase(state_.log.begin(),
                     state_.log.end() - static_cast<std::ptrdiff_t>(kLongestLog));
  }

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
