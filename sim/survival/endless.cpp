#include "sim/survival/endless.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "sim/fleet/condition.hpp"

namespace sim::survival {
namespace {

// Longer than any automatic player lasts. Only keeps a run without a player from going on forever.
constexpr double kLongestTrial = 4.0 * 3600.0;

}  // namespace

Endless::Endless(Content content, Place place, Random random)
    : content_(std::move(content)), place_(std::move(place)), random_(random) {
  names_.push_back(place_.name);
  for (const FirstShip& ship : content_.first_ships) names_.push_back(ship.name);
}

Scenario Endless::scenario() const {
  std::vector<HostShip> ships;
  const auto add = [&](const std::string& name, const std::string& ship_class) {
    ships.push_back({name, ship_class, {}, new_condition(content_.ship_class(ship_class))});
  };
  add(place_.name, content_.station_class);
  for (const FirstShip& ship : content_.first_ships) add(ship.name, ship.ship_class);

  Scenario scenario = receiving(content_, place_, ships);
  scenario.title = "Endless visit";
  scenario.briefing = content_.endless.briefing;
  scenario.duration_ticks = std::llround(kLongestTrial / content_.rules.tick_seconds);
  scenario.standing = {0.0, 0.0, content_.rules.surrender.neutral};
  // It cannot be met, only lost.
  Objective objective;
  objective.must_withdraw = true;  // It ends when the station falls, and not before.
  objective.kind = ObjectiveKind::kProtect;
  objective.target = kStation;
  objective.until_seconds = std::numeric_limits<double>::infinity();
  scenario.objective = objective;
  return scenario;
}

PartyLimits Endless::limits(int group) const {
  const EndlessTuning& tuning = content_.endless;
  const double ships = 1.0 + tuning.more_ships * (group - 1);
  return {tuning.first_points * std::pow(tuning.growth, group - 1),
          static_cast<int>(std::min<double>(tuning.most_ships, std::floor(ships))),
          tuning.most_fittings};
}

double Endless::gap_seconds(int group) const {
  const EndlessTuning& tuning = content_.endless;
  return std::max(tuning.least_gap_seconds,
                  tuning.gap_seconds * std::pow(tuning.gap_shrink, group - 1));
}

const VisitorKind& Endless::choose_kind(int group) {
  std::vector<const VisitorKind*> kinds;
  for (const std::string& id : content_.endless.visitors) {
    const VisitorKind& kind = content_.visitor(id);
    if (kind.every > 0 && group % kind.every == 0) return kind;
    if (kind.every == 0 && kind.from_wave <= group) kinds.push_back(&kind);
  }
  return pick_weighted(kinds, random_);
}

void Endless::update(ScenarioRunner& runner) {
  const Battle& battle = runner.battle();
  const auto around = std::ranges::count_if(battle.ships(), [](const Ship& ship) {
    return ship.side == Side::kEnemy && (ship.active() || ship.status == ShipStatus::kNotArrived);
  });
  if (around > 0 && battle.seconds() < next_seconds_) return;
  PartyLimits next = limits(groups_ + 1);
  if (around + next.most_ships > content_.endless.most_present) return;

  ++groups_;
  const VisitorKind& kind = choose_kind(groups_);
  next.points *= kind.points;
  last_group_ = gather(content_, kind, next, names_, random_);
  double due = battle.seconds() + content_.endless.warning_seconds;
  for (ShipSetup ship : arrivals(content_, place_, last_group_)) {
    ship.arrives_at_seconds += due;
    due += content_.endless.stagger_seconds;
    runner.send_enemy(ship, kind.aim == Aim::kStation ? Plan::kRaid : Plan::kHunt);
  }
  next_seconds_ = battle.seconds() + gap_seconds(groups_);
}

bool has_fallen(const Battle& battle) {
  const Ship& station = battle.ship(kStation);
  return !station.active() || station.air_lost || battle.finished();
}

EndlessTally tally(const Battle& battle) {
  EndlessTally result;
  for (const Ship& ship : battle.ships()) {
    if (ship.side != Side::kEnemy || ship.status == ShipStatus::kNotArrived) continue;
    if (ship.active()) {
      ++result.present;
    } else if (ship.status == ShipStatus::kDeparted) {
      ++result.driven_off;
    } else {
      ++result.beaten;
      if (ship.status == ShipStatus::kSeized) ++result.seized;
    }
  }
  return result;
}

CommanderRules tireless(CommanderRules rules) {
  rules.withdraw_power = 0.0;
  rules.leave_seconds = std::numeric_limits<double>::infinity();
  rules.give_up_seconds = std::numeric_limits<double>::infinity();
  return rules;
}

}  // namespace sim::survival
