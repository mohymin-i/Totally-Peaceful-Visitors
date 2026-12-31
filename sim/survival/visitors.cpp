#include "sim/survival/visitors.hpp"

#include <cmath>
#include <numbers>
#include <utility>

#include "sim/fleet/condition.hpp"
#include "sim/fleet/flight.hpp"
#include "sim/fleet/points.hpp"

namespace sim::survival {
namespace {

constexpr double kFullTurn = 2.0 * std::numbers::pi;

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

// Where to appear when coming from a direction: just inside the boundary and clear of any moon.
Vec2 arrival_point(const Place& place, double angle, double share) {
  constexpr int kPoints = 360;
  const auto outline = boundary_outline(place.bodies, kPoints);
  const auto index = static_cast<int>(std::lround(angle / kFullTurn * kPoints)) % kPoints;
  return pull_inside(place.bodies,
                     outline[static_cast<std::size_t>((index + kPoints) % kPoints)], share);
}

// A name that nobody has yet. Once all are taken, they begin again with a number.
std::string free_name(const std::vector<std::string>& names, const std::vector<std::string>& taken,
                      Random& random) {
  for (int round = 1;; ++round) {
    std::vector<std::string> left;
    for (const std::string& name : names) {
      const std::string full = round == 1 ? name : name + " " + std::to_string(round);
      if (std::ranges::find(taken, full) == taken.end()) left.push_back(full);
    }
    if (!left.empty()) return left[pick(left.size(), random)];
  }
}

}  // namespace

std::size_t pick(std::size_t count, Random& random) {
  return std::min(count - 1,
                  static_cast<std::size_t>(random.uniform(0.0, static_cast<double>(count))));
}

ShipClass outfitted(const Content& content, const std::string& ship_class,
                    std::span<const std::string> fittings) {
  ShipClass type = content.ship_class(ship_class);
  for (const std::string& id : fittings) {
    for (const auto& [stat, value] : content.fitting(id).changes) change(type, stat, value);
  }
  return type;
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

ShipCondition visitor_condition(const VisitorKind& kind, const ShipClass& type) {
  ShipCondition condition = mended({}, new_condition(type), kind.condition);
  // Whatever state they are in, they came with some hope and enough craft to leave.
  condition.boarding_craft = type.boarding_craft;
  return condition;
}

Party gather(const Content& content, const VisitorKind& kind, const PartyLimits& limits,
             std::vector<std::string>& taken, Random& random) {
  Party party;
  party.kind = kind.id;
  std::vector<std::string> standard;
  if (!kind.fitting.empty()) standard.push_back(kind.fitting);
  const auto cost = [&](const std::string& id) {
    const ShipClass type = outfitted(content, id, standard);
    return worth_of(type, visitor_condition(kind, type), content.rules.points);
  };
  double left = limits.points;
  while (party.ships.size() < static_cast<std::size_t>(limits.most_ships)) {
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
    taken.push_back(free_name(content.visitor_names, taken, random));
    party.ships.push_back({taken.back(), chosen.ship_class, standard, 0});
    left -= cost(chosen.ship_class);
  }

  // Better equipment for whatever is left, which matters once no more ships may come.
  std::vector<std::pair<std::size_t, const Fitting*>> choices;
  for (std::size_t i = 0; i < party.ships.size(); ++i) {
    for (const Fitting& fitting : content.fittings) {
      if (fitting.id != kind.fitting) choices.emplace_back(i, &fitting);
    }
  }
  while (!choices.empty()) {
    const auto chosen =
        choices.begin() + static_cast<std::ptrdiff_t>(pick(choices.size(), random));
    Visitor& ship = party.ships[chosen->first];
    const Fitting& fitting = *chosen->second;
    choices.erase(chosen);
    const double price = fitting.price * full_points(content.ship_class(ship.ship_class),
                                                     content.rules.points);
    if (price > left ||
        ship.fittings.size() >= static_cast<std::size_t>(limits.most_fittings)) {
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

Scenario receiving(const Content& content, const Place& place, std::span<const HostShip> ships) {
  Scenario scenario;
  scenario.rules = content.rules;
  scenario.start_scatter = content.tuning.start_scatter;
  scenario.bodies = place.bodies;

  const Body& planet = scenario.bodies.front();
  const Vec2 from_planet = place.station - planet.position;
  // Everyone circles the planet in the same direction, so that nobody drifts apart by waiting.
  const auto circling = [&](double radius, double angle) {
    const Vec2 out{std::cos(angle), std::sin(angle)};
    const Vec2 way = left_of(out) * place.turn;
    return std::pair{Motion{planet.position + out * radius,
                            way * circular_orbit_speed(planet.mu, radius)},
                     angle_of(way)};
  };
  for (std::size_t i = 0; i < ships.size(); ++i) {
    const HostShip& ship = ships[i];
    const Post post = i == kStation.index ? Post{} : content.posts[i - 1];
    const double radius = length(from_planet) + post.out;
    const auto [motion, heading] = circling(
        radius, angle_of(from_planet) + place.turn * post.along / length(from_planet));
    const ShipClass type = outfitted(content, ship.ship_class, ship.fittings);
    add_ship(scenario, {ship.name, Side::kPlayer, type, motion, heading, 0.0, ship.condition});
  }
  return scenario;
}

std::vector<ShipSetup> arrivals(const Content& content, const Place& place, const Party& party) {
  const VisitorKind& kind = content.visitor(party.kind);
  const Tuning& tuning = content.tuning;
  std::vector<ShipSetup> setups;
  for (std::size_t group = 0; group < party.groups.size(); ++group) {
    const Vec2 middle = arrival_point(place, party.groups[group].angle, tuning.arrival_share);
    const Vec2 inward = direction(place.station - middle);
    const auto members = std::ranges::count(party.ships, group, &Visitor::group);
    double beside = -0.5 * static_cast<double>(members - 1);
    for (const Visitor& ship : party.ships) {
      if (ship.group != group) continue;
      // Side by side, and never so far out that they would leave again at once.
      const Vec2 wanted = middle + left_of(inward) * (tuning.arrival_spacing * beside++);
      const Vec2 at = safe_goal(pull_inside(place.bodies, wanted, tuning.arrival_share),
                                place.bodies, content.rules.flight);
      const ShipClass type = outfitted(content, ship.ship_class, ship.fittings);
      setups.push_back({ship.name, Side::kEnemy, type, {at, inward * tuning.arrival_speed},
                        angle_of(place.station - at), party.groups[group].arrives_seconds,
                        visitor_condition(kind, type)});
    }
  }
  return setups;
}

}  // namespace sim::survival
