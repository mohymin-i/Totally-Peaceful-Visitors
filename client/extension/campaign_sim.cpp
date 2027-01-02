#include "client/extension/campaign_sim.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <godot_cpp/core/class_db.hpp>

#include "sim/campaign/save.hpp"
#include "sim/fleet/battle_result.hpp"

namespace client {
namespace {

namespace campaign = sim::campaign;
using campaign::FleetId;
using campaign::kPlayer;
using campaign::PartyId;
using campaign::ShipNumber;
using campaign::SystemId;
using godot::Array;
using godot::D_METHOD;
using godot::Dictionary;
using godot::PackedStringArray;
using godot::String;

String text(const std::string& value) { return String::utf8(value.c_str()); }
int64_t number(SystemId id) { return static_cast<int64_t>(id.index); }
int64_t number(PartyId id) { return static_cast<int64_t>(id.index); }
// Negative numbers become a very large index, which the simulation rejects as unknown.
SystemId to_system(int64_t index) { return {static_cast<std::size_t>(index)}; }
PartyId to_party(int64_t index) { return {static_cast<std::size_t>(index)}; }

String kind_name(campaign::PartyKind kind) {
  constexpr std::array kNames{"player", "faction", "independent", "pirates", "band"};
  return kNames[static_cast<std::size_t>(kind)];
}

String event_name(campaign::EventKind kind) {
  constexpr std::array kNames{
      "fleet_arrived",   "fleet_lost",      "order_failed",       "ship_repaired",
      "ship_built",      "militia_raised",  "crews_unpaid",       "system_changed",
      "battle",          "ship_lost",       "ship_captured",      "ship_recovered",
      "ship_returned",   "prisoners_taken", "prisoners_returned", "offer_accepted",
      "offer_refused",   "revolt_began",    "revolt_crushed",     "vote_lost",
      "raided",          "allied",          "favor_asked",        "favor_done",
      "band_destroyed",  "act_began",       "key_battle_near",    "key_battle_won",
      "key_battle_lost", "peace_offered",   "peace_signed",       "hopeless",
      "order_lost",      "courier_caught"};
  static_assert(kNames.size() == static_cast<std::size_t>(campaign::EventKind::kCourierCaught) + 1);
  return kNames[static_cast<std::size_t>(kind)];
}

String outcome_name(campaign::Outcome outcome) {
  constexpr std::array kNames{"ongoing", "lost", "won"};
  return kNames[static_cast<std::size_t>(outcome)];
}

Dictionary describe_battle(const campaign::KeyBattle& battle) {
  Dictionary entry;
  entry["title"] = text(battle.title);
  entry["briefing"] = text(battle.briefing);
  entry["at"] = number(battle.at);
  return entry;
}

}  // namespace

String CampaignSim::start(const String& data_dir, int64_t seed) {
  try {
    campaign_.emplace(campaign::load_content(data_dir.utf8().get_data()),
                      sim::Random(static_cast<std::uint64_t>(seed)));
  } catch (const std::exception& error) {
    return error.what();
  }
  return "";
}

String CampaignSim::load(const String& data_dir, const String& saved) {
  try {
    campaign_.emplace(campaign::load(campaign::load_content(data_dir.utf8().get_data()),
                                     saved.utf8().get_data()));
  } catch (const std::exception& error) {
    return error.what();
  }
  return "";
}

String CampaignSim::save() const { return text(campaign::save(*campaign_)); }

void CampaignSim::set_admiral(const String& name, const PackedStringArray& pronouns, bool relaxed,
                              bool legend, int64_t campaign) {
  campaign::Admiral admiral{name.utf8().get_data(), {}, relaxed, legend, campaign};
  for (const String& word : pronouns) admiral.pronouns.emplace_back(word.utf8().get_data());
  campaign_->set_admiral(std::move(admiral));
}

bool CampaignSim::step() { return campaign_->step(); }

Dictionary CampaignSim::get_state() const {
  const campaign::State& state = campaign_->state();
  Dictionary result;
  result["day"] = campaign_->day();
  result["outcome"] = outcome_name(campaign_->outcome());
  result["materiel"] = campaign_->purse(kPlayer).materiel;
  result["manpower"] = campaign_->purse(kPlayer).manpower;
  result["intel"] = campaign_->purse(kPlayer).intel;
  result["monthly_materiel"] = campaign_->monthly_materiel(kPlayer);
  result["monthly_manpower"] = campaign_->monthly_manpower(kPlayer);
  result["days_per_month"] = campaign_->content().economy.days_per_month;
  result["seat"] = number(campaign_->seat(kPlayer).at);
  result["admiral"] = text(state.admiral.name);
  PackedStringArray pronouns;
  for (const std::string& word : state.admiral.pronouns) pronouns.push_back(text(word));
  result["pronouns"] = pronouns;
  result["relaxed"] = state.admiral.relaxed;
  result["legend"] = state.admiral.legend;
  result["campaign"] = state.admiral.campaign;
  constexpr std::array kHope{"some", "none", "last_stand"};
  result["hope"] = kHope[static_cast<std::size_t>(state.story.hope)];
  result["weak_since"] = state.story.weak_since.value_or(-1);
  result["fought_on"] = state.story.fought_on;
  Dictionary key_battle;
  if (campaign_->knows_key_battle()) {
    const campaign::KeyBattle& battle = *campaign_->key_battle();
    key_battle = describe_battle(battle);
    key_battle["comes_to_you"] = state.story.force_attacks;
    key_battle["from"] = battle.from ? number(*battle.from) : int64_t{-1};
    key_battle["act"] = text(campaign_->story_act()->title);
  }
  result["key_battle"] = key_battle;
  const bool offered = state.story.phase == campaign::StoryPhase::kPeaceOffered &&
                       campaign_->has_heard(kPlayer, state.story.at, state.story.day);
  result["peace_offered"] = offered;
  if (offered || state.story.phase == campaign::StoryPhase::kPeace) {
    result["peace"] = text(campaign_->content().story.peace);
    Array terms;
    for (const std::string& term : campaign_->content().story.terms) terms.push_back(text(term));
    result["terms"] = terms;
  }
  const campaign::JoiningRules& joining = campaign_->content().joining;
  result["revolt_support"] = joining.revolt_support;
  result["support_per_materiel"] = joining.support_per_materiel;
  result["alliance_opinion"] = joining.alliance_opinion;
  result["treaty_opinion"] = joining.treaty_opinion;
  result["treaty_points"] = joining.protection;
  result["purchase_opinion"] = joining.purchase_opinion;
  result["vote_opinion"] = joining.vote_opinion;
  return result;
}

Dictionary CampaignSim::describe_ship(const campaign::SeenShip& ship) const {
  const sim::ShipClass& ship_class = campaign_->content().ship_classes[ship.ship_class];
  Dictionary entry;
  entry["number"] = ship.number.number;
  entry["name"] = text(ship.name);
  entry["class"] = text(ship_class.id);
  entry["hull"] = ship.hull;
  entry["points"] = ship.points;
  entry["dock_until"] = ship.dock_until;
  return entry;
}

Dictionary CampaignSim::describe_own_ship(const campaign::SeenShip& seen) const {
  Dictionary entry = describe_ship(seen);
  entry["flagship"] = false;
  entry["repairs"] = Dictionary();
  const campaign::CampaignShip* ship = campaign_->find_ship(seen.number);
  if (ship == nullptr) return entry;
  entry["flagship"] = ship->flagship;
  const double hull = 100.0 * ship->condition.hull / campaign_->ship_class(*ship).hull;
  // An estimate for damage nobody has reported yet would give it away.
  if (std::lround(hull) != seen.hull) return entry;
  const campaign::RepairEstimate estimate = campaign_->estimate_repairs(*ship, 1.0);
  Dictionary repairs;
  repairs["materiel"] = estimate.materiel;
  repairs["manpower"] = estimate.manpower;
  repairs["days"] = estimate.days;
  entry["repairs"] = repairs;
  return entry;
}

Array CampaignSim::get_systems() const {
  const campaign::Content& content = campaign_->content();
  const campaign::State& state = campaign_->state();
  Array systems;
  for (std::size_t i = 0; i < content.systems.size(); ++i) {
    const campaign::StarSystem& system = content.systems[i];
    const campaign::Sighting& known = campaign_->known(kPlayer, {i});
    Dictionary entry;
    entry["name"] = text(system.name);
    entry["planet"] = text(system.planet);
    PackedStringArray stars;
    for (const std::string& star : system.star_types) stars.push_back(text(star));
    entry["star_types"] = stars;
    entry["world"] = text(system.world);
    entry["note"] = text(system.note);
    entry["ruler"] = text(system.ruler);
    entry["position"] = godot::Vector2(static_cast<real_t>(system.position.x),
                                       static_cast<real_t>(system.position.y));
    entry["materiel"] = system.materiel;
    entry["manpower"] = system.manpower;
    entry["shipyard"] = system.shipyard;
    entry["day"] = known.day;
    entry["owner"] = number(known.view.owner);
    entry["support"] = known.view.support;
    entry["in_revolt"] = known.view.in_revolt;
    Array fleets;
    for (const campaign::SeenFleet& fleet : known.view.fleets) {
      if (fleet.owner == kPlayer) continue;  // See get_fleets.
      Dictionary seen;
      seen["id"] = fleet.id.number;
      seen["owner"] = number(fleet.owner);
      Array ships;
      double points = 0.0;
      for (const campaign::SeenShip& ship : fleet.ships) {
        ships.push_back(describe_ship(ship));
        points += ship.points;
      }
      seen["ships"] = ships;
      seen["points"] = points;
      fleets.push_back(seen);
    }
    entry["fleets"] = fleets;
    Array building;
    for (const campaign::Construction& work : state.constructions) {
      if (!(work.owner == kPlayer) || work.at.index != i) continue;
      Dictionary ship;
      ship["name"] = text(work.name);
      ship["class"] = text(content.ship_classes[work.ship_class].id);
      ship["ready_day"] = work.ready_day;
      building.push_back(ship);
    }
    entry["building"] = building;
    Array routes;
    for (const campaign::Route& route : content.routes) {
      if (route.a.index != i && route.b.index != i) continue;
      Dictionary neighbor;
      neighbor["to"] = number(route.a.index == i ? route.b : route.a);
      neighbor["days"] = route.days;
      routes.push_back(neighbor);
    }
    entry["routes"] = routes;
    systems.push_back(entry);
  }
  return systems;
}

Array CampaignSim::get_parties() const {
  const campaign::Content& content = campaign_->content();
  const campaign::State& state = campaign_->state();
  Array parties;
  for (std::size_t i = 0; i < content.parties.size(); ++i) {
    const PartyId id{i};
    const campaign::Party& party = content.parties[i];
    const campaign::PartyState& now = state.parties[i];
    Dictionary entry;
    entry["id"] = text(party.id);
    entry["name"] = text(party.name);
    entry["kind"] = kind_name(party.kind);
    entry["about"] = text(party.about);
    entry["at_war"] = now.at_war;
    const auto mood = campaign_->known_mood(id);
    entry["opinion"] = mood ? godot::Variant(mood->opinion) : godot::Variant();
    entry["opinion_day"] = mood ? mood->day : 0;
    entry["ally"] = mood && mood->ally;
    const bool band = party.kind == campaign::PartyKind::kBand;
    entry["lair"] = !band || now.lair_known ? number(party.capital) : int64_t{-1};
    Dictionary favor;
    // An envoy brings the request, so it is not known before that.
    if (now.favor && campaign_->has_heard(kPlayer, party.capital, now.favor->asked_day)) {
      favor["band"] = now.favor->band ? number(*now.favor->band) : int64_t{-1};
      favor["materiel"] = now.favor->materiel;
      favor["until_day"] = now.favor->until_day;
    }
    entry["favor"] = favor;
    entry["price"] = campaign::is_independent(party.kind)
                         ? godot::Variant(campaign_->purchase_price(id))
                         : godot::Variant();
    entry["protection"] =
        campaign::is_independent(party.kind) ? campaign_->protection(party.capital) : 0.0;
    double held = 0.0;     // Of theirs, by the player.
    double holding = 0.0;  // Of the player's, by them.
    for (const campaign::Prisoners& group : state.prisoners) {
      if (group.holder == kPlayer && group.people_of == id) held += group.people;
      if (group.holder == id && group.people_of == kPlayer &&
          campaign_->has_heard(kPlayer, group.at, group.day)) {
        holding += group.people;
      }
    }
    entry["prisoners_held"] = held;
    entry["prisoners_holding"] = holding;
    entry["prisoners_price"] = holding > 0.0 ? campaign_->prisoner_price(id, kPlayer) : 0.0;
    Array ships;
    for (const campaign::LostShip& ship : state.lost_ships) {
      if (!(ship.lost_by == kPlayer) || !(ship.taken_by == id) ||
          !campaign_->has_heard(kPlayer, ship.at, ship.day)) {
        continue;
      }
      Dictionary lost;
      lost["number"] = ship.number.number;
      lost["name"] = text(ship.name);
      lost["class"] = text(content.ship_classes[ship.ship_class].id);
      lost["price"] = campaign_->ship_price(ship);
      ships.push_back(lost);
    }
    entry["lost_ships"] = ships;
    parties.push_back(entry);
  }
  return parties;
}

Array CampaignSim::get_fleets() const {
  Array fleets;
  for (const campaign::Campaign::FleetReport& report : campaign_->own_fleets()) {
    Dictionary entry;
    entry["id"] = report.id.number;
    entry["has_admiral"] = report.has_admiral;
    entry["at"] = report.seen_at ? number(*report.seen_at) : int64_t{-1};
    entry["seen_day"] = report.seen_day;
    entry["next"] = report.next ? number(*report.next) : int64_t{-1};
    entry["arrives_day"] = report.arrives_day;
    entry["sent_to"] = report.sent ? number(report.sent->to) : int64_t{-1};
    entry["sent_day"] = report.sent ? report.sent->day : 0;
    const campaign::Fleet* fleet = campaign_->find_fleet(report.id);
    // The admiral knows where the fleet came from.
    entry["left"] = report.has_admiral && report.next ? number(fleet->at) : int64_t{-1};
    Array ships;
    double points = 0.0;
    for (const campaign::SeenShip& ship : report.ships) {
      ships.push_back(describe_own_ship(ship));
      points += ship.points;
    }
    entry["ships"] = ships;
    entry["points"] = points;
    fleets.push_back(entry);
  }
  return fleets;
}

Array CampaignSim::get_prices() const {
  const campaign::Content& content = campaign_->content();
  Array prices;
  for (std::size_t i = 0; i < content.ship_classes.size(); ++i) {
    const auto& price = content.economy.classes[i].price;
    if (!price) continue;
    Dictionary entry;
    entry["class"] = text(content.ship_classes[i].id);
    entry["materiel"] = price->materiel;
    entry["manpower"] = price->manpower;
    entry["days"] = price->days;
    entry["upkeep"] = content.economy.classes[i].upkeep;
    prices.push_back(entry);
  }
  return prices;
}

Dictionary CampaignSim::describe_event(const campaign::Event& event, int heard) const {
  Dictionary entry;
  entry["kind"] = event_name(event.kind);
  entry["day"] = event.day;
  entry["heard"] = heard;
  entry["at"] = number(event.at);
  entry["who"] = number(event.who);
  entry["other"] = number(event.other);
  entry["detail"] = text(event.detail);
  // The story is told in the content, and events only name the part of it.
  for (const campaign::StoryAct& act : campaign_->content().story.acts) {
    if (event.kind == campaign::EventKind::kActBegan && act.id == event.detail) {
      entry["title"] = text(act.title);
      entry["text"] = text(act.opening);
    }
    for (const campaign::KeyBattle& battle : act.battles) {
      if (battle.id != event.detail) continue;
      if (event.kind == campaign::EventKind::kKeyBattleNear) {
        entry["title"] = text(battle.title);
        entry["text"] = text(battle.briefing);
        entry["battle_at"] = number(battle.at);
      } else if (event.kind == campaign::EventKind::kKeyBattleWon) {
        entry["title"] = text(battle.title);
        entry["text"] = text(battle.won);
      } else if (event.kind == campaign::EventKind::kKeyBattleLost) {
        entry["title"] = text(battle.title);
        entry["text"] = text(battle.lost);
      }
    }
  }
  return entry;
}

Array CampaignSim::get_news() const {
  Array news;
  for (const campaign::Message& message : campaign_->news()) {
    if (message.reader == kPlayer) {
      news.push_back(describe_event(message.event, campaign_->day()));
    }
  }
  return news;
}

Array CampaignSim::get_log() const {
  Array log;
  for (const campaign::HeardNews& news : campaign_->state().log) {
    log.push_back(describe_event(news.event, news.day));
  }
  return log;
}

int64_t CampaignSim::courier_days(int64_t system) const {
  if (to_system(system).index >= campaign_->content().systems.size()) return 0;
  const campaign::Campaign::Seat seat = campaign_->seat(kPlayer);
  return seat.day - campaign_->day() +
         campaign_->content().courier_days(seat.at, to_system(system));
}

Array CampaignSim::courier_dangers(int64_t system) const {
  Array dangers;
  if (to_system(system).index >= campaign_->content().systems.size()) return dangers;
  for (const SystemId stop : campaign_->courier_dangers(kPlayer, to_system(system))) {
    dangers.push_back(number(stop));
  }
  return dangers;
}

int64_t CampaignSim::travel_days(int64_t from, int64_t to) const {
  const std::size_t systems = campaign_->content().systems.size();
  if (to_system(from).index >= systems || to_system(to).index >= systems) return 0;
  return campaign_->content().courier_days(to_system(from), to_system(to));
}

Array CampaignSim::find_route(int64_t from, int64_t to) const {
  Array route;
  const std::size_t systems = campaign_->content().systems.size();
  if (to_system(from).index >= systems || to_system(to).index >= systems) return route;
  for (const SystemId next : campaign_->content().path(to_system(from), to_system(to))) {
    route.push_back(number(next));
  }
  return route;
}

// --- Battles ---

Dictionary CampaignSim::get_battle() const {
  Dictionary result;
  const auto encounter = campaign_->waiting_battle();
  if (!encounter) return result;
  const auto [own, enemy] = campaign_->sides(*encounter);
  const sim::Scenario scenario = campaign_->scenario(*encounter);
  result["title"] = text(scenario.title);
  result["briefing"] = text(scenario.briefing);
  result["at"] = number(campaign_->find_fleet(own)->at);
  result["enemy"] = number(campaign_->find_fleet(enemy)->owner);
  result["is_key"] = campaign_->is_story_force(enemy);
  result["is_attack"] = encounter->attacker == own;
  for (const sim::Side side : {sim::Side::kPlayer, sim::Side::kEnemy}) {
    Array ships;
    for (const sim::ShipSetup& ship : scenario.ships) {
      if (ship.side != side) continue;
      Dictionary entry;
      entry["name"] = text(ship.name);
      entry["class"] = text(ship.ship_class.id);
      ships.push_back(entry);
    }
    result[side == sim::Side::kPlayer ? "own_ships" : "enemy_ships"] = ships;
  }
  return result;
}

void CampaignSim::fight() {
  if (const auto encounter = campaign_->waiting_battle()) campaign_->fight(*encounter);
}

std::optional<sim::Scenario> CampaignSim::battle_scenario() const {
  if (!campaign_) return std::nullopt;
  const auto encounter = campaign_->waiting_battle();
  if (!encounter) return std::nullopt;
  return campaign_->scenario(*encounter);
}

std::uint64_t CampaignSim::battle_seed() const {
  // The same battle every time the campaign is loaded, so that loading does not change the luck.
  return sim::Random(campaign_->state().random).next();
}

void CampaignSim::conclude(const sim::Battle& battle) {
  const auto encounter = campaign_->waiting_battle();
  if (!encounter) return;
  const auto [own, enemy] = campaign_->sides(*encounter);
  campaign_->conclude_battle(own, enemy, sim::battle_result(battle));
}

// --- Orders ---

String CampaignSim::submit(const campaign::Command& command) {
  const campaign::Result result = campaign_->submit(kPlayer, command);
  return result == campaign::Result::kAccepted ? "" : campaign::describe(result);
}

String CampaignSim::move_fleet(int64_t fleet, int64_t to) {
  return submit(campaign::MoveFleet{FleetId{fleet}, to_system(to)});
}

String CampaignSim::transfer_ship(int64_t ship, int64_t to) {
  std::optional<FleetId> fleet;
  if (to >= 0) fleet = FleetId{to};
  return submit(campaign::TransferShip{ShipNumber{ship}, fleet});
}

String CampaignSim::repair_ship(int64_t ship, double share) {
  return submit(campaign::RepairShip{ShipNumber{ship}, share});
}

String CampaignSim::build_ship(int64_t at, const String& ship_class, const String& name) {
  const auto& classes = campaign_->content().ship_classes;
  const auto found =
      std::ranges::find(classes, std::string(ship_class.utf8().get_data()), &sim::ShipClass::id);
  if (found == classes.end()) return "no such class";
  return submit(campaign::BuildShip{
      to_system(at), static_cast<std::size_t>(found - classes.begin()), name.utf8().get_data()});
}

String CampaignSim::scrap_ship(int64_t ship) {
  return submit(campaign::ScrapShip{ShipNumber{ship}});
}

String CampaignSim::name_flagship(int64_t ship) {
  return submit(campaign::NameFlagship{ShipNumber{ship}});
}

String CampaignSim::cede_system(int64_t system, int64_t to) {
  return submit(campaign::CedeSystem{to_system(system), to_party(to)});
}

String CampaignSim::attack(int64_t fleet, int64_t target) {
  return submit(campaign::AttackFleet{FleetId{fleet}, FleetId{target}});
}

String CampaignSim::attack_lair(int64_t fleet, int64_t band) {
  const campaign::Fleet* own = campaign_->find_fleet(FleetId{fleet});
  const std::size_t index = to_party(band).index;
  if (own == nullptr || !(own->owner == kPlayer) || index >= campaign_->content().parties.size() ||
      std::ranges::none_of(own->ships, &campaign::CampaignShip::flagship)) {
    return "only the admiral can lead the search of a lair";
  }
  const auto target = campaign_->defender(PartyId{index}, own->at);
  if (!target || !campaign_->state().parties[index].lair_known) {
    return "nobody is home";
  }
  return submit(campaign::AttackFleet{own->id, *target});
}

String CampaignSim::raid(int64_t fleet) { return submit(campaign::RaidSystem{FleetId{fleet}}); }

String CampaignSim::conquer(int64_t fleet) {
  return submit(campaign::ConquerSystem{FleetId{fleet}});
}

String CampaignSim::send_aid(int64_t system, double materiel) {
  return submit(campaign::SendAid{to_system(system), materiel});
}

String CampaignSim::call_revolt(int64_t system) {
  return submit(campaign::CallRevolt{to_system(system)});
}

String CampaignSim::deal(const String& what, int64_t party) {
  const PartyId other = to_party(party);
  if (what == String("release")) return submit(campaign::ReleasePrisoners{other});
  if (what == String("press")) return submit(campaign::PressPrisoners{other});
  if (what == String("ransom")) return submit(campaign::RansomPrisoners{other});
  if (what == String("buy_prisoners")) return submit(campaign::BuyBackPrisoners{other});
  if (what == String("alliance")) return submit(campaign::OfferAlliance{other});
  if (what == String("treaty")) return submit(campaign::OfferTreaty{other});
  if (what == String("purchase")) return submit(campaign::OfferPurchase{other});
  if (what == String("referendum")) return submit(campaign::AskReferendum{other});
  if (what == String("favor")) return submit(campaign::GrantFavor{other});
  if (what == String("locate")) return submit(campaign::LocateBand{other});
  return "no such order";
}

String CampaignSim::buy_back_ship(int64_t ship) {
  return submit(campaign::BuyBackShip{ShipNumber{ship}});
}

String CampaignSim::sign_peace() { return submit(campaign::SignPeace{}); }

String CampaignSim::fight_on() { return submit(campaign::FightOn{}); }

void CampaignSim::_bind_methods() {
  using godot::ClassDB;
  ClassDB::bind_method(D_METHOD("start", "data_dir", "seed"), &CampaignSim::start);
  ClassDB::bind_method(D_METHOD("load", "data_dir", "text"), &CampaignSim::load);
  ClassDB::bind_method(D_METHOD("save"), &CampaignSim::save);
  ClassDB::bind_method(D_METHOD("set_admiral", "name", "pronouns", "relaxed", "legend", "campaign"),
                       &CampaignSim::set_admiral);
  ClassDB::bind_method(D_METHOD("step"), &CampaignSim::step);
  ClassDB::bind_method(D_METHOD("get_state"), &CampaignSim::get_state);
  ClassDB::bind_method(D_METHOD("get_systems"), &CampaignSim::get_systems);
  ClassDB::bind_method(D_METHOD("get_parties"), &CampaignSim::get_parties);
  ClassDB::bind_method(D_METHOD("get_fleets"), &CampaignSim::get_fleets);
  ClassDB::bind_method(D_METHOD("get_prices"), &CampaignSim::get_prices);
  ClassDB::bind_method(D_METHOD("get_news"), &CampaignSim::get_news);
  ClassDB::bind_method(D_METHOD("get_log"), &CampaignSim::get_log);
  ClassDB::bind_method(D_METHOD("courier_days", "system"), &CampaignSim::courier_days);
  ClassDB::bind_method(D_METHOD("courier_dangers", "system"), &CampaignSim::courier_dangers);
  ClassDB::bind_method(D_METHOD("travel_days", "from", "to"), &CampaignSim::travel_days);
  ClassDB::bind_method(D_METHOD("find_route", "from", "to"), &CampaignSim::find_route);
  ClassDB::bind_method(D_METHOD("get_battle"), &CampaignSim::get_battle);
  ClassDB::bind_method(D_METHOD("fight"), &CampaignSim::fight);
  ClassDB::bind_method(D_METHOD("move_fleet", "fleet", "to"), &CampaignSim::move_fleet);
  ClassDB::bind_method(D_METHOD("transfer_ship", "ship", "to"), &CampaignSim::transfer_ship);
  ClassDB::bind_method(D_METHOD("repair_ship", "ship", "share"), &CampaignSim::repair_ship);
  ClassDB::bind_method(D_METHOD("build_ship", "at", "ship_class", "name"),
                       &CampaignSim::build_ship);
  ClassDB::bind_method(D_METHOD("scrap_ship", "ship"), &CampaignSim::scrap_ship);
  ClassDB::bind_method(D_METHOD("name_flagship", "ship"), &CampaignSim::name_flagship);
  ClassDB::bind_method(D_METHOD("cede_system", "system", "to"), &CampaignSim::cede_system);
  ClassDB::bind_method(D_METHOD("attack", "fleet", "target"), &CampaignSim::attack);
  ClassDB::bind_method(D_METHOD("attack_lair", "fleet", "band"), &CampaignSim::attack_lair);
  ClassDB::bind_method(D_METHOD("raid", "fleet"), &CampaignSim::raid);
  ClassDB::bind_method(D_METHOD("conquer", "fleet"), &CampaignSim::conquer);
  ClassDB::bind_method(D_METHOD("send_aid", "system", "materiel"), &CampaignSim::send_aid);
  ClassDB::bind_method(D_METHOD("call_revolt", "system"), &CampaignSim::call_revolt);
  ClassDB::bind_method(D_METHOD("deal", "what", "party"), &CampaignSim::deal);
  ClassDB::bind_method(D_METHOD("buy_back_ship", "ship"), &CampaignSim::buy_back_ship);
  ClassDB::bind_method(D_METHOD("sign_peace"), &CampaignSim::sign_peace);
  ClassDB::bind_method(D_METHOD("fight_on"), &CampaignSim::fight_on);
}

}  // namespace client
