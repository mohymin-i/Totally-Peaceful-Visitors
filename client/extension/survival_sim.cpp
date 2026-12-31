#include "client/extension/survival_sim.hpp"

#include <array>
#include <exception>
#include <godot_cpp/core/class_db.hpp>

#include "sim/survival/save.hpp"

namespace client {
namespace {

namespace survival = sim::survival;
using godot::Array;
using godot::D_METHOD;
using godot::Dictionary;
using godot::String;

String text(const std::string& value) { return String::utf8(value.c_str()); }

// Negative numbers become a very large index, which the simulation rejects as unknown.
std::size_t to_index(int64_t number) { return static_cast<std::size_t>(number); }

}  // namespace

Array SurvivalSim::list_places(const String& data_dir) const {
  Array places;
  try {
    for (const survival::Place& place :
         survival::load_content(data_dir.utf8().get_data()).places) {
      Dictionary entry;
      entry["id"] = text(place.id);
      entry["name"] = text(place.name);
      entry["note"] = text(place.note);
      places.push_back(entry);
    }
  } catch (const std::exception&) {
    return {};
  }
  return places;
}

String SurvivalSim::start(const String& data_dir, const String& place, int64_t seed,
                          const String& difficulty) {
  try {
    survival::Content content = survival::load_content(data_dir.utf8().get_data());
    const survival::Place chosen = content.place(place.utf8().get_data());
    run_.emplace(std::move(content), chosen, difficulty.utf8().get_data(),
                 sim::Random(static_cast<std::uint64_t>(seed)));
  } catch (const std::exception& error) {
    return error.what();
  }
  return "";
}

String SurvivalSim::load(const String& data_dir, const String& saved) {
  try {
    run_.emplace(survival::load(survival::load_content(data_dir.utf8().get_data()),
                                saved.utf8().get_data()));
  } catch (const std::exception& error) {
    return error.what();
  }
  return "";
}

String SurvivalSim::save() const { return text(survival::save(*run_)); }

Array SurvivalSim::fitting_names(const std::vector<std::string>& fittings) const {
  Array names;
  for (const std::string& id : fittings) names.push_back(text(run_->content().fitting(id).name));
  return names;
}

Dictionary SurvivalSim::describe_ship(const survival::HostShip& ship) const {
  const sim::ShipClass type = run_->outfitted(ship);
  Dictionary entry;
  entry["name"] = text(ship.name);
  entry["class"] = text(ship.ship_class);
  entry["points"] = run_->worth(ship);
  entry["max_points"] = run_->full_worth(ship);
  entry["hull"] = ship.condition.hull / type.hull;
  entry["crew"] =
      ship.condition.gauges[sim::Gauge::kCrew] / type.gauges[sim::Gauge::kCrew];
  entry["fighters"] = ship.condition.fighters;
  entry["max_fighters"] = type.fighters;
  entry["fittings"] = fitting_names(ship.fittings);
  entry["repair_price"] = run_->repair_price(ship);
  entry["sale_price"] = run_->sale_price(ship);
  return entry;
}

Dictionary SurvivalSim::describe_party(const survival::Party& party) const {
  const survival::VisitorKind& kind = run_->content().visitor(party.kind);
  Dictionary entry;
  entry["kind"] = text(kind.id);
  entry["name"] = text(kind.name);
  entry["note"] = text(kind.note);
  entry["for_station"] = kind.aim == survival::Aim::kStation;
  entry["points"] = run_->worth(party);
  entry["pay"] = kind.pay;
  Array groups;
  for (const survival::Group& group : party.groups) {
    Dictionary arrival;
    arrival["angle"] = group.angle;
    arrival["seconds"] = group.arrives_seconds;
    groups.push_back(arrival);
  }
  entry["groups"] = groups;
  Array ships;
  for (const survival::Visitor& visitor : party.ships) {
    Dictionary ship;
    ship["name"] = text(visitor.name);
    ship["class"] = text(visitor.ship_class);
    ship["fittings"] = fitting_names(visitor.fittings);
    ship["group"] = static_cast<int64_t>(visitor.group);
    ships.push_back(ship);
  }
  entry["ships"] = ships;
  return entry;
}

Dictionary SurvivalSim::get_state() const {
  const survival::State& state = run_->state();
  const survival::Content& content = run_->content();
  constexpr std::array kPhases{"lull", "visit", "over"};
  Dictionary result;
  result["wave"] = state.wave;
  result["phase"] = kPhases[static_cast<std::size_t>(state.phase)];
  result["difficulty"] = text(state.difficulty);
  result["place"] = text(state.place.name);
  result["materiel"] = state.materiel;
  result["most_ships"] = content.tuning.most_ships;
  result["most_fittings"] = content.tuning.most_fittings;
  result["visiting_seconds"] = content.tuning.visiting_seconds;
  result["hire_price"] = run_->hire_price();
  result["hire_class"] = text(content.tuning.hire_class);
  Array ships;
  for (const survival::HostShip& ship : state.ships) ships.push_back(describe_ship(ship));
  result["ships"] = ships;
  Array prizes;
  for (const survival::HostShip& ship : state.prizes) prizes.push_back(describe_ship(ship));
  result["prizes"] = prizes;
  Array offers;
  for (const std::string& id : state.offers) {
    const survival::Fitting& fitting = content.fitting(id);
    Dictionary entry;
    entry["name"] = text(fitting.name);
    entry["description"] = text(fitting.description);
    Array prices;  // For each ship.
    for (const survival::HostShip& ship : state.ships) {
      prices.push_back(run_->fitting_price(fitting, ship));
    }
    entry["prices"] = prices;
    offers.push_back(entry);
  }
  result["offers"] = offers;
  Array parties;
  for (const survival::Party& party : state.parties) parties.push_back(describe_party(party));
  result["parties"] = parties;
  result["received"] = static_cast<int64_t>(state.received);
  Dictionary tally;
  tally["beaten"] = state.tally.beaten;
  tally["seized"] = state.tally.seized;
  tally["lost"] = state.tally.lost;
  tally["points"] = state.tally.points;
  result["tally"] = tally;
  return result;
}

Dictionary SurvivalSim::conclude(const sim::Battle& battle) {
  const survival::Report report = run_->conclude(battle);
  constexpr std::array kFates{"safe", "recovered", "lost", "prize", "salvaged", "escaped"};
  Dictionary result;
  result["survived"] = report.status != survival::VisitStatus::kLost;
  result["outlasted"] = report.status == survival::VisitStatus::kOutlasted;
  result["wage"] = report.wage;
  result["salvage"] = report.salvage;
  Array ships;
  for (const survival::ShipReport& ship : report.ships) {
    Dictionary entry;
    entry["name"] = text(ship.name);
    entry["class"] = text(ship.ship_class);
    entry["enemy"] = ship.side == sim::Side::kEnemy;
    entry["fate"] = kFates[static_cast<std::size_t>(ship.fate)];
    ships.push_back(entry);
  }
  result["ships"] = ships;
  return result;
}

String SurvivalSim::submit(const survival::Command& command) {
  const survival::Result result = run_->submit(command);
  return result == survival::Result::kAccepted ? "" : survival::describe(result);
}

String SurvivalSim::repair(int64_t ship) { return submit(survival::Repair{to_index(ship)}); }
String SurvivalSim::hire() { return submit(survival::Hire{}); }
String SurvivalSim::fit(int64_t offer, int64_t ship) {
  return submit(survival::Fit{to_index(offer), to_index(ship)});
}
String SurvivalSim::keep_prize(int64_t prize) {
  return submit(survival::KeepPrize{to_index(prize)});
}
String SurvivalSim::sell_prize(int64_t prize) {
  return submit(survival::SellPrize{to_index(prize)});
}
String SurvivalSim::sell_ship(int64_t ship) { return submit(survival::SellShip{to_index(ship)}); }
String SurvivalSim::receive(int64_t party) { return submit(survival::Receive{to_index(party)}); }

void SurvivalSim::_bind_methods() {
  using godot::ClassDB;
  ClassDB::bind_method(D_METHOD("list_places", "data_dir"), &SurvivalSim::list_places);
  ClassDB::bind_method(D_METHOD("start", "data_dir", "place", "seed", "difficulty"),
                       &SurvivalSim::start);
  ClassDB::bind_method(D_METHOD("load", "data_dir", "text"), &SurvivalSim::load);
  ClassDB::bind_method(D_METHOD("save"), &SurvivalSim::save);
  ClassDB::bind_method(D_METHOD("get_state"), &SurvivalSim::get_state);
  ClassDB::bind_method(D_METHOD("repair", "ship"), &SurvivalSim::repair);
  ClassDB::bind_method(D_METHOD("hire"), &SurvivalSim::hire);
  ClassDB::bind_method(D_METHOD("fit", "offer", "ship"), &SurvivalSim::fit);
  ClassDB::bind_method(D_METHOD("keep_prize", "prize"), &SurvivalSim::keep_prize);
  ClassDB::bind_method(D_METHOD("sell_prize", "prize"), &SurvivalSim::sell_prize);
  ClassDB::bind_method(D_METHOD("sell_ship", "ship"), &SurvivalSim::sell_ship);
  ClassDB::bind_method(D_METHOD("receive", "party"), &SurvivalSim::receive);
}

}  // namespace client
