#include "tools/automatic_host.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

#include "sim/fleet/scenario_runner.hpp"

namespace {

namespace survival = sim::survival;
using survival::Result;

// Equips whichever ship is worth the most, as long as anything can be bought.
void buy_fittings(survival::Survival& run) {
  for (bool bought = true; bought;) {
    bought = false;
    for (std::size_t offer = 0; offer < run.state().offers.size() && !bought; ++offer) {
      for (std::size_t ship = 1; ship < run.state().ships.size() && !bought; ++ship) {
        bought = run.submit(survival::Fit{offer, ship}) == Result::kAccepted;
      }
    }
  }
}

}  // namespace

std::span<const HostStrategy> host_strategies() {
  static const std::array<HostStrategy, 5> kStrategies{{
      {"careful", "Repairs everything, then hires and buys", 0.98, true, true, false},
      {"builder", "Repairs only bad damage before hiring and buying", 0.5, true, true, false},
      {"mender", "Repairs, but never hires, buys or keeps a prize", 0.98, false, false, false},
      {"greedy", "Like careful, but lets in whoever pays more", 0.98, true, true, true},
      {"idle", "Never spends anything", 0.0, false, false, false},
  }};
  return kStrategies;
}

void spend_lull(survival::Survival& run, const HostStrategy& strategy) {
  while (!run.state().prizes.empty()) {
    if (strategy.keeps_prizes && run.submit(survival::KeepPrize{0}) == Result::kAccepted) continue;
    if (run.submit(survival::SellPrize{0}) != Result::kAccepted) {
      run.submit(survival::KeepPrize{0});
    }
  }
  const auto repair_below = [&](double share) {
    for (std::size_t i = 0; i < run.state().ships.size(); ++i) {
      const survival::HostShip& ship = run.state().ships[i];
      if (run.worth(ship) < share * run.full_worth(ship)) run.submit(survival::Repair{i});
    }
  };
  repair_below(strategy.repair_first);
  if (strategy.buys) {
    while (run.submit(survival::Hire{}) == Result::kAccepted) {
    }
    buy_fittings(run);
  }
  if (strategy.repair_first > 0.0) repair_below(1.0);

  const auto& parties = run.state().parties;
  const auto best = std::ranges::max_element(
      parties, {}, [&](const survival::Party& party) {
        return strategy.greedy ? run.content().visitor(party.kind).pay : -run.worth(party);
      });
  run.submit(survival::Receive{static_cast<std::size_t>(best - parties.begin())});
}

Visit play_visit(survival::Survival& run, const sim::CommanderRules& visitors) {
  sim::ScenarioRunner runner(run.scenario(), sim::Random(run.state().battle_seed),
                             sim::PlayerControl::kAutomatic, sim::Tactic::kStandard, visitors);
  const double limit = run.content().tuning.visiting_seconds;
  const auto done = [&] {
    // Boarders who are already aboard may finish.
    return survival::visit_over(runner.battle(), limit) ||
           (survival::visit_status(runner.battle(), limit) == survival::VisitStatus::kCleared &&
            runner.battle().boarding_parties().empty());
  };
  while (!done()) runner.step();
  Visit visit;
  visit.seconds = runner.battle().seconds();
  visit.station_lost = !runner.battle().ships().front().active();
  visit.report = run.conclude(runner.battle());
  return visit;
}

EndlessVisit play_endless(const survival::Content& content, const survival::Place& place,
                          const sim::CommanderRules& visitors, std::uint64_t seed,
                          double most_seconds) {
  sim::Random random(seed);
  survival::Endless endless(content, place, sim::Random(random.next()));
  sim::ScenarioRunner runner(endless.scenario(), sim::Random(random.next()),
                             sim::PlayerControl::kAutomatic, sim::Tactic::kStandard,
                             survival::tireless(visitors));
  EndlessVisit visit;
  const sim::Battle& battle = runner.battle();
  while (!survival::has_fallen(battle) && battle.seconds() < most_seconds) {
    endless.update(runner);
    if (endless.groups() > visit.groups) {
      visit.groups = endless.groups();
      visit.group_seconds.push_back(battle.seconds());
      double points = 0.0;
      for (std::size_t i = 0; i < battle.ships().size(); ++i) {
        if (battle.ships()[i].side == sim::Side::kEnemy) points += battle.points({i});
      }
      visit.group_points.push_back(points);
    }
    runner.step();
    visit.most_present = std::max(visit.most_present, survival::tally(battle).present);
  }
  visit.seconds = battle.seconds();
  visit.tally = survival::tally(battle);
  visit.station_lost = !battle.ships().front().active() || battle.ships().front().air_lost;
  return visit;
}
