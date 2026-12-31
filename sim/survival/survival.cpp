#include "sim/survival/survival.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <utility>

#include "sim/fleet/condition.hpp"
#include "sim/fleet/flight.hpp"
#include "sim/fleet/points.hpp"

namespace sim::survival {
namespace {

constexpr double kFullTurn = 2.0 * std::numbers::pi;
constexpr ShipId kStation{0};
// Less than this is not worth a repair crew.
constexpr double kNothing = 0.01;

std::size_t pick(std::size_t count, Random& random) {
  return std::min(count - 1,
                  static_cast<std::size_t>(random.uniform(0.0, static_cast<double>(count))));
}

// One of `items`, more often the greater its weight.
template <typename Item>
const Item& pick_weighted(const std::vector<const Item*>& items, Random& random) {
  const double total =
      std::accumulate(items.begin(), items.end(), 0.0,
                      [](double sum, const Item* item) { return sum + item->weight; });
  double left = random.uniform(0.0, total);
  for (const Item* item : items) {
    left -= item->weight;
    if (left < 0.0) return *item;
  }
  return *items.back();
}

void change(ShipClass& type, Stat stat, double value) {
  switch (stat) {
    case Stat::kHull:
      type.hull *= value;
      break;
    case Stat::kEngines:
      type.max_acceleration *= value;
      type.cruise_speed *= value;
      type.turn_rate *= value;
      break;
    case Stat::kPower:
      type.power_capacity *= value;
      break;
    case Stat::kReactor:
      type.reactor_output *= value;
      break;
    case Stat::kRange:
      for (Battery& battery : type.batteries) battery.weapon.range *= value;
      break;
    case Stat::kReload:
      for (Battery& battery : type.batteries) battery.weapon.reload_seconds *= value;
      break;
    case Stat::kAntiAircraft:
      type.anti_aircraft *= value;
      break;
    case Stat::kFighters:
      type.fighters = std::round(type.fighters * value);
      break;
    case Stat::kCrew:
      type.crew *= value;
      type.gauges[Gauge::kCrew] *= value;
      break;
    case Stat::kDefenders:
      type.defenders *= value;
      type.gauges[Gauge::kDefenders] *= value;
      break;
    case Stat::kBoardingCraft:
      type.boarding_craft += static_cast<int>(std::lround(value));
      break;
  }
}

// Stations have neither engines nor anywhere to send a boarding party.
bool suits(const Fitting& fitting, const ShipClass& type) {
  return type.max_acceleration > 0.0 ||
         std::ranges::none_of(fitting.changes, [](const auto& change) {
           return change.first == Stat::kEngines || change.first == Stat::kBoardingCraft;
         });
}

double worth_of(const ShipClass& type, const ShipCondition& condition, const PointsRules& rules) {
  Ship ship;
  ship.ship_class = type;
  ship.hull = condition.hull;
  ship.gauges = condition.gauges;
  ship.fighters = condition.fighters;
  ship.boarding_craft = condition.boarding_craft;
  return current_points(ship, 0.0, rules);
}

// Moves every part of a condition a share of the way to another.
ShipCondition mended(const ShipCondition& now, const ShipCondition& goal, double share) {
  const auto toward = [&](double from, double to) { return from + share * (to - from); };
  ShipCondition result;
  result.hull = toward(now.hull, goal.hull);
  for (const Gauge gauge : kGauges) {
    result.gauges[gauge] = toward(now.gauges[gauge], goal.gauges[gauge]);
  }
  result.population = toward(now.population, goal.population);
  result.fighters = toward(now.fighters, goal.fighters);
  result.boarding_craft =
      now.boarding_craft +
      static_cast<int>(std::floor(share * (goal.boarding_craft - now.boarding_craft) + 1e-9));
  return result;
}

double heading_to(Vec2 from, Vec2 to) { return angle_of(to - from); }

// Where to appear when coming from a direction: just inside the boundary and clear of any moon.
Vec2 arrival_point(const Scenario& scenario, double angle, double share) {
  constexpr int kPoints = 360;
  const auto outline = boundary_outline(scenario.bodies, kPoints);
  const auto index = static_cast<int>(std::lround(angle / kFullTurn * kPoints)) % kPoints;
  return pull_inside(scenario.bodies,
                     outline[static_cast<std::size_t>((index + kPoints) % kPoints)], share);
}

void check(bool condition, const char* problem) {
  if (!condition) throw std::runtime_error(problem);
}

}  // namespace

const char* describe(Result result) {
  switch (result) {
    case Result::kAccepted:
      return "Accepted";
    case Result::kNotNow:
      return "Not while visitors are here";
    case Result::kUnknownShip:
      return "No such ship";
    case Result::kUnknownOffer:
      return "Nobody sells that any more";
    case Result::kUnknownParty:
      return "Nobody like that is at the door";
    case Result::kNothingToRepair:
      return "There is nothing to repair";
    case Result::kCannotAfford:
      return "You cannot afford that";
    case Result::kFleetFull:
      return "You cannot command any more ships";
    case Result::kNoRoom:
      return "It has no room for another fitting";
    case Result::kAlreadyFitted:
      return "It already has one";
    case Result::kDoesNotFit:
      return "That is of no use to a station";
    case Result::kNotTheStation:
      return "The station is not for sale";
    case Result::kLastShip:
      return "Somebody has to receive the visitors";
  }
  return "Unknown";
}

VisitStatus visit_status(const Battle& battle, double visiting_seconds) {
  const Ship& station = battle.ship(kStation);
  if (!station.active() || station.air_lost) return VisitStatus::kLost;
  const bool anyone_left = std::ranges::any_of(battle.ships(), [](const Ship& ship) {
    return ship.side == Side::kEnemy && (ship.active() || ship.status == ShipStatus::kNotArrived);
  });
  if (!anyone_left) return VisitStatus::kCleared;
  if (battle.finished()) return VisitStatus::kLost;
  return battle.seconds() >= visiting_seconds ? VisitStatus::kOutlasted : VisitStatus::kUnderway;
}

bool visit_over(const Battle& battle, double visiting_seconds) {
  const VisitStatus status = visit_status(battle, visiting_seconds);
  return status == VisitStatus::kLost || status == VisitStatus::kOutlasted ||
         (status == VisitStatus::kCleared &&
          (battle.finished() || battle.seconds() >= visiting_seconds));
}

Survival::Survival(Content content, Place place, std::string difficulty, Random random)
    : content_(std::move(content)) {
  state_.place = std::move(place);
  state_.difficulty = std::move(difficulty);
  state_.materiel = content_.tuning.start_materiel;
  const auto add = [&](const std::string& name, const std::string& ship_class) {
    state_.ships.push_back(
        {name, ship_class, {}, new_condition(content_.ship_class(ship_class))});
  };
  add(state_.place.name, content_.station_class);
  for (const FirstShip& ship : content_.first_ships) add(ship.name, ship.ship_class);
  prepare_lull(random);
  state_.random = random.state();
}

Survival::Survival(Content content, State state)
    : content_(std::move(content)), state_(std::move(state)) {
  check(!state_.place.bodies.empty(), "there is no planet");
  check(!state_.ships.empty() && state_.ships.front().ship_class == content_.station_class,
        "there is no station");
  check(state_.ships.size() <= static_cast<std::size_t>(content_.tuning.most_ships) + 1,
        "there are too many ships");
  check(state_.wave > 0, "there is no such wave");
  check(state_.phase >= Phase::kLull && state_.phase <= Phase::kOver, "there is no such phase");
  check(state_.phase == Phase::kOver || !state_.parties.empty(), "nobody is at the door");
  check(state_.phase != Phase::kVisit || state_.received < state_.parties.size(),
        "nobody came in");
  for (const auto* ships : {&state_.ships, &state_.prizes}) {
    for (const HostShip& ship : *ships) outfitted(ship);  // Throws if anything is unknown.
  }
  for (const std::string& offer : state_.offers) content_.fitting(offer);
  for (const Party& party : state_.parties) {
    content_.visitor(party.kind);
    for (const Visitor& ship : party.ships) {
      outfitted(ship.ship_class, ship.fittings);
      check(ship.group < party.groups.size(), "a visitor comes from nowhere");
    }
  }
}

// --- Worth and prices ---

ShipClass Survival::outfitted(const std::string& ship_class,
                              std::span<const std::string> fittings) const {
  ShipClass type = content_.ship_class(ship_class);
  for (const std::string& id : fittings) {
    for (const auto& [stat, value] : content_.fitting(id).changes) change(type, stat, value);
  }
  return type;
}

double Survival::full_worth(const HostShip& ship) const {
  return full_points(outfitted(ship), content_.rules.points);
}

double Survival::worth(const HostShip& ship) const {
  return worth_of(outfitted(ship), ship.condition, content_.rules.points);
}

double Survival::worth(const Party& party) const {
  const VisitorKind& kind = content_.visitor(party.kind);
  double total = 0.0;
  for (const Visitor& ship : party.ships) {
    const ShipClass type = outfitted(ship.ship_class, ship.fittings);
    total += worth_of(type, visitor_condition(kind, type), content_.rules.points);
  }
  return total;
}

double Survival::repair_price(const HostShip& ship) const {
  return content_.tuning.repair * std::max(0.0, full_worth(ship) - worth(ship));
}

double Survival::hire_price() const {
  return content_.tuning.hire *
         full_points(content_.ship_class(content_.tuning.hire_class), content_.rules.points);
}

double Survival::fitting_price(const Fitting& fitting, const HostShip& ship) const {
  // By what the ship was worth when new, so that earlier fittings do not make later ones dearer.
  return fitting.price * full_points(content_.ship_class(ship.ship_class), content_.rules.points);
}

double Survival::sale_price(const HostShip& ship) const {
  return content_.tuning.prize * worth(ship);
}

double Survival::usual_points(int wave) const {
  return content_.tuning.first_points * std::pow(content_.tuning.growth, wave - 1);
}

// --- Orders ---

Result Survival::submit(const Command& command) {
  if (state_.phase != Phase::kLull) return Result::kNotNow;
  return std::visit([this](const auto& order) { return apply(order); }, command);
}

Result Survival::apply(const Repair& command) {
  if (command.ship >= state_.ships.size()) return Result::kUnknownShip;
  HostShip& ship = state_.ships[command.ship];
  const double price = repair_price(ship);
  if (price < kNothing) return Result::kNothingToRepair;
  if (state_.materiel < kNothing) return Result::kCannotAfford;
  // Whoever cannot pay for everything gets as much as they can pay for.
  const double share = std::min(1.0, state_.materiel / price);
  ship.condition = mended(ship.condition, new_condition(outfitted(ship)), share);
  state_.materiel = std::max(0.0, state_.materiel - price);
  return Result::kAccepted;
}

Result Survival::apply(const Hire&) {
  if (state_.ships.size() > static_cast<std::size_t>(content_.tuning.most_ships)) {
    return Result::kFleetFull;
  }
  if (state_.materiel < hire_price()) return Result::kCannotAfford;
  const auto taken = names_in_use();
  const auto name = std::ranges::find_if(content_.hired_names, [&](const std::string& entry) {
    return std::ranges::find(taken, entry) == taken.end();
  });
  // There are more names than ships, unless a place brought one of its own.
  if (name == content_.hired_names.end()) return Result::kFleetFull;
  state_.materiel -= hire_price();
  const std::string& type = content_.tuning.hire_class;
  state_.ships.push_back({*name, type, {}, new_condition(content_.ship_class(type))});
  return Result::kAccepted;
}

bool Survival::has_room(const HostShip& ship) const {
  return ship.fittings.size() < static_cast<std::size_t>(content_.tuning.most_fittings);
}

Result Survival::apply(const Fit& command) {
  if (command.offer >= state_.offers.size()) return Result::kUnknownOffer;
  if (command.ship >= state_.ships.size()) return Result::kUnknownShip;
  const Fitting& fitting = content_.fitting(state_.offers[command.offer]);
  HostShip& ship = state_.ships[command.ship];
  const ShipClass before = outfitted(ship);
  if (!suits(fitting, before)) return Result::kDoesNotFit;
  if (std::ranges::find(ship.fittings, fitting.id) != ship.fittings.end()) {
    return Result::kAlreadyFitted;
  }
  if (!has_room(ship)) return Result::kNoRoom;
  const double price = fitting_price(fitting, ship);
  if (state_.materiel < price) return Result::kCannotAfford;
  state_.materiel -= price;
  ship.fittings.push_back(fitting.id);
  // New parts come new. Damage elsewhere stays what it was.
  const ShipClass after = outfitted(ship);
  ship.condition.hull += after.hull - before.hull;
  for (const Gauge gauge : kGauges) {
    ship.condition.gauges[gauge] += after.gauges[gauge] - before.gauges[gauge];
  }
  ship.condition.fighters += after.fighters - before.fighters;
  ship.condition.boarding_craft += after.boarding_craft - before.boarding_craft;
  state_.offers.erase(state_.offers.begin() + static_cast<std::ptrdiff_t>(command.offer));
  return Result::kAccepted;
}

Result Survival::apply(const KeepPrize& command) {
  if (command.prize >= state_.prizes.size()) return Result::kUnknownShip;
  if (state_.ships.size() > static_cast<std::size_t>(content_.tuning.most_ships)) {
    return Result::kFleetFull;
  }
  state_.ships.push_back(std::move(state_.prizes[command.prize]));
  state_.prizes.erase(state_.prizes.begin() + static_cast<std::ptrdiff_t>(command.prize));
  return Result::kAccepted;
}

Result Survival::apply(const SellPrize& command) {
  if (command.prize >= state_.prizes.size()) return Result::kUnknownShip;
  if (state_.ships.size() < 2 && state_.prizes.size() == 1) return Result::kLastShip;
  state_.materiel += sale_price(state_.prizes[command.prize]);
  state_.prizes.erase(state_.prizes.begin() + static_cast<std::ptrdiff_t>(command.prize));
  return Result::kAccepted;
}

Result Survival::apply(const SellShip& command) {
  if (command.ship >= state_.ships.size()) return Result::kUnknownShip;
  if (command.ship == kStation.index) return Result::kNotTheStation;
  if (state_.ships.size() == 2) return Result::kLastShip;
  state_.materiel += sale_price(state_.ships[command.ship]);
  state_.ships.erase(state_.ships.begin() + static_cast<std::ptrdiff_t>(command.ship));
  return Result::kAccepted;
}

Result Survival::apply(const Receive& command) {
  if (command.party >= state_.parties.size()) return Result::kUnknownParty;
  if (state_.ships.size() < 2) return Result::kLastShip;
  while (!state_.prizes.empty()) apply(SellPrize{0});
  Random random(state_.random);
  state_.battle_seed = random.next();
  state_.random = random.state();
  state_.received = command.party;
  state_.phase = Phase::kVisit;
  return Result::kAccepted;
}

// --- Lulls ---

std::vector<std::string> Survival::names_in_use() const {
  std::vector<std::string> names;
  for (const auto* ships : {&state_.ships, &state_.prizes}) {
    for (const HostShip& ship : *ships) names.push_back(ship.name);
  }
  return names;
}

ShipCondition Survival::visitor_condition(const VisitorKind& kind, const ShipClass& type) const {
  ShipCondition condition = mended({}, new_condition(type), kind.condition);
  // Whatever state they are in, they came with some hope and enough craft to leave.
  condition.boarding_craft = type.boarding_craft;
  return condition;
}

void Survival::rest(HostShip& ship) const {
  const ShipClass type = outfitted(ship);
  ShipCondition& now = ship.condition;
  const auto at_least = [](double& value, double least) { value = std::max(value, least); };
  at_least(now.hull, content_.tuning.patched_hull * type.hull);
  for (const Gauge gauge : kMachinery) {
    at_least(now.gauges[gauge], content_.rules.condition.repair_limit * type.gauges[gauge]);
  }
  at_least(now.gauges[Gauge::kCrew], content_.tuning.recruited * type.gauges[Gauge::kCrew]);
  now.gauges[Gauge::kMorale] = type.gauges[Gauge::kMorale];
}

void Survival::prepare_lull(Random& random) {
  state_.phase = Phase::kLull;
  state_.offers.clear();
  std::vector<std::string> goods;
  for (const Fitting& fitting : content_.fittings) goods.push_back(fitting.id);
  while (!goods.empty() &&
         state_.offers.size() < static_cast<std::size_t>(content_.tuning.offers)) {
    const auto chosen = goods.begin() + static_cast<std::ptrdiff_t>(pick(goods.size(), random));
    state_.offers.push_back(*chosen);
    goods.erase(chosen);
  }

  state_.parties.clear();
  std::vector<std::string> taken = names_in_use();
  const auto regular = std::ranges::find_if(content_.visitors, [&](const VisitorKind& kind) {
    return kind.every > 0 && state_.wave % kind.every == 0;
  });
  if (regular != content_.visitors.end()) {
    state_.parties.push_back(gather(*regular, taken, random));
    return;
  }
  std::vector<const VisitorKind*> kinds;
  for (const VisitorKind& kind : content_.visitors) {
    if (kind.every == 0 && kind.from_wave <= state_.wave) kinds.push_back(&kind);
  }
  while (!kinds.empty() &&
         state_.parties.size() < static_cast<std::size_t>(content_.tuning.parties)) {
    const VisitorKind& kind = pick_weighted(kinds, random);
    state_.parties.push_back(gather(kind, taken, random));
    std::erase(kinds, &kind);
  }
}

Party Survival::gather(const VisitorKind& kind, std::vector<std::string>& taken,
                       Random& random) const {
  Party party;
  party.kind = kind.id;
  std::vector<std::string> standard;
  if (!kind.fitting.empty()) standard.push_back(kind.fitting);
  const auto cost = [&](const std::string& id) {
    const ShipClass type = outfitted(id, standard);
    return worth_of(type, visitor_condition(kind, type), content_.rules.points);
  };
  double left = usual_points(state_.wave) * kind.points;
  while (party.ships.size() < static_cast<std::size_t>(content_.tuning.most_visitors)) {
    std::vector<const ClassWeight*> affordable;
    for (const ClassWeight& entry : kind.classes) {
      if (cost(entry.ship_class) <= left) affordable.push_back(&entry);
    }
    // Somebody has to come, even if they are more than was asked for.
    if (affordable.empty() && party.ships.empty()) {
      affordable.push_back(&*std::ranges::min_element(
          kind.classes, {}, [&](const ClassWeight& entry) { return cost(entry.ship_class); }));
    }
    if (affordable.empty()) break;
    const ClassWeight& chosen = pick_weighted(affordable, random);
    std::vector<std::string> names;
    std::ranges::copy_if(content_.visitor_names, std::back_inserter(names),
                         [&](const std::string& name) {
                           return std::ranges::find(taken, name) == taken.end();
                         });
    check(!names.empty(), "there are no names left");
    taken.push_back(names[pick(names.size(), random)]);
    party.ships.push_back({taken.back(), chosen.ship_class, standard, 0});
    left -= cost(chosen.ship_class);
  }

  // Better equipment for whatever is left, which matters once no more ships may come.
  std::vector<std::pair<std::size_t, const Fitting*>> choices;
  for (std::size_t i = 0; i < party.ships.size(); ++i) {
    for (const Fitting& fitting : content_.fittings) {
      if (fitting.id != kind.fitting) choices.emplace_back(i, &fitting);
    }
  }
  while (!choices.empty()) {
    const auto chosen =
        choices.begin() + static_cast<std::ptrdiff_t>(pick(choices.size(), random));
    Visitor& ship = party.ships[chosen->first];
    const Fitting& fitting = *chosen->second;
    choices.erase(chosen);
    const double price = fitting.price * full_points(content_.ship_class(ship.ship_class),
                                                     content_.rules.points);
    if (price > left ||
        ship.fittings.size() >= static_cast<std::size_t>(content_.tuning.most_fittings)) {
      continue;
    }
    ship.fittings.push_back(fitting.id);
    left -= price;
  }

  const std::size_t groups =
      kind.groups == 0 ? party.ships.size()
                       : std::min(party.ships.size(), static_cast<std::size_t>(kind.groups));
  const double first = random.uniform(0.0, kFullTurn);
  for (std::size_t i = 0; i < groups; ++i) {
    const double angle =
        i == 0 ? first
        : kind.around
            ? first + kFullTurn * static_cast<double>(i) / static_cast<double>(groups)
            : random.uniform(0.0, kFullTurn);
    party.groups.push_back(
        {std::fmod(angle, kFullTurn), kind.gap_seconds * static_cast<double>(i)});
  }
  for (std::size_t i = 0; i < party.ships.size(); ++i) party.ships[i].group = i % groups;
  return party;
}

// --- Battles ---

Scenario Survival::scenario() const {
  check(state_.phase == Phase::kVisit, "there are no visitors to receive");
  const Party& party = state_.parties[state_.received];
  const VisitorKind& kind = content_.visitor(party.kind);
  const Tuning& tuning = content_.tuning;

  Scenario scenario;
  scenario.rules = content_.rules;
  scenario.title = "Wave " + std::to_string(state_.wave) + ": " + kind.name;
  scenario.briefing = kind.note;
  scenario.duration_ticks = std::llround(tuning.visiting_seconds / content_.rules.tick_seconds);
  scenario.start_scatter = tuning.start_scatter;
  scenario.bodies = state_.place.bodies;
  scenario.standing = {kind.opinion, 0.0, content_.rules.surrender.neutral};

  const Body& planet = scenario.bodies.front();
  const Vec2 from_planet = state_.place.station - planet.position;
  // Everyone circles the planet in the same direction, so that nobody drifts apart by waiting.
  const auto circling = [&](double radius, double angle) {
    const Vec2 out{std::cos(angle), std::sin(angle)};
    const Vec2 way = left_of(out) * state_.place.turn;
    return std::pair{Motion{planet.position + out * radius,
                            way * circular_orbit_speed(planet.mu, radius)},
                     angle_of(way)};
  };
  for (std::size_t i = 0; i < state_.ships.size(); ++i) {
    const HostShip& ship = state_.ships[i];
    const Post post = i == kStation.index ? Post{} : content_.posts[i - 1];
    const double radius = length(from_planet) + post.out;
    const auto [motion, heading] = circling(
        radius, angle_of(from_planet) + state_.place.turn * post.along / length(from_planet));
    add_ship(scenario, {ship.name, Side::kPlayer, outfitted(ship), motion, heading, 0.0,
                        ship.condition});
  }

  for (std::size_t group = 0; group < party.groups.size(); ++group) {
    const Vec2 middle =
        arrival_point(scenario, party.groups[group].angle, tuning.arrival_share);
    const Vec2 inward = direction(state_.place.station - middle);
    const auto members = std::ranges::count(party.ships, group, &Visitor::group);
    double place = -0.5 * static_cast<double>(members - 1);
    for (const Visitor& ship : party.ships) {
      if (ship.group != group) continue;
      // Side by side, and never so far out that they would leave again at once.
      const Vec2 beside = middle + left_of(inward) * (tuning.arrival_spacing * place++);
      const Vec2 at = safe_goal(pull_inside(scenario.bodies, beside, tuning.arrival_share),
                                scenario.bodies, content_.rules.flight);
      const ShipClass type = outfitted(ship.ship_class, ship.fittings);
      add_ship(scenario, {ship.name, Side::kEnemy, type,
                          {at, inward * tuning.arrival_speed},
                          heading_to(at, state_.place.station),
                          party.groups[group].arrives_seconds, visitor_condition(kind, type)});
    }
  }

  // Raiders go for whatever the objective protects, and hunters for ships. See ScenarioRunner.
  Objective objective;
  if (kind.aim == Aim::kStation) {
    objective.kind = ObjectiveKind::kProtect;
    objective.target = kStation;
    objective.until_seconds = tuning.visiting_seconds;
  } else {
    objective.kind = ObjectiveKind::kDefeat;
  }
  scenario.objective = objective;
  return scenario;
}

Report Survival::conclude(const Battle& battle) {
  check(state_.phase == Phase::kVisit, "there are no visitors to receive");
  const VisitorKind& kind = content_.visitor(state_.parties[state_.received].kind);
  const Tuning& tuning = content_.tuning;
  Report report;
  report.status = visit_status(battle, tuning.visiting_seconds);
  check(report.status != VisitStatus::kUnderway, "the visitors have not left yet");
  const bool survived = report.status != VisitStatus::kLost;

  std::vector<HostShip> fleet;
  const BattleResult result = battle_result(battle);
  for (std::size_t i = 0; i < result.ships.size(); ++i) {
    const ShipResult& ship = result.ships[i];
    ShipReport entry{ship.name, ship.ship_class, ship.side, Fate::kSafe};
    const bool working = ship.status == ShipStatus::kActive || ship.status == ShipStatus::kDeparted;
    if (ship.side == Side::kPlayer) {
      HostShip own = state_.ships[i];  // They came first, in the same order.
      own.condition = ship.condition;
      // With the visitors gone, only a ship that they could sail away is out of reach.
      const bool taken = ship.status == ShipStatus::kSeized &&
                         (ship.can_sail || report.status == VisitStatus::kOutlasted);
      if (ship.status == ShipStatus::kDestroyed || ship.air_lost || ship.deserted || taken) {
        entry.fate = Fate::kLost;
        ++state_.tally.lost;
      } else {
        if (!working) entry.fate = Fate::kRecovered;
        rest(own);
        fleet.push_back(std::move(own));
      }
    } else if (working || ship.status == ShipStatus::kNotArrived) {
      entry.fate = Fate::kEscaped;
    } else {
      // By name, because they arrive group by group. No two ships in a battle share one.
      const auto& visitors = state_.parties[state_.received].ships;
      const auto visitor = std::ranges::find(visitors, ship.name, &Visitor::name);
      check(visitor != visitors.end(), "that was another battle");
      HostShip prize{ship.name, visitor->ship_class, visitor->fittings, ship.condition};
      const double value = full_worth(prize);
      ++state_.tally.beaten;
      state_.tally.points += value;
      if (ship.status == ShipStatus::kSeized && !ship.air_lost) {
        entry.fate = Fate::kPrize;
        ++state_.tally.seized;
        const ShipClass type = outfitted(prize);
        double& crew = prize.condition.gauges[Gauge::kCrew];
        crew = std::min(crew, tuning.prize_crew * type.gauges[Gauge::kCrew]);
        if (survived) {
          rest(prize);
          state_.prizes.push_back(std::move(prize));
        }
      } else {
        entry.fate = Fate::kSalvaged;
        report.salvage +=
            value * kind.pay *
            (ship.status == ShipStatus::kDestroyed ? tuning.debris : tuning.wreck);
      }
    }
    report.ships.push_back(std::move(entry));
  }

  state_.ships = std::move(fleet);
  if (!survived || (state_.ships.size() < 2 && state_.prizes.empty())) {
    report.status = VisitStatus::kLost;
    report.salvage = 0.0;
    state_.phase = Phase::kOver;
    state_.parties.clear();
    state_.offers.clear();
    state_.prizes.clear();
    return report;
  }
  report.wage = tuning.wage * kind.pay;
  state_.materiel += report.wage + report.salvage;
  ++state_.wave;
  Random random(state_.random);
  prepare_lull(random);
  state_.random = random.state();
  return report;
}

}  // namespace sim::survival
