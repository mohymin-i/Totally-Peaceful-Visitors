#include "sim/survival/save.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace sim {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Vec2, x, y)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Body, position, mu, radius, jump_radius)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PerGauge<double>, values)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ShipCondition, hull, gauges, population, fighters,
                                   boarding_craft)

}  // namespace sim

namespace sim::survival {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(HostShip, name, ship_class, fittings, condition)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Visitor, name, ship_class, fittings, group)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Group, angle, arrives_seconds)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Party, kind, groups, ships)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Place, id, name, note, bodies, station, turn)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Tally, beaten, seized, lost, points)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(State, random, difficulty, place, wave, phase, materiel, ships,
                                   prizes, offers, parties, received, battle_seed, tally)

namespace {

using Json = nlohmann::json;

// Raise this whenever the saved state changes shape.
constexpr int kVersion = 1;

}  // namespace

std::string save(const Survival& run) {
  return Json{{"version", kVersion}, {"state", run.state()}}.dump();
}

Survival load(Content content, const std::string& text) {
  try {
    const Json json = Json::parse(text);
    if (json.at("version").get<int>() != kVersion) {
      throw std::runtime_error("it comes from another version of the game");
    }
    return {std::move(content), json.at("state").get<State>()};
  } catch (const std::exception& error) {
    throw std::runtime_error(std::string("cannot load the run: ") + error.what());
  }
}

}  // namespace sim::survival
