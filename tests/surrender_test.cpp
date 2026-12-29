// Crews that give up or mutiny, and what captors do with those at their mercy.

#include "sim/fleet/surrender.hpp"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/commander.hpp"
#include "sim/fleet/gunnery.hpp"
#include "tests/duel.hpp"

namespace {

using Catch::Approx;
using duel::kFlankOn;
using duel::kShooter;
using duel::kTarget;
using duel::run_seconds;
using duel::run_until;
using sim::CommandResult;
using sim::EventKind;
using sim::Gauge;
using sim::ShipStatus;
using sim::Side;
using sim::Unrest;

// A target whose morale breaks at the first hit.
sim::Scenario shaken() {
  sim::Scenario scenario = duel::side_by_side(kFlankOn);
  duel::make_fragile(scenario, Gauge::kMorale);
  return scenario;
}

// The same with the player's ship as the target, and factions that think this much of the player.
sim::Scenario shaken_player(double reputation) {
  sim::Scenario scenario = shaken();
  std::swap(scenario.ships[kShooter.index].side, scenario.ships[kTarget.index].side);
  scenario.standing.reputation = reputation;
  return scenario;
}

// Two unarmed ships close enough to board each other at any time.
sim::Scenario alongside() {
  sim::Scenario scenario = duel::side_by_side(kFlankOn);
  scenario.ships[kShooter.index].ship_class.batteries.clear();
  scenario.ships[kTarget.index].motion.position = {-120.0, 5.0};
  scenario.rules.boarding.max_target_power = 1.0;
  scenario.rules.boarding.duration_seconds = 1.0;
  return scenario;
}

// Steps until the event happens, and says whether it did.
bool run_until_event(sim::Battle& battle, EventKind kind, double limit) {
  const double end = battle.seconds() + limit;
  while (battle.seconds() < end) {
    battle.step();
    if (std::ranges::any_of(battle.events(),
                            [&](const sim::Event& event) { return event.kind == kind; })) {
      return true;
    }
  }
  return false;
}

sim::Battle in_mutiny(sim::Scenario scenario, std::uint64_t seed) {
  sim::Battle battle(scenario, sim::Random(seed));
  REQUIRE(run_until_event(battle, EventKind::kMutiny, 300.0));
  return battle;
}

}  // namespace

TEST_CASE("a broken crew surrenders after a warning, and guns spare it") {
  sim::Battle battle(shaken(), sim::Random(1));
  REQUIRE(run_until_event(battle, EventKind::kWavering, 300.0));
  const double warned = battle.seconds();
  REQUIRE(run_until_event(battle, EventKind::kSurrendered, 100.0));
  const sim::Ship& target = battle.ship(kTarget);
  CHECK(battle.seconds() - warned ==
        Approx(battle.rules().surrender.warning_seconds).margin(0.2));
  CHECK(target.status == ShipStatus::kSurrendered);
  CHECK(target.under_control());  // Someone still keeps it out of the planet.
  CHECK(battle.points(kTarget) == 0.0);

  const double hull = target.hull;
  run_seconds(battle, 60.0);
  CHECK(target.hull == hull);
  CHECK(battle.standing().opinion == 0.0);
  // There is no way back.
  CHECK(battle.submit(sim::ClearOrder{kTarget}) == CommandResult::kShipNotInAction);
  CHECK(battle.submit(sim::Surrender{kTarget}) == CommandResult::kShipNotInAction);
}

TEST_CASE("a wavering crew that is left in peace takes heart again") {
  sim::Battle battle = duel::after_failure(shaken(), Gauge::kMorale);
  // The shooter has moved off, so the warning stops running out and morale comes back.
  CHECK(battle.ship(kTarget).unrest == Unrest::kWavering);
  REQUIRE(run_until_event(battle, EventKind::kSteadied, 600.0));
  CHECK(battle.ship(kTarget).unrest == Unrest::kNone);
  CHECK(battle.ship(kTarget).gauge_fraction(Gauge::kMorale) ==
        Approx(battle.rules().people.rally_share).margin(0.05));
  CHECK(battle.ship(kTarget).active());
}

TEST_CASE("a ship can be ordered to surrender") {
  sim::Battle battle(alongside(), sim::Random(1));
  REQUIRE(battle.submit(sim::Surrender{kShooter}) == CommandResult::kAccepted);
  CHECK(battle.ship(kShooter).status == ShipStatus::kSurrendered);
  CHECK(battle.finished());  // Nobody is left to fight.
  battle.step();
  CHECK(battle.events().front().kind == EventKind::kSurrendered);
}

TEST_CASE("a surrendered ship counts as disabled until it is secured, and then as seized") {
  sim::Scenario scenario = alongside();
  scenario.objective = sim::Objective{};
  scenario.objective->kind = sim::ObjectiveKind::kDefeat;
  sim::Battle battle(scenario, sim::Random(1));
  const sim::ScoreRules& rules = scenario.rules.score;
  const double per_ship = rules.enemy_losses + rules.own_losses;
  battle.submit(sim::Surrender{kTarget});
  CHECK(battle.objective_met());
  CHECK(battle.score() == Approx(rules.objective + per_ship * rules.disabled));
  CHECK(boarding_odds(battle.ship(kTarget), battle.rules()) == 1.0);
  REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
  run_seconds(battle, 2.0);
  CHECK(battle.ship(kTarget).status == ShipStatus::kSeized);
  CHECK(battle.score() == Approx(rules.objective + per_ship * rules.seized));
}

TEST_CASE("a target that has surrendered counts as taken") {
  sim::Scenario scenario = alongside();
  scenario.objective = sim::Objective{};
  scenario.objective->kind = sim::ObjectiveKind::kTake;
  scenario.objective->target = kTarget;
  scenario.objective->hold_radius = 20.0;
  scenario.objective->hold_seconds = 10.0;
  sim::Battle battle(scenario, sim::Random(1));
  battle.submit(sim::Surrender{kTarget});
  CHECK(battle.target_taken());
  run_seconds(battle, 11.0);
  CHECK(battle.objective_met());
}

TEST_CASE("refusing quarter keeps the guns firing, at the price of the enemy's opinion") {
  sim::Battle battle(duel::side_by_side(kFlankOn), sim::Random(1));
  battle.submit(sim::Surrender{kTarget});
  // Nobody fires on a surrendered ship by mistake.
  CHECK(battle.submit(sim::SetTarget{kShooter, kTarget}) == CommandResult::kHasSurrendered);
  run_seconds(battle, 60.0);
  REQUIRE(battle.ship(kTarget).hull_fraction() == 1.0);

  REQUIRE(battle.submit(sim::SetQuarter{kShooter, false}) == CommandResult::kAccepted);
  CHECK(battle.standing().opinion == 0.0);  // Only acts count.
  REQUIRE(run_until_event(battle, EventKind::kQuarterRefused, 60.0));
  CHECK(battle.ship(kTarget).betrayed);
  CHECK(battle.submit(sim::SetTarget{kShooter, kTarget}) == CommandResult::kAccepted);
  run_until(battle, 1000.0, [&] { return !battle.ship(kTarget).present(); });
  CHECK(battle.ship(kTarget).status == ShipStatus::kDestroyed);
  // Once for each ship, however many shots it takes.
  CHECK(battle.standing().opinion == -battle.rules().surrender.refused_opinion);
}

TEST_CASE("giving quarter again calls off the guns") {
  sim::Battle battle(duel::side_by_side(kFlankOn), sim::Random(1));
  battle.submit(sim::Surrender{kTarget});
  battle.submit(sim::SetQuarter{kShooter, false});
  battle.submit(sim::SetTarget{kShooter, kTarget});
  battle.submit(sim::SetQuarter{kShooter, true});
  CHECK_FALSE(battle.ship(kShooter).target);
  run_seconds(battle, 60.0);
  CHECK(battle.ship(kTarget).hull_fraction() == 1.0);
}

TEST_CASE("the treatment of captured crews depends on the captor and on surrender") {
  const auto taken = [](bool surrenders, bool quarter) {
    sim::Scenario scenario = alongside();
    scenario.rules.boarding.min_odds = 1.0;
    scenario.rules.boarding.max_odds = 1.0;
    sim::Battle battle(scenario, sim::Random(1));
    battle.submit(sim::SetQuarter{kShooter, quarter});
    if (surrenders) battle.submit(sim::Surrender{kTarget});
    REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
    run_seconds(battle, 2.0);
    REQUIRE(battle.ship(kTarget).status == ShipStatus::kSeized);
    return std::pair(battle.ship(kTarget).captives, battle.standing().opinion);
  };
  const sim::Scenario scenario = alongside();
  const double crew = scenario.ships[kTarget.index].ship_class.crew;
  const sim::SurrenderRules& rules = scenario.rules.surrender;
  CHECK(taken(false, true).first == Approx(crew * rules.neutral.custody));
  CHECK(taken(false, true).second == 0.0);
  CHECK(taken(true, true).first == Approx(crew));
  CHECK(taken(true, true).second == rules.spared_opinion);
  CHECK(taken(false, false).first == 0.0);
  CHECK(taken(true, false).first == 0.0);
  CHECK(taken(true, false).second == -rules.refused_opinion);
}

TEST_CASE("ruthless boarders kill more people even when they lose") {
  const auto crew_left = [](bool quarter) {
    sim::Scenario scenario = alongside();
    scenario.rules.boarding.min_odds = 0.0;
    scenario.rules.boarding.max_odds = 0.0;
    sim::Battle battle(scenario, sim::Random(1));
    battle.submit(sim::SetQuarter{kShooter, quarter});
    battle.submit(sim::SendBoardingParty{kShooter, kTarget});
    REQUIRE(run_until_event(battle, EventKind::kBoardingLost, 5.0));
    return battle.ship(kTarget).gauge_fraction(Gauge::kCrew);
  };
  const double killed = alongside().rules.boarding.crew_killed;
  CHECK(crew_left(true) == Approx(1.0 - killed));
  CHECK(crew_left(false) == Approx(1.0 - 2.0 * killed));
}

TEST_CASE("crews mutiny only below a reputation of -50") {
  const auto ending = [](double reputation) {
    sim::Battle battle(shaken_player(reputation), sim::Random(1));
    run_until(battle, 300.0, [&] {
      return !battle.ship(kTarget).active() || battle.ship(kTarget).unrest == Unrest::kMutiny;
    });
    return battle.ship(kTarget).status;
  };
  CHECK(ending(-50.0) == ShipStatus::kSurrendered);
  CHECK(ending(-51.0) == ShipStatus::kActive);  // Still fighting over the ship.
  // What the factions think says nothing about crews of the enemy.
  sim::Scenario scenario = shaken();
  scenario.standing.reputation = -100.0;
  sim::Battle battle(scenario, sim::Random(1));
  CHECK(run_until_event(battle, EventKind::kSurrendered, 300.0));
}

TEST_CASE("a mutiny silences the guns and can be put down once") {
  sim::Scenario scenario = shaken_player(-60.0);
  scenario.ships[kTarget.index].ship_class.batteries =
      scenario.ships[kShooter.index].ship_class.batteries;
  scenario.ships[kShooter.index].ship_class.hull = 1e9;
  scenario.rules.surrender.max_quell_odds = 1.0;
  scenario.rules.surrender.mutineer_strength = 1e-9;
  sim::Battle calm(scenario, sim::Random(1));
  CHECK(calm.submit(sim::QuellMutiny{kTarget}) == CommandResult::kNoMutiny);

  sim::Battle battle = in_mutiny(scenario, 1);
  const auto target_fires = [&](double seconds) {
    const double end = battle.seconds() + seconds;
    bool fired = false;
    while (battle.seconds() < end) {
      battle.step();
      for (const sim::Event& event : battle.events()) {
        fired = fired || (event.kind == EventKind::kSalvo && event.ship == kTarget);
      }
    }
    return fired;
  };
  CHECK_FALSE(target_fires(20.0));
  const double crew = battle.ship(kTarget).gauge_fraction(Gauge::kCrew);
  const double defenders = battle.ship(kTarget).gauge_fraction(Gauge::kDefenders);
  REQUIRE(battle.submit(sim::QuellMutiny{kTarget}) == CommandResult::kAccepted);
  const sim::Ship& target = battle.ship(kTarget);
  const sim::SurrenderRules& rules = battle.rules().surrender;
  REQUIRE(target.active());
  CHECK(target.unrest == Unrest::kNone);
  CHECK(target.gauge_fraction(Gauge::kCrew) == Approx(crew - rules.quell_crew_lost));
  CHECK(target.gauge_fraction(Gauge::kDefenders) == Approx(defenders - rules.quell_defenders_lost));
  CHECK(target.gauge_fraction(Gauge::kMorale) == Approx(rules.quelled_morale));
  CHECK(battle.submit(sim::QuellMutiny{kTarget}) == CommandResult::kNoMutiny);
  CHECK(target_fires(20.0));
}

TEST_CASE("the measured results of mutinies match the rules and the displayed odds") {
  sim::Scenario scenario = shaken_player(-60.0);
  scenario.rules.surrender.warning_seconds = 0.1;
  scenario.rules.surrender.mutiny_seconds = 0.2;
  constexpr int kMutinies = 2000;
  int quelled = 0;
  int for_battle = 0;
  int for_good = 0;
  int defected = 0;
  double odds = 0.0;
  for (int i = 0; i < kMutinies; ++i) {
    sim::Battle battle = in_mutiny(scenario, static_cast<std::uint64_t>(i));
    const sim::Ship& target = battle.ship(kTarget);
    sim::Battle ignored = battle;
    odds = quell_odds(target, battle.rules().surrender);
    battle.submit(sim::QuellMutiny{kTarget});
    quelled += target.active() ? 1 : 0;

    REQUIRE(run_until_event(ignored, EventKind::kMutinyLost, 5.0));
    const sim::Ship& lost = ignored.ship(kTarget);
    for_battle += lost.status == ShipStatus::kMutinied && !lost.deserted ? 1 : 0;
    for_good += lost.status == ShipStatus::kMutinied && lost.deserted ? 1 : 0;
    defected += lost.status == ShipStatus::kSeized ? 1 : 0;
  }
  const auto share = [](int count) { return static_cast<double>(count) / kMutinies; };
  CHECK(odds > 0.5);
  CHECK(std::abs(share(quelled) - odds) < 0.04);
  CHECK(std::abs(share(for_battle) - 0.75) < 0.04);
  CHECK(std::abs(share(for_good) - 0.15) < 0.03);
  CHECK(std::abs(share(defected) - 0.10) < 0.03);
}

TEST_CASE("the odds against a mutiny depend on who is left") {
  const sim::Scenario scenario = shaken();
  const sim::SurrenderRules& rules = scenario.rules.surrender;
  const sim::Ship full = sim::Battle(scenario, sim::Random(1)).ship(kTarget);
  sim::Ship fewer_defenders = full;
  fewer_defenders.gauges[Gauge::kDefenders] *= 0.4;
  sim::Ship fewer_crew = full;
  fewer_crew.gauges[Gauge::kCrew] *= 0.4;
  CHECK(quell_odds(fewer_defenders, rules) < quell_odds(full, rules));
  CHECK(quell_odds(fewer_crew, rules) > quell_odds(full, rules));
  fewer_defenders.gauges[Gauge::kDefenders] = 0.0;
  CHECK(quell_odds(fewer_defenders, rules) == 0.0);
}

TEST_CASE("enemies who expect mercy give up sooner, and those who expect none fight on") {
  const sim::SurrenderRules rules = shaken().rules.surrender;
  const auto standing = [&](double opinion) {
    return sim::Standing{opinion, 0.0, rules.neutral};
  };
  CHECK(giving_up_share(Side::kEnemy, standing(0.0), rules) == 0.0);
  CHECK(giving_up_share(Side::kEnemy, standing(100.0), rules) == rules.early_share);
  CHECK(giving_up_share(Side::kPlayer, standing(100.0), rules) == 0.0);
  CHECK(morale_loss_factor(Side::kEnemy, standing(50.0), rules) == 1.0);
  CHECK(morale_loss_factor(Side::kEnemy, standing(-100.0), rules) == Approx(1.0 - rules.defiance));
  CHECK_FALSE(never_surrenders(Side::kEnemy, standing(-50.0), rules));
  CHECK(never_surrenders(Side::kEnemy, standing(-51.0), rules));
  CHECK_FALSE(never_surrenders(Side::kPlayer, standing(-100.0), rules));

  sim::Scenario scenario = shaken();
  scenario.standing.opinion = -60.0;
  sim::Battle battle(scenario, sim::Random(1));
  CHECK_FALSE(run_until_event(battle, EventKind::kWavering, 300.0));
  CHECK(battle.ship(kTarget).failed[Gauge::kMorale]);
  CHECK(battle.ship(kTarget).active());
}

TEST_CASE("crews that expect no mercy scuttle their ship, but nobody scuttles a station") {
  const auto after_boarding = [](bool station) {
    sim::Scenario scenario = alongside();
    scenario.standing.opinion = -60.0;
    scenario.rules.boarding.min_odds = 1.0;
    scenario.rules.boarding.max_odds = 1.0;
    if (station) scenario.ships[kTarget.index].ship_class.max_acceleration = 0.0;
    sim::Battle battle(scenario, sim::Random(1));
    REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
    run_seconds(battle, 2.0);
    return battle.ship(kTarget).status;
  };
  CHECK(after_boarding(false) == ShipStatus::kDestroyed);
  CHECK(after_boarding(true) == ShipStatus::kSeized);
}

TEST_CASE("whether an enemy spares the player's ships depends on its character and opinion") {
  const auto spares = [](double quarter, double opinion) {
    return sim::enemy_gives_quarter({opinion, 0.0, {quarter, 0.5}});
  };
  CHECK(spares(0.6, 0.0));
  CHECK_FALSE(spares(0.3, 0.0));
  CHECK(spares(0.3, 60.0));
  CHECK_FALSE(spares(0.6, -30.0));

  // One betrayal is enough for a neutral enemy to answer in kind.
  const sim::Scenario neutral = shaken();
  CHECK(sim::enemy_gives_quarter({0.0, 0.0, neutral.rules.surrender.neutral}));
  CHECK_FALSE(sim::enemy_gives_quarter({-neutral.rules.surrender.refused_opinion, 0.0,
                                   neutral.rules.surrender.neutral}));

  for (const double quarter : {0.9, 0.1}) {
    sim::Scenario scenario = shaken_player(0.0);
    scenario.standing.enemy.quarter = quarter;
    sim::Battle battle(scenario, sim::Random(1));
    battle.submit(sim::Surrender{kTarget});
    sim::Commander enemy(Side::kEnemy, sim::Plan::kHunt);
    for (int i = 0; i < 1000; ++i) {
      enemy.update(battle);
      battle.step();
    }
    CHECK(battle.ship(kTarget).betrayed == (quarter < 0.5));
    CHECK(battle.standing().opinion == 0.0);  // The player did nothing wrong.
  }
}
