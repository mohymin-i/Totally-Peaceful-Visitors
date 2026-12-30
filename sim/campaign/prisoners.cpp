// The part of Campaign about people and ships in the wrong hands, and how to get them back.

#include <algorithm>
#include <utility>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/points.hpp"

namespace sim::campaign {
namespace {

constexpr double kThousand = 1000.0;

}  // namespace

double Campaign::gives_back(PartyId holder, PartyId to) const {
  // The best and worst opinions of the player move it halfway across its range, as in battle.
  const double opinion = to == kPlayer ? state_.parties[holder.index].opinion : 0.0;
  return std::clamp(content_.parties[holder.index].gives_back + opinion / 200.0, 0.0, 1.0);
}

double Campaign::custody(PartyId captor, PartyId of) const {
  if (captor == kPlayer) return content_.parties[captor.index].humaneness.custody;
  const double opinion = of == kPlayer ? state_.parties[captor.index].opinion : 0.0;
  return std::clamp(content_.parties[captor.index].humaneness.custody + opinion / 200.0, 0.0, 1.0);
}

const LostShip* Campaign::find_lost_ship(PartyId lost_by, ShipNumber number) const {
  const auto found = std::ranges::find_if(state_.lost_ships, [&](const LostShip& ship) {
    return ship.number == number && ship.lost_by == lost_by;
  });
  return found == state_.lost_ships.end() ? nullptr : &*found;
}

double Campaign::ship_price(const LostShip& ship) const {
  const PrisonerRules& rules = content_.prisoners;
  return rules.ship_price_share *
         full_points(content_.ship_classes[ship.ship_class], content_.battle_rules.points) *
         (rules.price_without_return - gives_back(ship.taken_by, ship.lost_by));
}

double Campaign::prisoner_price(PartyId holder, PartyId people_of) const {
  const PrisonerRules& rules = content_.prisoners;
  return rules.ransom_per_thousand * prisoners_held(holder, people_of) / kThousand *
         (rules.price_without_return - gives_back(holder, people_of));
}

double Campaign::prisoners_held(PartyId holder, PartyId people_of) const {
  for (const Prisoners& group : state_.prisoners) {
    if (group.holder == holder && group.people_of == people_of) return group.people;
  }
  return 0.0;
}

void Campaign::add_prisoners(const Prisoners& taken) {
  if (taken.people < 1.0) return;
  for (Prisoners& group : state_.prisoners) {
    if (!(group.holder == taken.holder && group.people_of == taken.people_of)) continue;
    const double people = group.people + taken.people;
    group = taken;
    group.people = people;
    return;
  }
  state_.prisoners.push_back(taken);
}

double Campaign::take_prisoners(PartyId holder, PartyId people_of) {
  const double people = prisoners_held(holder, people_of);
  std::erase_if(state_.prisoners, [&](const Prisoners& group) {
    return group.holder == holder && group.people_of == people_of;
  });
  return people;
}

Result Campaign::apply(PartyId from, const ReleasePrisoners& command) {
  const double thousands = take_prisoners(from, command.people_of) / kThousand;
  if (thousands <= 0.0) return Result::kNoPrisoners;
  state_.parties[command.people_of.index].purse.manpower += thousands;
  const Seat here = seat(from);
  report(EventKind::kPrisonersReturned, here.at, command.people_of, from);
  if (from == kPlayer) {
    const OpinionRules& rules = content_.opinions;
    add_act(here.at, here.day, command.people_of,
            std::min(rules.largest_change, thousands * rules.release_per_thousand));
  }
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const PressPrisoners& command) {
  const double thousands = take_prisoners(from, command.people_of) / kThousand;
  if (thousands <= 0.0) return Result::kNoPrisoners;
  state_.parties[from.index].purse.manpower +=
      thousands * content_.prisoners.press_manpower_per_thousand;
  if (from == kPlayer) {
    const Seat here = seat(from);
    const OpinionRules& rules = content_.opinions;
    add_act(here.at, here.day, command.people_of,
            std::max(-rules.largest_change, thousands * rules.press_per_thousand));
  }
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const RansomPrisoners& command) {
  const double price = prisoner_price(from, command.people_of);
  const double people = take_prisoners(from, command.people_of);
  if (people <= 0.0) return Result::kNoPrisoners;
  send_offer({OfferKind::kRansom, from, command.people_of, price, people, {}});
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const BuyBackPrisoners& command) {
  const auto waiting = [&](const Offer& offer) {
    return offer.kind == OfferKind::kBuyPrisoners && offer.from == from &&
           offer.to == command.holder;
  };
  if (std::ranges::any_of(state_.offers, waiting)) return Result::kAlreadyOffered;
  const auto held = std::ranges::find_if(state_.prisoners, [&](const Prisoners& group) {
    return group.holder == command.holder && group.people_of == from;
  });
  if (held == state_.prisoners.end() || !has_heard(from, held->at, held->day)) {
    return Result::kNoPrisoners;
  }
  const double price = prisoner_price(command.holder, from);
  Purse& purse = state_.parties[from.index].purse;
  if (purse.materiel < price) return Result::kCannotAfford;
  purse.materiel -= price;
  send_offer({OfferKind::kBuyPrisoners, from, command.holder, price, 0.0, {}});
  return Result::kAccepted;
}

Result Campaign::apply(PartyId from, const BuyBackShip& command) {
  const LostShip& ship = *find_lost_ship(from, command.lost);
  const auto waiting = [&](const Offer& offer) {
    return offer.kind == OfferKind::kBuyShip && offer.from == from && offer.ship == command.lost;
  };
  if (std::ranges::any_of(state_.offers, waiting)) return Result::kAlreadyOffered;
  const double price = ship_price(ship);
  Purse& purse = state_.parties[from.index].purse;
  if (purse.materiel < price) return Result::kCannotAfford;
  purse.materiel -= price;
  send_offer({OfferKind::kBuyShip, from, ship.taken_by, price, 0.0, command.lost});
  return Result::kAccepted;
}

void Campaign::send_offer(Offer offer) {
  const PartyId sender = offer.answered ? offer.to : offer.from;
  const PartyId reader = offer.answered ? offer.from : offer.to;
  const Seat from = seat(sender);
  const Seat to = seat(reader);
  offer.arrives_day = std::max(from.day + content_.courier_days(from.at, to.at), to.day);
  state_.offers.push_back(offer);
}

bool Campaign::answer(const Offer& offer) {
  if (offer.kind >= OfferKind::kAlliance) return answer_proposal(offer);
  Purse& purse = state_.parties[offer.to.index].purse;
  if (offer.kind == OfferKind::kRansom) {
    if (purse.materiel < offer.price) return false;
    purse.materiel -= offer.price;
    purse.manpower += offer.people / kThousand;
    return true;
  }
  if (gives_back(offer.to, offer.from) < content_.prisoners.smallest_return) return false;
  if (offer.kind == OfferKind::kBuyPrisoners) {
    const double people = take_prisoners(offer.to, offer.from);
    if (people <= 0.0) return false;
    state_.parties[offer.from.index].purse.manpower += people / kThousand;
    purse.materiel += offer.price;
    return true;
  }
  // It may have been lost again, or be somewhere between systems.
  Fleet* fleet = fleet_of(offer.ship);
  if (fleet == nullptr || !(fleet->owner == offer.to) || !fleet->in_port()) return false;
  const SystemId at = fleet->at;
  const auto found = std::ranges::find(fleet->ships, offer.ship, &CampaignShip::number);
  CampaignShip ship = std::move(*found);
  fleet->ships.erase(found);
  ship.taken_from.reset();
  std::erase_if(state_.lost_ships, [&](const LostShip& lost) { return lost.number == offer.ship; });
  purse.materiel += offer.price;
  report(EventKind::kShipReturned, at, offer.from, offer.to, ship.name);
  station(offer.from, at, std::move(ship));
  remove_empty_fleets();
  return true;
}

void Campaign::answer_offers() {
  std::vector<Offer> due;
  std::erase_if(state_.offers, [&](const Offer& offer) {
    if (offer.arrives_day > state_.day) return false;
    due.push_back(offer);
    return true;
  });
  for (Offer& offer : due) {
    if (!offer.answered) {
      offer.accepted = answer(offer);
      offer.answered = true;
      send_offer(offer);
      continue;
    }
    Purse& purse = state_.parties[offer.from.index].purse;
    // A ransom is paid when it is accepted, and anything sent along comes back when it is not.
    if (offer.accepted == (offer.kind == OfferKind::kRansom)) purse.materiel += offer.price;
    if (offer.kind == OfferKind::kRansom && !offer.accepted) {
      add_prisoners({offer.from, offer.to, offer.people, seat(offer.from).at, state_.day});
    }
    constexpr const char* kNames[] = {"ransom", "prisoners", "ship",       "alliance",
                                      "treaty", "purchase",  "referendum", "supplies"};
    report(offer.accepted ? EventKind::kOfferAccepted : EventKind::kOfferRefused,
           seat(offer.from).at, offer.from, offer.to, kNames[static_cast<std::size_t>(offer.kind)]);
  }
}

}  // namespace sim::campaign
