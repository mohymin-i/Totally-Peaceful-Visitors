#include "sim/survival/survival.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

#include "sim/fleet/condition.hpp"
#include "sim/fleet/points.hpp"

namespace sim::survival {
namespace {

// Less than this is not worth a repair crew.
constexpr double kNothing = 0.01;

// Stations have neither engines nor anywhere to send a boarding party.
bool suits(const Fitting& fitting, const ShipClass& type) {
  return type.max_acceleration > 0.0 ||
         std::ranges::none_of(fitting.changes, [](const auto& change) {
           return change.first == Stat::kEngines || change.first == Stat::kBoardingCraft;
         });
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
  return survival::outfitted(content_, ship_class, fittings);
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
  const auto limits = [&](const VisitorKind& kind) {
    return PartyLimits{usual_points(state_.wave) * kind.points, content_.tuning.most_visitors,
                       content_.tuning.most_fittings};
  };
  const auto regular = std::ranges::find_if(content_.visitors, [&](const VisitorKind& kind) {
    return kind.every > 0 && state_.wave % kind.every == 0;
  });
  if (regular != content_.visitors.end()) {
    state_.parties.push_back(gather(content_, *regular, limits(*regular), taken, random));
    return;
  }
  std::vector<const VisitorKind*> kinds;
  for (const VisitorKind& kind : content_.visitors) {
    if (kind.every == 0 && kind.from_wave <= state_.wave) kinds.push_back(&kind);
  }
  while (!kinds.empty() &&
         state_.parties.size() < static_cast<std::size_t>(content_.tuning.parties)) {
    const VisitorKind& kind = pick_weighted(kinds, random);
    state_.parties.push_back(gather(content_, kind, limits(kind), taken, random));
    std::erase(kinds, &kind);
  }
}

// --- Battles ---

Scenario Survival::scenario() const {
  check(state_.phase == Phase::kVisit, "there are no visitors to receive");
  const Party& party = state_.parties[state_.received];
  const VisitorKind& kind = content_.visitor(party.kind);
  const Tuning& tuning = content_.tuning;

  Scenario scenario = receiving(content_, state_.place, state_.ships);
  scenario.title = "Wave " + std::to_string(state_.wave) + ": " + kind.name;
  scenario.briefing = kind.note;
  scenario.duration_ticks = std::llround(tuning.visiting_seconds / content_.rules.tick_seconds);
  scenario.standing = {kind.opinion, 0.0, content_.rules.surrender.neutral};
  for (const ShipSetup& ship : arrivals(content_, state_.place, party)) add_ship(scenario, ship);

  // Raiders go for whatever the objective protects, and hunters for ships. See ScenarioRunner.
  Objective objective;
  objective.must_withdraw = true;  // A visit ends by its own rules. See visit_over().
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
