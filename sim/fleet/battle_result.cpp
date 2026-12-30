#include "sim/fleet/battle_result.hpp"

#include <algorithm>

namespace sim {
namespace {

ShipResult ship_result(const Battle& battle, ShipId id) {
  const Ship& ship = battle.ship(id);
  ShipResult result;
  result.name = ship.name;
  result.side = ship.side;
  result.ship_class = ship.ship_class.id;
  result.status = ship.status;
  // A wreck that was shot at further has less than no hull left.
  result.condition = {std::max(0.0, ship.hull), ship.gauges, ship.population, ship.fighters,
                      ship.boarding_craft};
  const bool working = ship.active() || ship.status == ShipStatus::kDeparted;
  if (working) {
    for (const Swarm& swarm : battle.swarms()) {
      if (swarm.home == id) result.condition.fighters += swarm.fighters;
    }
    result.condition.fighters =
        std::min(result.condition.fighters, std::max(ship.fighters, ship.ship_class.fighters));
  }
  const bool crewed = working || ship.status == ShipStatus::kSeized;
  result.can_sail = crewed && ship.can_maneuver() && !ship.failed[Gauge::kEngines] &&
                    !ship.failed[Gauge::kAir] && !ship.air_lost;
  result.air_lost = ship.air_lost;
  result.betrayed = ship.betrayed;
  result.deserted = ship.deserted;
  result.captives = ship.captives;
  return result;
}

}  // namespace

BattleResult battle_result(const Battle& battle) {
  BattleResult result;
  result.score = battle.score();
  result.objective = battle.objective_status();
  result.opinion_change = battle.standing().opinion - battle.start_opinion();
  double player = 0.0;
  double enemy = 0.0;
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    result.ships.push_back(ship_result(battle, {i}));
    (battle.ships()[i].side == Side::kPlayer ? player : enemy) += battle.points({i});
  }
  if (player != enemy) result.holds_field = player > enemy ? Side::kPlayer : Side::kEnemy;
  return result;
}

}  // namespace sim
