#include "client/extension/battle_sim.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <godot_cpp/core/class_db.hpp>

#include "sim/fleet/condition.hpp"
#include "sim/fleet/gunnery.hpp"
#include "sim/fleet/points.hpp"
#include "sim/fleet/surrender.hpp"

namespace client {
namespace {

using godot::Array;
using godot::D_METHOD;
using godot::Dictionary;
using godot::PackedVector2Array;
using godot::String;
using godot::Variant;
using godot::Vector2;

Vector2 to_godot(sim::Vec2 value) {
  return {static_cast<real_t>(value.x), static_cast<real_t>(value.y)};
}

// Negative numbers become a very large index, which the simulation rejects as unknown.
sim::ShipId to_ship(int64_t index) { return {static_cast<std::size_t>(index)}; }

std::optional<double> to_heading(const Variant& value) {
  if (value.get_type() == Variant::NIL) return std::nullopt;
  return static_cast<double>(value);
}

String status_name(sim::ShipStatus status) {
  constexpr std::array kNames{"not_arrived", "active",   "disabled",    "destroyed",
                              "seized",      "departed", "surrendered", "mutinied"};
  return kNames[static_cast<std::size_t>(status)];
}

String event_name(sim::EventKind kind) {
  constexpr std::array kNames{
      "arrived",       "salvo",        "disabled",     "destroyed",         "departed",
      "party_started", "party_won",    "party_lost",   "fighters_launched", "fighters_landed",
      "fighters_lost", "shields_down", "shields_restored", "gauge_failed", "gauge_restored",
      "air_lost",      "wavering",     "steadied",     "surrendered",       "mutiny",
      "mutiny_quelled", "mutiny_lost", "quarter_refused", "scuttled", "rested"};
  return kNames[static_cast<std::size_t>(kind)];
}

String unrest_name(sim::Unrest unrest) {
  constexpr std::array kNames{"none", "wavering", "mutiny"};
  return kNames[static_cast<std::size_t>(unrest)];
}

// What the two sides think of each other, and what follows from it.
Dictionary describe_standing(const sim::Battle& battle) {
  const sim::Standing& standing = battle.standing();
  const sim::SurrenderRules& rules = battle.rules().surrender;
  Dictionary result;
  result["opinion"] = standing.opinion;
  result["reputation"] = standing.reputation;
  result["enemy_never_surrenders"] = sim::never_surrenders(sim::Side::kEnemy, standing, rules);
  result["enemy_gives_up_at"] = sim::giving_up_share(sim::Side::kEnemy, standing, rules);
  result["enemy_gives_quarter"] = sim::enemy_gives_quarter(standing);
  result["own_crews_mutiny"] = sim::would_mutiny(sim::Side::kPlayer, standing, rules);
  return result;
}

String order_name(const sim::Order& order) {
  constexpr std::array kNames{"none", "course", "range", "orbit", "crash", "retreat"};
  return kNames[order.index()];
}

}  // namespace

String BattleSim::start(const String& data_dir, const String& scenario, int64_t seed,
                        const String& difficulty) {
  forget_visitors();
  try {
    scenario_ = sim::load_scenario(data_dir.utf8().get_data(), scenario.utf8().get_data());
  } catch (const std::exception& error) {
    return error.what();
  }
  return begin(data_dir, static_cast<std::uint64_t>(seed), difficulty);
}

String BattleSim::start_level(const String& data_dir, const String& level, int64_t seed,
                              const String& difficulty) {
  forget_visitors();
  try {
    scenario_ = sim::read_level(data_dir.utf8().get_data(), level.utf8().get_data());
  } catch (const std::exception& error) {
    return String::utf8(error.what());
  }
  return begin(data_dir, static_cast<std::uint64_t>(seed), difficulty);
}

String BattleSim::start_campaign_battle(const String& data_dir,
                                        const godot::Ref<CampaignSim>& campaign,
                                        const String& difficulty) {
  if (campaign.is_null()) return "there is no campaign";
  forget_visitors();
  try {
    scenario_ = campaign->battle_scenario();
  } catch (const std::exception& error) {
    return error.what();
  }
  if (!scenario_) return "no battle is waiting";
  return begin(data_dir, campaign->battle_seed(), difficulty);
}

void BattleSim::conclude(const godot::Ref<CampaignSim>& campaign) const {
  if (campaign.is_valid() && runner_) campaign->conclude(runner_->battle());
}

String BattleSim::start_survival_battle(const String& data_dir, const godot::Ref<SurvivalSim>& run,
                                        const String& difficulty) {
  if (run.is_null() || !run->is_waiting()) return "nobody is at the door";
  forget_visitors();
  try {
    scenario_ = run->scenario();
  } catch (const std::exception& error) {
    return error.what();
  }
  visiting_seconds_ = run->visiting_seconds();
  return begin(data_dir, run->battle_seed(), difficulty);
}

Dictionary BattleSim::conclude_survival(const godot::Ref<SurvivalSim>& run) const {
  if (run.is_null() || !runner_ || !visiting_seconds_ || !run->is_waiting() ||
      sim::survival::visit_status(runner_->battle(), *visiting_seconds_) ==
          sim::survival::VisitStatus::kUnderway) {
    return {};
  }
  return run->conclude(runner_->battle());
}

String BattleSim::start_endless(const String& data_dir, const String& place, int64_t seed,
                                const String& difficulty) {
  forget_visitors();
  sim::Random random(static_cast<std::uint64_t>(seed));
  try {
    sim::survival::Content content =
        sim::survival::load_content(data_dir.utf8().get_data());
    const sim::survival::Place chosen = content.place(place.utf8().get_data());
    endless_.emplace(std::move(content), chosen, sim::Random(random.next()));
    scenario_ = endless_->scenario();
  } catch (const std::exception& error) {
    return String::utf8(error.what());
  }
  return begin(data_dir, random.next(), difficulty);
}

void BattleSim::forget_visitors() {
  visiting_seconds_.reset();
  endless_.reset();
}

bool BattleSim::finished() const {
  return runner_->finished() || (endless_ && sim::survival::has_fallen(runner_->battle())) ||
         (visiting_seconds_ &&
          sim::survival::visit_over(runner_->battle(), *visiting_seconds_));
}

String BattleSim::begin(const String& data_dir, std::uint64_t seed, const String& difficulty) {
  try {
    const auto levels = sim::load_difficulties(data_dir.utf8().get_data());
    const auto level =
        std::ranges::find(levels, std::string(difficulty.utf8().get_data()), &sim::Difficulty::id);
    if (level == levels.end()) return "unknown difficulty: " + difficulty;
    runner_.emplace(*scenario_, sim::Random(seed), sim::PlayerControl::kHuman,
                    sim::Tactic::kStandard,
                    endless_ ? sim::survival::tireless(level->commander) : level->commander);
    constexpr int kMaxTicksPerFrame = 40;
    clock_.emplace(scenario_->rules.tick_seconds, kMaxTicksPerFrame);
  } catch (const std::exception& error) {
    return error.what();
  }
  return "";
}

Array BattleSim::list_difficulties(const String& data_dir) const {
  Array result;
  try {
    for (const sim::Difficulty& level : sim::load_difficulties(data_dir.utf8().get_data())) {
      Dictionary entry;
      entry["id"] = String::utf8(level.id.c_str());
      entry["name"] = String::utf8(level.name.c_str());
      entry["description"] = String::utf8(level.description.c_str());
      result.push_back(entry);
    }
  } catch (const std::exception&) {
    return {};
  }
  return result;
}

Array BattleSim::advance(double seconds) {
  Array events;
  for (int ticks = clock_->advance(seconds); ticks > 0 && !finished(); --ticks) {
    if (endless_) endless_->update(*runner_);
    runner_->step();
    for (const sim::Event& event : runner_->battle().events()) {
      Dictionary entry;
      entry["kind"] = event_name(event.kind);
      entry["ship"] = static_cast<int64_t>(event.ship.index);
      entry["target"] = static_cast<int64_t>(event.target.index);
      entry["powered"] = event.powered;
      entry["hits"] = event.hits;
      entry["gauge"] = event.gauge ? sim::name(*event.gauge) : "";
      events.push_back(entry);
    }
  }
  return events;
}

Dictionary BattleSim::get_setup() const {
  const sim::Battle& battle = runner_->battle();
  const sim::Rules& rules = battle.rules();
  Dictionary setup;
  setup["title"] = String::utf8(scenario_->title.c_str());
  setup["briefing"] = String::utf8(scenario_->briefing.c_str());
  PackedVector2Array outline;
  for (const sim::Vec2 point : battle.outline()) outline.push_back(to_godot(point));
  setup["outline"] = outline;
  Array bodies;
  for (const sim::Body& body : battle.bodies()) {
    Dictionary entry;
    entry["position"] = to_godot(body.position);
    entry["radius"] = body.radius;
    entry["safe_radius"] = body.radius * rules.flight.safe_altitude;
    bodies.push_back(entry);
  }
  setup["bodies"] = bodies;
  setup["anti_aircraft_range"] = rules.fighters.anti_aircraft_range;
  Dictionary objective;
  if (battle.objective()) {
    constexpr std::array kTypes{"destroy", "protect", "defeat", "wound", "take"};
    objective["type"] = kTypes[static_cast<std::size_t>(battle.objective()->kind)];
    objective["target"] = battle.objective_target()
                              ? static_cast<int64_t>(battle.objective_target()->index)
                              : int64_t{-1};
    objective["until_seconds"] = battle.objective()->until_seconds;
    objective["share"] = battle.objective()->share;
    objective["hold_seconds"] = battle.objective()->hold_seconds;
    objective["hold_radius"] = battle.objective()->hold_radius;
  }
  setup["objective"] = objective;
  setup["pace"] = rules.pace;
  setup["boarding_range"] = rules.boarding.range;
  setup["boarding_leash"] = rules.boarding.leash;
  setup["broadside_arc"] = rules.gunnery.broadside_arc;
  setup["rest_delay_seconds"] = rules.power.rest_delay_seconds;
  setup["warning_seconds"] = rules.surrender.warning_seconds;
  setup["mutiny_below"] = rules.surrender.despised_below;
  setup["bow_arc"] = rules.gunnery.bow_arc;
  return setup;
}

// Empty for any other battle.
Dictionary BattleSim::describe_endless() const {
  Dictionary result;
  if (!endless_) return result;
  const sim::survival::EndlessTally tally = sim::survival::tally(runner_->battle());
  result["present"] = tally.present;
  result["beaten"] = tally.beaten;
  result["seized"] = tally.seized;
  result["groups"] = endless_->groups();
  if (endless_->groups() == 0) return result;
  const sim::survival::Party& group = endless_->last_group();
  result["name"] = String::utf8(endless_->content().visitor(group.kind).name.c_str());
  result["ships"] = static_cast<int64_t>(group.ships.size());
  Array angles;
  for (const sim::survival::Group& part : group.groups) angles.push_back(part.angle);
  result["angles"] = angles;
  return result;
}

Dictionary BattleSim::get_state() const {
  const sim::Battle& battle = runner_->battle();
  Dictionary state;
  state["seconds"] = battle.seconds();
  state["finished"] = finished();
  state["can_end"] = battle.can_end();
  constexpr std::array kVisits{"underway", "cleared", "outlasted", "lost"};
  state["visit"] = visiting_seconds_
                       ? kVisits[static_cast<std::size_t>(
                             sim::survival::visit_status(battle, *visiting_seconds_))]
                       : "";
  state["visit_seconds"] = visiting_seconds_.value_or(0.0) - battle.seconds();
  state["endless"] = describe_endless();
  state["score"] = battle.score();
  constexpr std::array kStatuses{"pending", "met", "failed"};
  state["objective_status"] = kStatuses[static_cast<std::size_t>(battle.objective_status())];
  state["target_taken"] = battle.target_taken();
  state["held_seconds"] = battle.held_seconds();
  state["contested"] = battle.hold_contested();
  state["held_without_survivors"] = battle.held_without_survivors();
  state["enemy_weakness"] = battle.enemy_weakness();
  state["enemy_points_lost"] = battle.points_lost(sim::Side::kEnemy);
  state["standing"] = describe_standing(battle);
  Array parties;
  for (const sim::BoardingParty& party : battle.boarding_parties()) {
    Dictionary entry;
    entry["ship"] = static_cast<int64_t>(party.from.index);
    entry["target"] = static_cast<int64_t>(party.target.index);
    entry["seconds_remaining"] = party.seconds_remaining;
    entry["odds"] = party.odds;
    parties.push_back(entry);
  }
  state["parties"] = parties;
  Array swarms;
  for (const sim::Swarm& swarm : battle.swarms()) {
    Dictionary entry;
    entry["home"] = static_cast<int64_t>(swarm.home.index);
    entry["target"] = static_cast<int64_t>(swarm.target.index);
    entry["enemy"] = battle.ship(swarm.home).side == sim::Side::kEnemy;
    entry["fighters"] = swarm.fighters;
    entry["position"] = to_godot(swarm.motion.position);
    entry["velocity"] = to_godot(swarm.motion.velocity);
    entry["returning"] = swarm.returning;
    entry["fighting"] = swarm.fighting;
    swarms.push_back(entry);
  }
  state["swarms"] = swarms;
  return state;
}

Array BattleSim::get_ships() const {
  const sim::Battle& battle = runner_->battle();
  Array ships;
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    const sim::Ship& ship = battle.ships()[i];
    Dictionary entry;
    entry["name"] = String::utf8(ship.name.c_str());
    entry["class"] = String::utf8(ship.ship_class.id.c_str());
    entry["length"] = ship.ship_class.length;
    entry["points"] = battle.points({i});
    entry["max_points"] = sim::full_points(ship.ship_class, battle.rules().points);
    entry["population"] = ship.population;
    entry["crew"] = ship.ship_class.crew * ship.gauge_fraction(sim::Gauge::kCrew);
    entry["defenders"] = ship.ship_class.defenders * ship.gauge_fraction(sim::Gauge::kDefenders);
    entry["enemy"] = ship.side == sim::Side::kEnemy;
    entry["status"] = status_name(ship.status);
    entry["can_maneuver"] = ship.can_maneuver();
    entry["position"] = to_godot(ship.motion.position);
    entry["velocity"] = to_godot(ship.motion.velocity);
    entry["heading"] = ship.heading;
    entry["hull"] = std::max(0.0, ship.hull_fraction());
    entry["power"] = ship.power_fraction();
    Dictionary gauges;
    Array failed;
    for (const sim::Gauge gauge : sim::kGauges) {
      if (ship.ship_class.gauges[gauge] <= 0.0) continue;  // Stations have no engines.
      gauges[sim::name(gauge)] = ship.gauge_fraction(gauge);
      if (ship.failed[gauge]) failed.push_back(sim::name(gauge));
    }
    entry["gauges"] = gauges;
    entry["failed"] = failed;
    const sim::ConditionRules& condition = battle.rules().condition;
    const auto work = sim::repair_work(ship, condition);
    entry["repairs"] = ship.repairs ? sim::name(*ship.repairs) : "";
    entry["repairing"] = work ? sim::name(*work) : "";
    entry["air_lost"] = ship.air_lost;
    // Until everyone but the vital crew dies, and then until the vital crew has to give up.
    entry["air_seconds"] =
        (ship.air_lost ? condition.vital_crew_seconds : condition.air_reserve_seconds) -
        ship.airless_seconds;
    const sim::SurrenderRules& surrender = battle.rules().surrender;
    entry["unrest"] = unrest_name(ship.unrest);
    // Until a wavering crew gives up, or until mutineers have the ship.
    entry["unrest_seconds"] = (ship.unrest == sim::Unrest::kMutiny ? surrender.mutiny_seconds
                                                                   : surrender.warning_seconds) -
                              ship.unrest_seconds;
    entry["quell_odds"] = sim::quell_odds(ship, surrender);
    entry["quarter"] = ship.quarter;
    entry["betrayed"] = ship.betrayed;
    entry["deserted"] = ship.deserted;
    entry["captives"] = ship.captives;
    entry["shield_share"] = ship.shield_share;
    entry["stance"] = static_cast<int64_t>(ship.stance);
    entry["order"] = order_name(ship.order);
    entry["target"] = ship.target ? static_cast<int64_t>(ship.target->index) : int64_t{-1};
    entry["fixed_facing"] = ship.ordered_heading.has_value();
    const auto* course = std::get_if<sim::CourseOrder>(&ship.order);
    entry["planned_facing"] = course != nullptr && course->final_heading.has_value();
    entry["leaving"] =
        course != nullptr && sim::boundary_share(battle.bodies(), course->waypoints.back()) > 1.0;
    if (course != nullptr) entry["destination"] = to_godot(course->waypoints.back());
    entry["boarding_craft"] = ship.boarding_craft;
    entry["fighters"] = ship.fighters;
    entry["max_fighters"] = ship.ship_class.fighters;
    entry["rearm_seconds"] = ship.rearm_seconds;
    entry["thrust"] = ship.thrust_used;
    entry["under_fire"] = ship.under_fire;
    entry["shields_down"] = ship.shields_down;
    entry["in_crossfire"] = ship.active() && ship.in_crossfire;
    // Whether to warn the player. A ship on its way out is already doing what it should.
    entry["needs_rest"] = sim::needs_rest(ship, battle.rules().retreat) && ship.under_control() &&
                          !std::holds_alternative<sim::RetreatOrder>(ship.order) &&
                          !static_cast<bool>(entry["leaving"]);
    Dictionary loss;
    if (ship.loss) {
      loss["at_seconds"] = ship.loss->at_seconds;
      loss["exposed_seconds"] = ship.loss->exposed_seconds;
      loss["attackers"] = ship.loss->attackers;
    }
    entry["loss"] = loss;
    entry["arrives_at"] = ship.arrives_at_seconds;
    Array batteries;
    for (const sim::Battery& battery : ship.ship_class.batteries) {
      Dictionary guns;
      guns["range"] = battery.weapon.range;
      guns["powered"] = battery.weapon.powered;
      guns["arc"] = static_cast<int64_t>(battery.arc);
      batteries.push_back(guns);
    }
    entry["batteries"] = batteries;
    ships.push_back(entry);
  }
  return ships;
}

Array BattleSim::predict_paths(double seconds) const {
  constexpr double kIntervalSeconds = 5.0;
  Array paths;
  for (const auto& points : runner_->battle().predict_paths(seconds, kIntervalSeconds)) {
    PackedVector2Array path;
    for (const sim::Vec2 point : points) path.push_back(to_godot(point));
    paths.push_back(path);
  }
  return paths;
}

bool BattleSim::is_inside(Vector2 point) const {
  const sim::Battle& battle = runner_->battle();
  return sim::boundary_share(battle.bodies(), {point.x, point.y}) <=
         battle.rules().flight.boundary_margin;
}

String BattleSim::check_boarding(int64_t ship, int64_t target) const {
  const sim::CommandResult result =
      runner_->battle().check_boarding(to_ship(ship), to_ship(target));
  return result == sim::CommandResult::kAccepted ? "" : sim::describe(result);
}

double BattleSim::boarding_odds(int64_t target) const {
  const sim::Battle& battle = runner_->battle();
  if (to_ship(target).index >= battle.ships().size()) return 0.0;
  return sim::boarding_odds(battle.ship(to_ship(target)), battle.rules());
}

String BattleSim::submit(const sim::Command& command) {
  const sim::CommandResult result = runner_->battle().submit(command);
  return result == sim::CommandResult::kAccepted ? "" : sim::describe(result);
}

String BattleSim::set_course(int64_t ship, const PackedVector2Array& waypoints,
                             const Variant& final_heading) {
  sim::SetCourse course{to_ship(ship), {}, to_heading(final_heading)};
  for (const Vector2& point : waypoints) course.waypoints.push_back({point.x, point.y});
  return submit(course);
}

String BattleSim::hold_range(int64_t ship, int64_t target, double range) {
  return submit(sim::HoldRange{to_ship(ship), to_ship(target), range});
}

String BattleSim::hold_orbit(int64_t ship) {
  const sim::Battle& battle = runner_->battle();
  if (to_ship(ship).index >= battle.ships().size()) return "No such ship";
  const sim::Vec2 position = battle.ship(to_ship(ship)).motion.position;
  const sim::Body& body = battle.bodies()[sim::strongest_body(battle.bodies(), position)];
  return submit(sim::HoldOrbit{to_ship(ship), length(position - body.position)});
}

String BattleSim::leave(int64_t ship) {
  const sim::Battle& battle = runner_->battle();
  if (to_ship(ship).index >= battle.ships().size()) return "No such ship";
  const sim::Vec2 exit = battle.nearest_exit(battle.ship(to_ship(ship)).motion.position);
  return submit(sim::SetCourse{to_ship(ship), {exit}, std::nullopt});
}

String BattleSim::end_battle() { return submit(sim::EndBattle{}); }
String BattleSim::pull_back(int64_t ship) { return submit(sim::PullBack{to_ship(ship)}); }

String BattleSim::clear_order(int64_t ship) { return submit(sim::ClearOrder{to_ship(ship)}); }

String BattleSim::crash_into_planet(int64_t ship) {
  return submit(sim::CrashIntoPlanet{to_ship(ship)});
}

String BattleSim::set_facing(int64_t ship, const Variant& heading) {
  return submit(sim::SetFacing{to_ship(ship), to_heading(heading)});
}

String BattleSim::set_target(int64_t ship, int64_t target) {
  std::optional<sim::ShipId> chosen;
  if (target >= 0) chosen = to_ship(target);
  return submit(sim::SetTarget{to_ship(ship), chosen});
}

String BattleSim::set_shield_share(int64_t ship, double share) {
  return submit(sim::SetShieldShare{to_ship(ship), share});
}

String BattleSim::set_stance(int64_t ship, int64_t stance) {
  if (stance < 0 || stance > 2) return "Unknown stance";
  return submit(sim::SetStance{to_ship(ship), static_cast<sim::Stance>(stance)});
}

String BattleSim::send_boarding_party(int64_t ship, int64_t target) {
  return submit(sim::SendBoardingParty{to_ship(ship), to_ship(target)});
}

String BattleSim::launch_fighters(int64_t ship, int64_t target, double share) {
  return submit(sim::LaunchFighters{to_ship(ship), to_ship(target), share});
}

String BattleSim::recall_fighters(int64_t ship) {
  return submit(sim::RecallFighters{to_ship(ship)});
}

String BattleSim::set_repairs(int64_t ship, const String& gauge) {
  if (gauge.is_empty()) return submit(sim::SetRepairs{to_ship(ship), std::nullopt});
  for (const sim::Gauge known : sim::kGauges) {
    if (gauge == sim::name(known)) return submit(sim::SetRepairs{to_ship(ship), known});
  }
  return "Nothing aboard is called " + gauge;
}

String BattleSim::arm_crew(int64_t ship) { return submit(sim::ArmCrew{to_ship(ship)}); }

String BattleSim::surrender(int64_t ship) { return submit(sim::Surrender{to_ship(ship)}); }

String BattleSim::quell_mutiny(int64_t ship) { return submit(sim::QuellMutiny{to_ship(ship)}); }

String BattleSim::set_quarter(int64_t ship, bool give) {
  return submit(sim::SetQuarter{to_ship(ship), give});
}

void BattleSim::_bind_methods() {
  using godot::ClassDB;
  ClassDB::bind_method(D_METHOD("set_repairs", "ship", "gauge"), &BattleSim::set_repairs);
  ClassDB::bind_method(D_METHOD("arm_crew", "ship"), &BattleSim::arm_crew);
  ClassDB::bind_method(D_METHOD("surrender", "ship"), &BattleSim::surrender);
  ClassDB::bind_method(D_METHOD("quell_mutiny", "ship"), &BattleSim::quell_mutiny);
  ClassDB::bind_method(D_METHOD("set_quarter", "ship", "give"), &BattleSim::set_quarter);
  ClassDB::bind_method(D_METHOD("launch_fighters", "ship", "target", "share"),
                       &BattleSim::launch_fighters);
  ClassDB::bind_method(D_METHOD("recall_fighters", "ship"), &BattleSim::recall_fighters);
  ClassDB::bind_method(D_METHOD("start", "data_dir", "scenario", "seed", "difficulty"),
                       &BattleSim::start);
  ClassDB::bind_method(D_METHOD("start_level", "data_dir", "level", "seed", "difficulty"),
                       &BattleSim::start_level);
  ClassDB::bind_method(D_METHOD("start_campaign_battle", "data_dir", "campaign", "difficulty"),
                       &BattleSim::start_campaign_battle);
  ClassDB::bind_method(D_METHOD("conclude", "campaign"), &BattleSim::conclude);
  ClassDB::bind_method(D_METHOD("start_survival_battle", "data_dir", "run", "difficulty"),
                       &BattleSim::start_survival_battle);
  ClassDB::bind_method(D_METHOD("conclude_survival", "run"), &BattleSim::conclude_survival);
  ClassDB::bind_method(D_METHOD("start_endless", "data_dir", "place", "seed", "difficulty"),
                       &BattleSim::start_endless);
  ClassDB::bind_method(D_METHOD("list_difficulties", "data_dir"), &BattleSim::list_difficulties);
  ClassDB::bind_method(D_METHOD("advance", "seconds"), &BattleSim::advance);
  ClassDB::bind_method(D_METHOD("get_setup"), &BattleSim::get_setup);
  ClassDB::bind_method(D_METHOD("get_state"), &BattleSim::get_state);
  ClassDB::bind_method(D_METHOD("get_ships"), &BattleSim::get_ships);
  ClassDB::bind_method(D_METHOD("predict_paths", "seconds"), &BattleSim::predict_paths);
  ClassDB::bind_method(D_METHOD("is_inside", "point"), &BattleSim::is_inside);
  ClassDB::bind_method(D_METHOD("check_boarding", "ship", "target"), &BattleSim::check_boarding);
  ClassDB::bind_method(D_METHOD("boarding_odds", "target"), &BattleSim::boarding_odds);
  ClassDB::bind_method(D_METHOD("set_course", "ship", "waypoints", "final_heading"),
                       &BattleSim::set_course);
  ClassDB::bind_method(D_METHOD("hold_range", "ship", "target", "range"), &BattleSim::hold_range);
  ClassDB::bind_method(D_METHOD("hold_orbit", "ship"), &BattleSim::hold_orbit);
  ClassDB::bind_method(D_METHOD("leave", "ship"), &BattleSim::leave);
  ClassDB::bind_method(D_METHOD("end_battle"), &BattleSim::end_battle);
  ClassDB::bind_method(D_METHOD("pull_back", "ship"), &BattleSim::pull_back);
  ClassDB::bind_method(D_METHOD("clear_order", "ship"), &BattleSim::clear_order);
  ClassDB::bind_method(D_METHOD("crash_into_planet", "ship"), &BattleSim::crash_into_planet);
  ClassDB::bind_method(D_METHOD("set_facing", "ship", "heading"), &BattleSim::set_facing);
  ClassDB::bind_method(D_METHOD("set_target", "ship", "target"), &BattleSim::set_target);
  ClassDB::bind_method(D_METHOD("set_shield_share", "ship", "share"), &BattleSim::set_shield_share);
  ClassDB::bind_method(D_METHOD("set_stance", "ship", "stance"), &BattleSim::set_stance);
  ClassDB::bind_method(D_METHOD("send_boarding_party", "ship", "target"),
                       &BattleSim::send_boarding_party);
}

}  // namespace client
