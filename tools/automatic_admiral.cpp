#include "tools/automatic_admiral.hpp"

#include <algorithm>
#include <limits>

namespace campaign = sim::campaign;
using campaign::kPlayer;
using campaign::PartyId;
using campaign::Result;
using campaign::SystemId;

const std::vector<Strategy>& strategies() {
  static const std::vector<Strategy> kAll{
      {"careful", 1.2, 0.95, true},
      {"bold", 0.8, 0.6, true},
      {"loner", 1.2, 0.95, false},
      {"reckless", 0.0, 0.0, false},
  };
  return kAll;
}

template <typename Condition>
std::optional<SystemId> AutomaticAdmiral::nearest(SystemId from, Condition condition) const {
  std::optional<SystemId> best;
  int best_days = std::numeric_limits<int>::max();
  for (std::size_t i = 0; i < campaign_.content().systems.size(); ++i) {
    const int days = campaign_.content().courier_days(from, {i});
    if (days >= best_days || !condition(SystemId{i})) continue;
    best = SystemId{i};
    best_days = days;
  }
  return best;
}

bool AutomaticAdmiral::has_dock(SystemId system) const {
  const PartyId owner = campaign_.known(kPlayer, system).view.owner;
  if (owner == kPlayer) return true;
  const auto mood = campaign_.known_mood(owner);
  return mood && mood->ally;
}

double AutomaticAdmiral::known_enemy(PartyId enemy, SystemId at) const {
  double points = 0.0;
  for (const campaign::SeenFleet& fleet : campaign_.known(kPlayer, at).view.fleets) {
    if (!(fleet.owner == enemy)) continue;
    for (const campaign::SeenShip& ship : fleet.ships) points += ship.points;
  }
  return points;
}

bool AutomaticAdmiral::holds_any() const {
  return nearest({0},
                 [&](SystemId system) {
                   return campaign_.known(kPlayer, system).view.owner == kPlayer;
                 })
      .has_value();
}

std::optional<AutomaticAdmiral::Report> AutomaticAdmiral::main_fleet() const {
  std::optional<Report> best;
  double best_points = -1.0;
  for (const Report& report : campaign_.own_fleets()) {
    if (report.has_admiral) return report;
    if (!report.seen_at) continue;
    double points = 0.0;
    for (const campaign::SeenShip& ship : report.ships) points += ship.points;
    if (points <= best_points) continue;
    best = report;
    best_points = points;
  }
  return best;
}

void AutomaticAdmiral::go(const Report& fleet, SystemId to) {
  if (fleet.seen_at && *fleet.seen_at == to) return;
  if (fleet.sent && fleet.sent->to == to && !fleet.seen_at) return;
  campaign_.submit(kPlayer, campaign::MoveFleet{fleet.id, to});
}

void AutomaticAdmiral::act() {
  campaign_.submit(kPlayer, campaign::SignPeace{});
  campaign_.submit(kPlayer, campaign::FightOn{});
  deal_with_captors();
  if (strategy_.diplomacy && has_spare()) {
    deal_with_independents();
    free_colonies();
  }
  build();
  const auto main = main_fleet();
  if (!main || !main->seen_at) return;
  gather(*main);
  if (const auto now = main_fleet(); now && now->seen_at) save_money(*now);
  if (const auto now = main_fleet(); now && now->seen_at) lead(*now);
}

void AutomaticAdmiral::gather(const Report& main) {
  const SystemId at = *main.seen_at;
  if (!main.has_admiral && !main.ships.empty()) {
    const auto best = std::ranges::max_element(main.ships, {}, &campaign::SeenShip::points);
    campaign_.submit(kPlayer, campaign::NameFlagship{best->number});
  }
  for (const Report& other : campaign_.own_fleets()) {
    if (other.id == main.id || !other.seen_at) continue;
    if (*other.seen_at == at) {
      for (const campaign::SeenShip& ship : other.ships) {
        if (ship.dock_until > campaign_.day()) continue;
        campaign_.submit(kPlayer, campaign::TransferShip{ship.number, main.id});
      }
    } else if (has_dock(at)) {
      go(other, at);  // Join the fleet where it rests.
    }
  }
}

bool AutomaticAdmiral::repair(const Report& main) {
  const SystemId at = *main.seen_at;
  bool wait = false;
  bool hurt = false;
  for (const campaign::SeenShip& ship : main.ships) {
    if (ship.dock_until > campaign_.day()) {
      wait = true;
      continue;
    }
    if (ship.points > 0.0 && ship.hull >= 100.0 * strategy_.repair_below) continue;
    hurt = true;
    // As much of the damage as there is Materiel for.
    for (const double share : {1.0, 0.5, 0.25}) {
      const auto result = campaign_.submit(kPlayer, campaign::RepairShip{ship.number, share});
      if (result != Result::kAccepted) continue;
      wait = true;
      break;
    }
  }
  if (wait) return true;
  // Without money, no dock helps.
  if (!hurt || has_dock(at) || campaign_.purse(kPlayer).materiel < 30.0) return false;
  const auto dock = nearest(at, [&](SystemId system) { return has_dock(system); });
  if (!dock) return false;
  go(main, *dock);
  return true;
}

void AutomaticAdmiral::save_money(const Report& main) {
  if (campaign_.monthly_materiel(kPlayer) >= 0.0 || campaign_.purse(kPlayer).materiel >= 40.0) {
    return;
  }
  const campaign::SeenShip* worst = nullptr;
  for (const campaign::SeenShip& ship : main.ships) {
    const campaign::CampaignShip* own = campaign_.find_ship(ship.number);
    if (own == nullptr || own->flagship || ship.dock_until > campaign_.day()) continue;
    if (worst == nullptr || ship.points < worst->points) worst = &ship;
  }
  if (worst == nullptr) return;
  if (has_dock(*main.seen_at)) {
    campaign_.submit(kPlayer, campaign::ScrapShip{worst->number});
  } else if (const auto dock =
                 nearest(*main.seen_at, [&](SystemId system) { return has_dock(system); })) {
    go(main, *dock);
  }
}

void AutomaticAdmiral::free_colonies() {
  const campaign::Content& content = campaign_.content();
  if (!holds_any() || campaign_.day() % 10 != 0) return;
  const auto& rules = content.joining;
  const SystemId seat = campaign_.seat(kPlayer).at;
  const auto ripe = nearest(seat, [&](SystemId system) {
    const auto& view = campaign_.known(kPlayer, system).view;
    if (content.parties[view.owner.index].kind != campaign::PartyKind::kFaction) return false;
    // People who love their ruler are too expensive to win over.
    return campaign_.state().parties[view.owner.index].at_war && !view.in_revolt &&
           view.fleets.empty() && view.support >= 0.5 * rules.revolt_support;
  });
  if (!ripe) return;
  const std::size_t key = content.parties.size() + ripe->index;
  const auto wrote = wrote_.find(key);
  if (wrote != wrote_.end() &&
      campaign_.day() - wrote->second < 2 * content.courier_days(seat, *ripe) + 5) {
    return;
  }
  const double support = campaign_.known(kPlayer, *ripe).view.support;
  Result result = Result::kInvalidValue;
  if (support >= rules.revolt_support) {
    result = campaign_.submit(kPlayer, campaign::CallRevolt{*ripe});
  } else {
    const double price = (rules.revolt_support - support) / rules.support_per_materiel + 1.0;
    if (campaign_.purse(kPlayer).materiel >= price + 40.0) {
      result = campaign_.submit(kPlayer, campaign::SendAid{*ripe, price});
    }
  }
  if (result == Result::kAccepted) wrote_[key] = campaign_.day();
}

bool AutomaticAdmiral::take_a_home(const Report& main) {
  // Without a shipyard, no loss can be made good.
  const bool homeless = !holds_any();
  if (!homeless && has_yard()) return false;
  const SystemId at = *main.seen_at;
  double points = 0.0;
  for (const campaign::SeenShip& ship : main.ships) points += ship.points;
  const auto open = nearest(at, [&](SystemId system) {
    const auto& view = campaign_.known(kPlayer, system).view;
    const double guards = known_enemy(view.owner, system);
    return campaign_.state().parties[view.owner.index].at_war && points >= 1.5 * guards &&
           (homeless || campaign_.content().systems[system.index].shipyard);
  });
  if (!open) return false;
  if (*open == at) {
    const PartyId owner = campaign_.known(kPlayer, at).view.owner;
    for (const campaign::SeenFleet& fleet : campaign_.known(kPlayer, at).view.fleets) {
      if (!(fleet.owner == owner)) continue;
      campaign_.submit(kPlayer, campaign::AttackFleet{main.id, fleet.id});
      return true;
    }
    campaign_.submit(kPlayer, campaign::ConquerSystem{main.id});
  } else {
    go(main, *open);
  }
  return true;
}

bool AutomaticAdmiral::attack(const Report& main, SystemId at) {
  const PartyId enemy = campaign_.story_act()->against;
  bool fights = false;
  for (const campaign::SeenFleet& fleet : campaign_.known(kPlayer, at).view.fleets) {
    if (!(fleet.owner == enemy) || !campaign_.is_story_force(fleet.id)) continue;
    fights = fights || campaign_.submit(kPlayer, campaign::AttackFleet{main.id, fleet.id}) ==
                           Result::kAccepted;
  }
  return fights;
}

void AutomaticAdmiral::lead(const Report& main) {
  const SystemId at = *main.seen_at;
  if (repair(main)) return;
  double points = 0.0;
  for (const campaign::SeenShip& ship : main.ships) points += ship.points;
  if (campaign_.knows_key_battle()) {
    const campaign::KeyBattle& battle = *campaign_.key_battle();
    const PartyId enemy = campaign_.story_act()->against;
    const bool defends = campaign_.state().story.force_attacks;
    const SystemId from = defends ? battle.from.value_or(battle.at) : battle.at;
    const double wanted = strategy_.attack_ratio * known_enemy(enemy, from);
    if (defends || points >= wanted) {
      if (!(at == battle.at)) {
        go(main, battle.at);
      } else if (!defends) {
        attack(main, at);
      }
      return;
    }
  }
  if (take_a_home(main)) return;
  // Rest where ships are built, or at least where they are repaired.
  const auto yard = nearest(at, [&](SystemId system) {
    return campaign_.known(kPlayer, system).view.owner == kPlayer &&
           campaign_.content().systems[system.index].shipyard;
  });
  const auto dock = nearest(at, [&](SystemId system) { return has_dock(system); });
  if (yard) {
    go(main, *yard);
  } else if (dock) {
    go(main, *dock);
  }
}

bool AutomaticAdmiral::has_yard() const {
  return nearest({0},
                 [&](SystemId system) {
                   return campaign_.content().systems[system.index].shipyard &&
                          campaign_.known(kPlayer, system).view.owner == kPlayer;
                 })
      .has_value();
}

bool AutomaticAdmiral::has_spare() const {
  std::size_t ships = 0;
  for (const Report& report : campaign_.own_fleets()) ships += report.ships.size();
  return ships >= 3 || !has_yard();
}

void AutomaticAdmiral::build() {
  if (campaign_.day() < next_build_day_) return;
  const campaign::Content& content = campaign_.content();
  const double income = campaign_.monthly_materiel(kPlayer);
  for (std::size_t i = 0; i < content.ship_classes.size(); ++i) {
    const auto& costs = content.economy.classes[i];
    if (!costs.price) continue;
    // Something has to be left for repairs, and for its pay.
    if (campaign_.purse(kPlayer).materiel < costs.price->materiel + 60.0) continue;
    if (income < costs.upkeep) continue;
    for (std::size_t system = 0; system < content.systems.size(); ++system) {
      if (!content.systems[system].shipyard ||
          !(campaign_.known(kPlayer, {system}).view.owner == kPlayer)) {
        continue;
      }
      const std::string name = "Volunteer " + std::to_string(built_ + 1);
      if (campaign_.submit(kPlayer, campaign::BuildShip{{system}, i, name}) != Result::kAccepted) {
        continue;
      }
      ++built_;
      next_build_day_ = campaign_.day() + costs.price->days;
      return;
    }
  }
}

void AutomaticAdmiral::deal_with_captors() {
  const campaign::Content& content = campaign_.content();
  if (campaign_.day() % content.economy.days_per_month != 0) return;
  for (const campaign::LostShip& ship : std::vector(campaign_.state().lost_ships)) {
    const bool relic = !content.economy.classes[ship.ship_class].price.has_value();
    if (!(ship.lost_by == kPlayer) || !relic || !campaign_.has_heard(kPlayer, ship.at, ship.day)) {
      continue;
    }
    campaign_.submit(kPlayer, campaign::BuyBackShip{ship.number});
  }
  for (std::size_t i = 1; i < content.parties.size(); ++i) {
    if (campaign_.prisoners_held(kPlayer, {i}) >= 1.0) {
      campaign_.submit(kPlayer, campaign::ReleasePrisoners{{i}});
    }
  }
}

void AutomaticAdmiral::deal_with_independents() {
  const campaign::Content& content = campaign_.content();
  const campaign::JoiningRules& rules = content.joining;
  for (std::size_t i = 1; i < content.parties.size(); ++i) {
    const PartyId party{i};
    if (!campaign::is_independent(content.parties[i].kind)) continue;
    const SystemId home = content.parties[i].capital;
    const auto& view = campaign_.known(kPlayer, home).view;
    const auto mood = campaign_.known_mood(party);
    if (!(view.owner == party) || !mood) continue;
    // Wait for an answer, and for the news of what it did.
    const auto wrote = wrote_.find(i);
    const int patience =
        3 * campaign_.content().courier_days(campaign_.seat(kPlayer).at, home) + 30;
    if (wrote != wrote_.end() && campaign_.day() - wrote->second < patience) continue;
    const double materiel = campaign_.purse(kPlayer).materiel;
    Result result = Result::kInvalidValue;
    const auto& favor = campaign_.state().parties[i].favor;
    if (favor && !favor->band && campaign_.has_heard(kPlayer, home, favor->asked_day) &&
        materiel > favor->materiel + 40.0) {
      result = campaign_.submit(kPlayer, campaign::GrantFavor{party});
    } else if (mood->opinion >= rules.treaty_opinion &&
               campaign_.protection(home) >= rules.protection) {
      result = campaign_.submit(kPlayer, campaign::OfferTreaty{party});
    } else if (mood->opinion >= rules.vote_opinion &&
               view.support >= 50.0 + rules.vote_uncertainty) {
      result = campaign_.submit(kPlayer, campaign::AskReferendum{party});
    } else if (mood->opinion >= rules.alliance_opinion && !mood->ally) {
      result = campaign_.submit(kPlayer, campaign::OfferAlliance{party});
    }
    if (result == Result::kAccepted) wrote_[i] = campaign_.day();
  }
}
