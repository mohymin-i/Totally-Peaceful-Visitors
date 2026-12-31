#include "sim/campaign/campaign.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "sim/fleet/condition.hpp"
#include "sim/fleet/points.hpp"

namespace sim::campaign {
namespace {

// How much of the machinery works, on average.
double machinery_left(const CampaignShip& ship, const ShipClass& ship_class) {
  double left = 0.0;
  int kinds = 0;
  for (const Gauge gauge : kMachinery) {
    if (ship_class.gauges[gauge] <= 0.0) continue;
    left += ship.condition.gauges[gauge] / ship_class.gauges[gauge];
    ++kinds;
  }
  return left / kinds;
}

template <typename Order>
constexpr bool concerns_prisoners =
    std::is_same_v<Order, ReleasePrisoners> || std::is_same_v<Order, PressPrisoners> ||
    std::is_same_v<Order, RansomPrisoners> || std::is_same_v<Order, BuyBackPrisoners> ||
    std::is_same_v<Order, BuyBackShip>;

// Handled where the sender is, or by letter from there.
template <typename Order>
constexpr bool needs_no_courier =
    concerns_prisoners<Order> || std::is_same_v<Order, LocateBand> ||
    std::is_same_v<Order, SignPeace> || std::is_same_v<Order, FightOn> ||
    requires(const Order& order) { order.party; };

}  // namespace

const char* describe(Result result) {
  switch (result) {
    case Result::kAccepted:
      return "accepted";
    case Result::kUnknownFleet:
      return "you have no such fleet";
    case Result::kUnknownShip:
      return "you have no such ship";
    case Result::kUnknownSystem:
      return "no such system";
    case Result::kUnknownParty:
      return "no such party";
    case Result::kInvalidValue:
      return "that value makes no sense";
    case Result::kAlreadyThere:
      return "it is already there";
    case Result::kInTransit:
      return "it is between systems";
    case Result::kInDock:
      return "a ship is in dock";
    case Result::kNotTogether:
      return "they are not in the same place";
    case Result::kUnfitToTravel:
      return "a ship is too badly damaged to travel";
    case Result::kNotYourSystem:
      return "you do not hold that system";
    case Result::kNothingToRepair:
      return "nothing needs repair";
    case Result::kCannotAfford:
      return "you cannot afford it";
    case Result::kNoShipyard:
      return "there is no shipyard";
    case Result::kCannotBeBuilt:
      return "nobody can build that anymore";
    case Result::kNameTaken:
      return "another ship has that name";
    case Result::kOnlyFlagship:
      return "it is already the flagship";
    case Result::kNoPrisoners:
      return "there are no such prisoners";
    case Result::kAlreadyOffered:
      return "an earlier offer has not been answered yet";
    case Result::kInBattle:
      return "the fleet has a battle to fight first";
    case Result::kNoTarget:
      return "that fleet is not there";
    case Result::kNobodyToFight:
      return "none of its ships can fight, so take the system instead";
    case Result::kDefended:
      return "a fleet still defends the system";
    case Result::kYourOwnSystem:
      return "you already hold that system";
    case Result::kRaidedLately:
      return "there is nothing left to take for now";
    case Result::kNotEnoughSupport:
      return "too few people there are ready to follow you";
    case Result::kAlreadyInRevolt:
      return "it has already risen up";
    case Result::kCannotRevolt:
      return "it has no foreign ruler to rise against";
    case Result::kNotIndependent:
      return "it is not independent";
    case Result::kPiratesRefuse:
      return "pirates only listen to money and guns";
    case Result::kAlreadyAllied:
      return "you are already allies";
    case Result::kNoFavorAsked:
      return "it has not asked for supplies";
    case Result::kAlreadyKnown:
      return "you already know";
    case Result::kNoPeaceOffered:
      return "nobody has offered peace";
    case Result::kStillHope:
      return "there is still hope";
  }
  return "";
}

Campaign::Campaign(Content content, Random random) : content_(std::move(content)) {
  state_.random = random.state();
  for (const StarSystem& system : content_.systems) {
    // Everything has long been settled when the story begins.
    SystemState state;
    state.owner = system.owner;
    state.joined_day = -content_.economy.settling_days;
    state.support = content_.parties[system.owner.index].support;
    state_.systems.push_back(state);
  }
  for (const Party& party : content_.parties) {
    PartyState state;
    state.purse = {party.materiel, party.manpower, 0.0};
    state.opinion = party.opinion;
    state.seat = party.capital;
    state.at_war = party.at_war;
    state.strikes_from_day = content_.story.first_day + 1;  // The first act sets the real day.
    // Spread out, so that not everybody asks or attacks at once.
    if (is_independent(party.kind)) {
      state.next_plan_day = static_cast<int>(draw(1.0, content_.favors.pause_days));
    } else if (party.kind == PartyKind::kBand) {
      state.next_plan_day = static_cast<int>(draw(0.5, 1.5) * content_.bands.rest_days);
    }
    state_.parties.push_back(state);
  }
  for (const StartFleet& start : content_.fleets) {
    Fleet& fleet = add_fleet(start.owner, start.at);
    for (const StartShip& ship : start.ships) {
      fleet.ships.push_back(new_ship(ship.ship_class, ship.name));
      fleet.ships.back().flagship = ship.flagship;
      if (ship.flagship) state_.parties[kPlayer.index].seat = start.at;
    }
  }
  // Every independent world has at least a small guard.
  for (std::size_t i = 0; i < content_.parties.size(); ++i) {
    if (is_independent(content_.parties[i].kind) &&
        std::ranges::find(state_.fleets, PartyId{i}, &Fleet::owner) == state_.fleets.end()) {
      add_militia({i}, content_.parties[i].capital);
    }
  }
  state_.story.next_day = content_.story.first_day;
  events_.clear();
  state_.mail.clear();
  // Nothing has changed for a long time, so old news is good news.
  state_.history.resize(state_.systems.size());
  record_history();
  for (std::size_t i = 0; i < state_.parties.size(); ++i) {
    for (std::size_t j = 0; j < state_.systems.size(); ++j) {
      Sighting sighting = state_.history[j].front();
      sighting.day = -content_.courier_days({j}, seat({i}).at);
      state_.parties[i].known.push_back(sighting);
    }
  }
}

Campaign::Campaign(Content content, State state)
    : content_(std::move(content)), state_(std::move(state)) {}

// --- Finding things ---

const Fleet* Campaign::find_fleet(FleetId id) const {
  const auto found = std::ranges::find(state_.fleets, id, &Fleet::id);
  return found == state_.fleets.end() ? nullptr : &*found;
}

const CampaignShip* Campaign::find_ship(ShipNumber number) const {
  for (const Fleet& fleet : state_.fleets) {
    const auto found = std::ranges::find(fleet.ships, number, &CampaignShip::number);
    if (found != fleet.ships.end()) return &*found;
  }
  return nullptr;
}

Fleet* Campaign::own_fleet(PartyId owner, FleetId id) {
  const auto found = std::ranges::find(state_.fleets, id, &Fleet::id);
  return found == state_.fleets.end() || !(found->owner == owner) ? nullptr : &*found;
}

const Fleet* Campaign::own_fleet_of(PartyId owner, ShipNumber number) const {
  for (const Fleet& fleet : state_.fleets) {
    if (!(fleet.owner == owner)) continue;
    if (std::ranges::find(fleet.ships, number, &CampaignShip::number) != fleet.ships.end()) {
      return &fleet;
    }
  }
  return nullptr;
}

const Fleet* Campaign::recipient(PartyId from, const Command& command) const {
  return std::visit(
      [&](const auto& order) -> const Fleet* {
        if constexpr (requires { order.ship; }) return own_fleet_of(from, order.ship);
        if constexpr (requires { order.fleet; }) {
          // A captured fleet keeps its number, but obeys nobody else's orders anymore.
          const Fleet* fleet = find_fleet(order.fleet);
          return fleet != nullptr && fleet->owner == from ? fleet : nullptr;
        }
        return nullptr;
      },
      command);
}

Fleet* Campaign::fleet_of(ShipNumber number) {
  for (Fleet& fleet : state_.fleets) {
    if (std::ranges::find(fleet.ships, number, &CampaignShip::number) != fleet.ships.end()) {
      return &fleet;
    }
  }
  return nullptr;
}

CampaignShip* Campaign::own_ship(PartyId owner, ShipNumber number) {
  Fleet* fleet = fleet_of(number);
  if (fleet == nullptr || !(fleet->owner == owner)) return nullptr;
  return &*std::ranges::find(fleet->ships, number, &CampaignShip::number);
}

bool Campaign::name_taken(const std::string& name) const {
  return std::ranges::any_of(state_.fleets,
                             [&](const Fleet& fleet) {
                               return std::ranges::find(fleet.ships, name, &CampaignShip::name) !=
                                      fleet.ships.end();
                             }) ||
         std::ranges::find(state_.constructions, name, &Construction::name) !=
             state_.constructions.end();
}

bool Campaign::fit(const CampaignShip& ship) const {
  const ShipClass& type = ship_class(ship);
  if (ship.condition.hull < content_.repairs.smallest_hull * type.hull) return false;
  if (ship.condition.gauges[Gauge::kCrew] <= 0.0) return false;
  return std::ranges::all_of(kMachinery, [&](Gauge gauge) {
    return ship.condition.gauges[gauge] >=
           restart_share(gauge, content_.battle_rules) * type.gauges[gauge];
  });
}

Campaign::Seat Campaign::seat(PartyId party) const {
  if (party == kPlayer) {
    for (const Fleet& fleet : state_.fleets) {
      if (!(fleet.owner == kPlayer) || std::ranges::none_of(fleet.ships, &CampaignShip::flagship)) {
        continue;
      }
      if (fleet.in_port()) return {fleet.at, state_.day};
      return {fleet.path.front(), fleet.arrives_day};
    }
  }
  return {state_.parties[party.index].seat, state_.day};
}

Outcome Campaign::outcome() const {
  if (state_.story.phase == StoryPhase::kPeace) return Outcome::kWon;
  const bool has_flagship = std::ranges::any_of(state_.fleets, [](const Fleet& fleet) {
    return fleet.owner == kPlayer && std::ranges::any_of(fleet.ships, &CampaignShip::flagship);
  });
  const bool has_system = std::ranges::any_of(
      state_.systems, [](const SystemState& system) { return system.owner == kPlayer; });
  return has_flagship || has_system ? Outcome::kOngoing : Outcome::kLost;
}

// --- Orders ---

Result Campaign::submit(PartyId from, const Command& command) {
  if (from.index >= state_.parties.size()) return Result::kUnknownParty;
  const Result result = check(from, command);
  if (result != Result::kAccepted) return result;
  const std::optional<Dispatch> noted = note(from, command);

  // Where the order has to go, and when it can be carried out there at the earliest.
  bool aboard = false;  // Whether it goes to the fleet that the admiral is with.
  const auto [target, ready_day] = std::visit(
      [&](const auto& order) -> std::pair<SystemId, int> {
        using Order = std::decay_t<decltype(order)>;
        if constexpr (std::is_same_v<Order, BuildShip>) return {order.at, state_.day};
        if constexpr (requires { order.system; }) return {order.system, state_.day};
        if constexpr (needs_no_courier<Order>) return {seat(from).at, state_.day};
        const Fleet* fleet = recipient(from, command);
        if (fleet == nullptr) {  // It is gone, but the news has not arrived yet.
          std::int64_t number = 0;
          if constexpr (requires { order.ship; }) number = order.ship.number;
          if constexpr (requires { order.fleet; }) number = order.fleet.number;
          return {unheard_disappearance(from, number)->at, state_.day};
        }
        aboard = from == kPlayer && std::ranges::any_of(fleet->ships, &CampaignShip::flagship);
        if (aboard) return {seat(from).at, seat(from).day};
        // Messages for a fleet on its way wait where it is going.
        if (fleet->in_port()) return {fleet->at, state_.day};
        int arrives = fleet->arrives_day;
        for (std::size_t i = 1; i < fleet->path.size(); ++i) {
          arrives += content_.route(fleet->path[i - 1], fleet->path[i]).days;
        }
        return {fleet->path.back(), arrives};
      },
      command);
  const Seat here = seat(from);
  const bool by_letter = std::visit(
      [](const auto& order) { return needs_no_courier<std::decay_t<decltype(order)>>; }, command);
  const int sent = here.day + content_.courier_days(here.at, target);
  // Prisoners are kept where their holder is, even between systems.
  if (sent <= state_.day || by_letter) {
    const Result done = execute(from, command);
    record_history();
    // Whoever gives an order in person sees it carried out.
    update_known(from);
    if (done == Result::kAccepted) remember(noted);
    return done;
  }
  // The admiral can change the course of their own fleet at once, for when it gets there.
  if (aboard && std::holds_alternative<MoveFleet>(command)) {
    const Result done = execute(from, command);
    if (done == Result::kAccepted) remember(noted);
    return done;
  }
  remember(noted);
  state_.couriers.push_back(
      {from, command, target, std::max(sent, ready_day), here.at, here.day, false});
  return Result::kAccepted;
}

Result Campaign::check(PartyId from, const Command& command) const {
  const auto known_system = [&](SystemId id) { return id.index < content_.systems.size(); };
  return std::visit(
      [&](const auto& order) {
        using Order = std::decay_t<decltype(order)>;
        if constexpr (requires { order.fleet; }) {
          if constexpr (std::is_same_v<Order, MoveFleet>) {
            if (!known_system(order.to)) return Result::kUnknownSystem;
          }
          const Fleet* fleet = find_fleet(order.fleet);
          if ((fleet == nullptr || !(fleet->owner == from)) &&
              unheard_disappearance(from, order.fleet.number) == nullptr) {
            return Result::kUnknownFleet;
          }
          if (fleet != nullptr && in_battle(order.fleet)) return Result::kInBattle;
        } else if constexpr (std::is_same_v<Order, SendAid> || std::is_same_v<Order, CallRevolt>) {
          if (!known_system(order.system)) return Result::kUnknownSystem;
          if (!(from == kPlayer)) return Result::kInvalidValue;
          if constexpr (std::is_same_v<Order, SendAid>) {
            if (!(order.materiel > 0.0) || !std::isfinite(order.materiel)) {
              return Result::kInvalidValue;
            }
          }
        } else if constexpr (requires { order.party; }) {
          if (order.party.index >= state_.parties.size()) return Result::kUnknownParty;
          if (!(from == kPlayer)) return Result::kInvalidValue;
          // Going by what the player knows, so that a refusal gives nothing away.
          const Party& party = content_.parties[order.party.index];
          if (!is_independent(party.kind) ||
              !(known(from, party.capital).view.owner == order.party)) {
            return Result::kNotIndependent;
          }
          const bool deals =
              std::is_same_v<Order, OfferPurchase> || std::is_same_v<Order, GrantFavor>;
          if (party.kind == PartyKind::kPirates && !deals) return Result::kPiratesRefuse;
        } else if constexpr (std::is_same_v<Order, SignPeace> || std::is_same_v<Order, FightOn>) {
          // Whether it is time for that is checked when it is carried out.
        } else if constexpr (std::is_same_v<Order, LocateBand>) {
          if (order.band.index >= state_.parties.size()) return Result::kUnknownParty;
          if (!(from == kPlayer) || content_.parties[order.band.index].kind != PartyKind::kBand) {
            return Result::kInvalidValue;
          }
        } else if constexpr (std::is_same_v<Order, BuildShip>) {
          if (!known_system(order.at)) return Result::kUnknownSystem;
          if (order.ship_class >= content_.ship_classes.size() || order.name.empty()) {
            return Result::kInvalidValue;
          }
          if (!content_.economy.classes[order.ship_class].price) return Result::kCannotBeBuilt;
        } else if constexpr (std::is_same_v<Order, CedeSystem>) {
          if (!known_system(order.system)) return Result::kUnknownSystem;
          if (order.to.index >= state_.parties.size()) return Result::kUnknownParty;
          if (order.to == from) return Result::kInvalidValue;
        } else if constexpr (std::is_same_v<Order, BuyBackPrisoners>) {
          if (order.holder.index >= state_.parties.size()) return Result::kUnknownParty;
          // The player decides such things in person, so nobody can ask it of them by letter.
          if (order.holder == from || order.holder == kPlayer) return Result::kInvalidValue;
        } else if constexpr (std::is_same_v<Order, BuyBackShip>) {
          const LostShip* ship = find_lost_ship(from, order.lost);
          if (ship == nullptr || !has_heard(from, ship->at, ship->day)) {
            return Result::kUnknownShip;
          }
          if (ship->taken_by == kPlayer) return Result::kInvalidValue;
        } else if constexpr (concerns_prisoners<Order>) {
          if (order.people_of.index >= state_.parties.size()) return Result::kUnknownParty;
          if (std::is_same_v<Order, RansomPrisoners> && order.people_of == kPlayer) {
            return Result::kInvalidValue;
          }
        } else {
          const Fleet* fleet = own_fleet_of(from, order.ship);
          if (fleet == nullptr && unheard_disappearance(from, order.ship.number) == nullptr) {
            return Result::kUnknownShip;
          }
          if (fleet != nullptr && in_battle(fleet->id)) return Result::kInBattle;
          if constexpr (std::is_same_v<Order, RepairShip>) {
            if (!(order.share > 0.0 && order.share <= 1.0)) return Result::kInvalidValue;
          }
          if constexpr (std::is_same_v<Order, NameFlagship>) {
            if (!(from == kPlayer)) return Result::kInvalidValue;
          }
        }
        return Result::kAccepted;
      },
      command);
}

Result Campaign::execute(PartyId from, const Command& command) {
  // Time has passed since the order was given, so nothing about it is certain anymore.
  const Result result = check(from, command);
  if (result != Result::kAccepted) return result;
  // An order for something that is gone was only accepted to keep up appearances.
  const bool for_fleet = std::visit(
      [](const auto& order) { return requires { order.ship; } || requires { order.fleet; }; },
      command);
  if (for_fleet && recipient(from, command) == nullptr) {
    const bool whole_fleet =
        std::visit([](const auto& order) { return requires { order.fleet; }; }, command);
    return whole_fleet ? Result::kUnknownFleet : Result::kUnknownShip;
  }
  return std::visit([&](const auto& order) { return apply(from, order); }, command);
}

Result Campaign::apply(PartyId from, const MoveFleet& command) {
  Fleet& fleet = *own_fleet(from, command.fleet);
  if (!fleet.in_port()) {
    // Finishes the present leg first, because nobody turns around in the middle.
    const SystemId next = fleet.path.front();
    fleet.path = content_.path(next, command.to);
    fleet.path.insert(fleet.path.begin(), next);
    return Result::kAccepted;
  }
  if (fleet.at == command.to) return Result::kAlreadyThere;
  for (const CampaignShip& ship : fleet.ships) {
    if (ship.dock_until > state_.day) return Result::kInDock;
    if (!fit(ship)) return Result::kUnfitToTravel;
  }
  fleet.path = content_.path(fleet.at, command.to);
  depart(fleet);
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const TransferShip& command) {
  Fleet* source = fleet_of(command.ship);
  if (!source->in_port()) return Result::kInTransit;
  if (command.to) {
    const Fleet* target = own_fleet(from, *command.to);
    if (target == nullptr) return Result::kUnknownFleet;
    if (target == source) return Result::kAlreadyThere;
    if (!target->in_port()) return Result::kInTransit;
    if (!(target->at == source->at)) return Result::kNotTogether;
  } else if (source->ships.size() == 1) {
    return Result::kAlreadyThere;
  }
  const auto found = std::ranges::find(source->ships, command.ship, &CampaignShip::number);
  CampaignShip ship = std::move(*found);
  const SystemId at = source->at;
  source->ships.erase(found);
  // Forming a fleet may move the others in memory, so look the target up again.
  Fleet& target = command.to ? *own_fleet(from, *command.to) : add_fleet(from, at);
  target.ships.push_back(std::move(ship));
  remove_empty_fleets();
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const RepairShip& command) {
  const Fleet& fleet = *fleet_of(command.ship);
  CampaignShip& ship = *own_ship(from, command.ship);
  if (!fleet.in_port()) return Result::kInTransit;
  if (!has_dock(from, fleet.at)) return Result::kNotYourSystem;
  if (ship.dock_until > state_.day) return Result::kInDock;
  const RepairEstimate cost = estimate_repairs(ship, command.share);
  if (cost.days == 0) return Result::kNothingToRepair;
  Purse& purse = state_.parties[from.index].purse;
  if (purse.materiel < cost.materiel || purse.manpower < cost.manpower) {
    return Result::kCannotAfford;
  }
  purse.materiel -= cost.materiel;
  purse.manpower -= cost.manpower;
  ship.dock_until = state_.day + cost.days;
  ship.repaired_share = command.share;
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const ScrapShip& command) {
  Fleet& fleet = *fleet_of(command.ship);
  const auto ship = std::ranges::find(fleet.ships, command.ship, &CampaignShip::number);
  if (!fleet.in_port()) return Result::kInTransit;
  if (!has_dock(from, fleet.at)) return Result::kNotYourSystem;
  if (ship->dock_until > state_.day) return Result::kInDock;
  if (ship->flagship) return Result::kOnlyFlagship;
  const ShipClass& type = ship_class(*ship);
  Purse& purse = state_.parties[from.index].purse;
  purse.materiel += content_.aftermath.salvage * full_points(type, content_.battle_rules.points) *
                    ship->condition.hull / type.hull;
  constexpr double kPeoplePerManpower = 1000.0;
  // Not its defenders, or building ships just to break them up would make people out of nothing.
  purse.manpower += type.crew * ship->condition.gauges[Gauge::kCrew] / type.gauges[Gauge::kCrew] /
                    kPeoplePerManpower;
  std::erase_if(state_.lost_ships,
                [&](const LostShip& lost) { return lost.number == command.ship; });
  fleet.ships.erase(ship);
  remove_empty_fleets();
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const BuildShip& command) {
  if (!(state_.systems[command.at.index].owner == from)) return Result::kNotYourSystem;
  if (!content_.systems[command.at.index].shipyard) return Result::kNoShipyard;
  if (name_taken(command.name)) return Result::kNameTaken;
  const ShipPrice& price = *content_.economy.classes[command.ship_class].price;
  Purse& purse = state_.parties[from.index].purse;
  if (purse.materiel < price.materiel || purse.manpower < price.manpower) {
    return Result::kCannotAfford;
  }
  purse.materiel -= price.materiel;
  purse.manpower -= price.manpower;
  state_.constructions.push_back(
      {command.at, from, command.ship_class, command.name, state_.day + price.days});
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const NameFlagship& command) {
  const Fleet& fleet = *fleet_of(command.ship);
  const Seat here = seat(from);
  if (!fleet.in_port()) return Result::kInTransit;
  if (here.day > state_.day || !(here.at == fleet.at)) return Result::kNotTogether;
  CampaignShip& chosen = *own_ship(from, command.ship);
  if (chosen.flagship) return Result::kOnlyFlagship;
  for (Fleet& other : state_.fleets) {
    for (CampaignShip& ship : other.ships) ship.flagship = false;
  }
  chosen.flagship = true;
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const CedeSystem& command) {
  if (!(state_.systems[command.system.index].owner == from)) return Result::kNotYourSystem;
  change_owner(command.system, command.to);
  return Result::kAccepted;
}

// --- Time ---

bool Campaign::step() {
  drop_stale_encounters();
  if (waiting_battle()) return false;
  events_.clear();
  news_.clear();
  called_at_.reset();
  ++state_.day;
  move_fleets();
  watch_couriers();
  deliver_orders();
  run_story();
  run_powers();
  run_bands();
  send_guards_home();
  answer_offers();
  settle_revolts_and_votes();
  spread_rumors();
  ask_for_favors();
  finish_work();
  pay_everyone();
  raise_militia();
  record_history();
  spread_news();
  drop_stale_encounters();
  return true;
}

double Campaign::draw(double low, double high) {
  Random random(state_.random);
  const double value = random.uniform(low, high);
  state_.random = random.state();
  return value;
}

void Campaign::depart(Fleet& fleet) {
  const double weather = draw(1.0, content_.worst_weather);
  // Rounded up, so that no fleet is faster than the news of it.
  const int days = content_.route(fleet.at, fleet.path.front()).days;
  fleet.arrives_day = state_.day + static_cast<int>(std::ceil(days * weather));
}

void Campaign::move_fleets() {
  for (Fleet& fleet : state_.fleets) {
    if (fleet.in_port() || fleet.arrives_day > state_.day) continue;
    fleet.at = fleet.path.front();
    fleet.path.erase(fleet.path.begin());
    if (std::ranges::any_of(fleet.ships, &CampaignShip::flagship)) {
      state_.parties[fleet.owner.index].seat = fleet.at;
      called_at_ = fleet.at;
    }
    if (fleet.in_port()) {
      report(EventKind::kFleetArrived, fleet.at, fleet.owner, fleet.owner);
    } else {
      depart(fleet);
    }
  }
}

bool Campaign::stops_couriers(PartyId watcher, PartyId sender) const {
  if (watcher == sender) return false;
  if (content_.parties[watcher.index].kind == PartyKind::kBand) return is_prey(watcher, sender);
  if (watcher == kPlayer) return state_.parties[sender.index].at_war;
  return hostile(watcher, sender);
}

void Campaign::watch_couriers() {
  for (Courier& courier : state_.couriers) {
    if (courier.caught) continue;
    for (const SystemId stop : content_.path(courier.sent_from, courier.to)) {
      if (stop == courier.to) break;  // There it is among friends, or finds nobody anyway.
      if (courier.sent_day + content_.courier_days(courier.sent_from, stop) != state_.day) continue;
      const auto watcher = std::ranges::find_if(state_.fleets, [&](const Fleet& fleet) {
        const Party& owner = content_.parties[fleet.owner.index];
        const bool hiding = owner.kind == PartyKind::kBand && owner.capital == stop;
        // The squadrons of the story only care about the player.
        const bool cares = !is_story_force(fleet.id) || courier.from == kPlayer;
        return fleet.in_port() && fleet.at == stop && !hiding && cares &&
               stops_couriers(fleet.owner, courier.from) && !battle_fleet(fleet.id).empty();
      });
      if (watcher == state_.fleets.end() || draw(0.0, 1.0) >= content_.couriers_caught) continue;
      courier.caught = true;
      const auto* move = std::get_if<MoveFleet>(&courier.command);
      report(EventKind::kCourierCaught, stop, watcher->owner, courier.from,
             move == nullptr ? "" : content_.systems[move->to.index].name);
      break;
    }
  }
}

void Campaign::deliver_orders() {
  // Taken out first, because carrying one out must not disturb the list.
  std::vector<Courier> due;
  std::erase_if(state_.couriers, [&](const Courier& courier) {
    if (courier.arrives_day > state_.day) return false;
    due.push_back(courier);
    return true;
  });
  for (Courier& courier : due) {
    if (courier.caught) {
      report(EventKind::kOrderLost, courier.to, courier.from, courier.from);
      continue;
    }
    // Weather can delay a fleet that the courier meant to meet.
    const Fleet* fleet = recipient(courier.from, courier.command);
    if (fleet != nullptr && !fleet->in_port()) {
      courier.arrives_day = state_.day + 1;
      state_.couriers.push_back(courier);
      continue;
    }
    const Result result = execute(courier.from, courier.command);
    if (result == Result::kAccepted) continue;
    report(EventKind::kOrderFailed, courier.to, courier.from, courier.from, describe(result));
  }
}

void Campaign::finish_work() {
  for (Fleet& fleet : state_.fleets) {
    for (CampaignShip& ship : fleet.ships) {
      if (ship.repaired_share <= 0.0 || ship.dock_until > state_.day) continue;
      const ShipCondition full = new_condition(ship_class(ship));
      ShipCondition& now = ship.condition;
      const auto mend = [&](double value, double most) {
        // Exact at the end, so that a repaired ship is as good as new.
        return ship.repaired_share >= 1.0 ? most : value + (most - value) * ship.repaired_share;
      };
      now.hull = mend(now.hull, full.hull);
      for (const Gauge gauge : kGauges) {
        now.gauges[gauge] = mend(now.gauges[gauge], full.gauges[gauge]);
      }
      now.population = mend(now.population, full.population);
      now.fighters = mend(now.fighters, full.fighters);
      now.boarding_craft = static_cast<int>(std::lround(
          mend(static_cast<double>(now.boarding_craft), static_cast<double>(full.boarding_craft))));
      ship.repaired_share = 0.0;
      report(EventKind::kShipRepaired, fleet.at, fleet.owner, fleet.owner, ship.name);
    }
  }
  std::vector<Construction> ready;
  std::erase_if(state_.constructions, [&](const Construction& work) {
    // Whoever takes a shipyard finds the unfinished ship burned.
    if (!(state_.systems[work.at.index].owner == work.owner)) return true;
    if (work.ready_day > state_.day) return false;
    ready.push_back(work);
    return true;
  });
  for (const Construction& work : ready) {
    station(work.owner, work.at, new_ship(work.ship_class, work.name));
    report(EventKind::kShipBuilt, work.at, work.owner, work.owner, work.name);
  }
}

double Campaign::monthly_materiel(PartyId party) const {
  const EconomyRules& rules = content_.economy;
  double income = 0.0;
  double systems = 0.0;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    if (!(state_.systems[i].owner == party)) continue;
    systems += 1.0;
    if (state_.systems[i].revolt_ends) continue;  // Nobody pays taxes in a revolt.
    if (state_.day - state_.systems[i].joined_day >= rules.settling_days) {
      income += content_.systems[i].materiel;
    }
  }
  income -= rules.administration * systems * (systems - 1.0);
  double upkeep = 0.0;
  for (const Fleet& fleet : state_.fleets) {
    // Squadrons from outside the arm are paid from there.
    if (!(fleet.owner == party) || is_story_force(fleet.id)) continue;
    for (const CampaignShip& ship : fleet.ships) upkeep += rules.classes[ship.ship_class].upkeep;
  }
  return std::max(income, rules.minimum_materiel) - upkeep;
}

double Campaign::monthly_manpower(PartyId party) const {
  double income = 0.0;
  for (std::size_t i = 0; i < state_.systems.size(); ++i) {
    const SystemState& system = state_.systems[i];
    if (system.owner == party && !system.revolt_ends &&
        state_.day - system.joined_day >= content_.economy.settling_days) {
      income += content_.systems[i].manpower;
    }
  }
  return std::max(income, content_.economy.minimum_manpower);
}

void Campaign::pay_everyone() {
  for (std::size_t i = 0; i < state_.parties.size(); ++i) {
    PartyState& party = state_.parties[i];
    const double month = content_.economy.days_per_month;
    party.purse.manpower += monthly_manpower({i}) / month;
    const double gain = monthly_materiel({i}) / month;
    const bool full = content_.parties[i].kind == PartyKind::kFaction &&
                      party.purse.materiel >= content_.powers.largest_store;
    if (gain < 0.0 || !full) party.purse.materiel += gain;
    if (party.purse.materiel >= 0.0) {
      party.unpaid_days = 0;
      continue;
    }
    party.purse.materiel = 0.0;
    if (party.unpaid_days == 0) {
      report(EventKind::kCrewsUnpaid, seat({i}).at, {i}, {i});
    }
    party.unpaid_days = std::min(party.unpaid_days + 1, content_.economy.unpaid_days);
  }
}

void Campaign::raise_militia() {
  for (std::size_t i = 0; i < state_.parties.size(); ++i) {
    const PartyId id{i};
    PartyState& party = state_.parties[i];
    const auto home = std::ranges::find(state_.systems, id, &SystemState::owner);
    const bool has_ships =
        std::ranges::find(state_.fleets, id, &Fleet::owner) != state_.fleets.end() ||
        std::ranges::find(state_.constructions, id, &Construction::owner) !=
            state_.constructions.end();
    if (has_ships || home == state_.systems.end()) {
      party.days_without_ships = 0;
      continue;
    }
    if (++party.days_without_ships < content_.economy.militia_days) continue;
    party.days_without_ships = 0;
    const SystemId at = state_.systems[party.seat.index].owner == id
                            ? party.seat
                            : SystemId{static_cast<std::size_t>(home - state_.systems.begin())};
    add_militia(id, at);
  }
}

void Campaign::add_militia(PartyId party, SystemId at) {
  std::string name;
  for (int number = 1; name.empty() || name_taken(name); ++number) {
    name = content_.systems[at.index].name + " Militia " + std::to_string(number);
  }
  station(party, at, new_ship(content_.economy.militia_class, name));
  report(EventKind::kMilitiaRaised, at, party, party, name);
}

// --- Changing the world ---

Fleet& Campaign::add_fleet(PartyId owner, SystemId at) {
  Fleet fleet;
  fleet.id = {state_.next_number++};
  fleet.owner = owner;
  fleet.at = at;
  state_.fleets.push_back(fleet);
  return state_.fleets.back();
}

void Campaign::station(PartyId owner, SystemId at, CampaignShip ship) {
  const auto found = std::ranges::find_if(state_.fleets, [&](const Fleet& fleet) {
    return fleet.owner == owner && fleet.in_port() && fleet.at == at && !is_story_force(fleet.id);
  });
  Fleet& fleet = found == state_.fleets.end() ? add_fleet(owner, at) : *found;
  fleet.ships.push_back(std::move(ship));
}

CampaignShip Campaign::new_ship(std::size_t ship_class, const std::string& name) {
  CampaignShip ship;
  ship.number = {state_.next_number++};
  ship.name = name;
  ship.ship_class = ship_class;
  ship.condition = new_condition(content_.ship_classes[ship_class]);
  return ship;
}

void Campaign::remove_empty_fleets() {
  std::erase_if(state_.fleets, [&](const Fleet& fleet) {
    if (!fleet.ships.empty()) return false;
    state_.disappearances.push_back({fleet.id.number, fleet.owner, fleet.at, state_.day});
    return true;
  });
}

void Campaign::change_owner(SystemId system, PartyId owner, std::string how) {
  SystemState& state = state_.systems[system.index];
  const PartyId before = state.owner;
  state.owner = owner;
  state.joined_day = state_.day;
  state.revolt_ends.reset();
  state.vote_day.reset();
  report(EventKind::kSystemChangedHands, system, owner, before, std::move(how));
  // Whoever loses their seat gives orders from another system, if one is left.
  if (state_.parties[before.index].seat == system) {
    const auto other = std::ranges::find(state_.systems, before, &SystemState::owner);
    if (other != state_.systems.end()) {
      state_.parties[before.index].seat = {
          static_cast<std::size_t>(other - state_.systems.begin())};
    }
  }
}

RepairEstimate Campaign::estimate_repairs(const CampaignShip& ship, double share) const {
  const ShipClass& type = ship_class(ship);
  const ShipCondition& now = ship.condition;
  const RepairRules& rules = content_.repairs;
  const double damage = rules.hull_weight * (1.0 - now.hull / type.hull) +
                        (1.0 - rules.hull_weight) * (1.0 - machinery_left(ship, type));
  const PointsRules& points = content_.battle_rules.points;
  // Fighters and craft are replaced, so they cost what they are worth.
  const double equipment = points.fighter * std::max(0.0, type.fighters - now.fighters) +
                           points.boarding_craft * (type.boarding_craft - now.boarding_craft);
  const auto people_missing = [&](Gauge gauge, double total) {
    return total * (1.0 - now.gauges[gauge] / type.gauges[gauge]);
  };
  constexpr double kPeoplePerManpower = 1000.0;
  const double people = (people_missing(Gauge::kCrew, type.crew) +
                         people_missing(Gauge::kDefenders, type.defenders)) /
                        kPeoplePerManpower;
  RepairEstimate estimate;
  estimate.materiel = share * (rules.cost_share * damage * full_points(type, points) + equipment);
  estimate.manpower = share * people;
  const bool needed = damage > 1e-9 || equipment > 1e-9 || people > 1e-9;
  estimate.days =
      needed ? std::max(1, static_cast<int>(std::ceil(share * damage * rules.days))) : 0;
  return estimate;
}

}  // namespace sim::campaign
