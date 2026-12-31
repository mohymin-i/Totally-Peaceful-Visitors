#include "sim/survival/content.hpp"

#include <algorithm>
#include <array>

#include "sim/core/json_reader.hpp"
#include "sim/fleet/scenario.hpp"

namespace sim::survival {
namespace {

using namespace json_reader;

constexpr std::array<std::pair<const char*, Stat>, 11> kStats{{{"hull", Stat::kHull},
                                                               {"engines", Stat::kEngines},
                                                               {"power", Stat::kPower},
                                                               {"reactor", Stat::kReactor},
                                                               {"range", Stat::kRange},
                                                               {"reload", Stat::kReload},
                                                               {"anti_aircraft",
                                                                Stat::kAntiAircraft},
                                                               {"fighters", Stat::kFighters},
                                                               {"crew", Stat::kCrew},
                                                               {"defenders", Stat::kDefenders},
                                                               {"boarding_craft",
                                                                Stat::kBoardingCraft}}};

template <typename Item>
const Item& find_by_id(const std::vector<Item>& items, const std::string& id, const char* kind) {
  const auto found = std::ranges::find(items, id, &Item::id);
  require(found != items.end(), std::string("unknown ") + kind + ": " + id);
  return *found;
}

template <typename Item>
void require_unique(const std::vector<Item>& items, const char* kind) {
  require(!items.empty(), std::string("there must be at least one ") + kind);
  for (const Item& item : items) {
    require(std::ranges::count(items, item.id, &Item::id) == 1,
            std::string("duplicate ") + kind + ": " + item.id);
  }
}

int positive_count(const Json& json, const char* key) {
  const int value = count(json, key);
  require(value > 0, std::string(key) + " must be positive");
  return value;
}

Tuning read_tuning(const Json& json, const Content& content) {
  Tuning tuning;
  tuning.visiting_seconds = positive(json, "visiting_seconds");
  tuning.first_points = positive(json, "first_points");
  tuning.growth = positive(json, "growth");
  tuning.most_visitors = positive_count(json, "most_visitors");
  tuning.parties = positive_count(json, "parties");
  tuning.offers = count(json, "offers");
  tuning.most_fittings = count(json, "most_fittings");
  tuning.most_ships = positive_count(json, "most_ships");
  tuning.start_materiel = not_negative(json, "start_materiel");
  tuning.wage = not_negative(json, "wage");
  tuning.debris = share(json, "debris");
  tuning.wreck = share(json, "wreck");
  tuning.prize = share(json, "prize");
  tuning.repair = share(json, "repair");
  tuning.hire = share(json, "hire");
  tuning.hire_class = json.at("hire_class").get<std::string>();
  tuning.patched_hull = share(json, "patched_hull");
  tuning.recruited = share(json, "recruited");
  tuning.prize_crew = share(json, "prize_crew");
  tuning.arrival_share = share(json, "arrival_share");
  tuning.arrival_spacing = positive(json, "arrival_spacing");
  tuning.arrival_speed = not_negative(json, "arrival_speed");
  tuning.start_scatter = not_negative(json, "start_scatter");
  require(tuning.growth >= 1.0, "growth must be at least 1");
  require(tuning.patched_hull > 0.0, "patched_hull must be positive");
  require(tuning.recruited > 0.0, "recruited must be positive");
  // Otherwise hiring ships just to break them up would pay.
  require(tuning.prize < tuning.hire, "prize must be below hire");
  require(content.ship_class(tuning.hire_class).max_acceleration > 0.0,
          "hire_class cannot maneuver");
  return tuning;
}

EndlessTuning read_endless(const Json& json, const Content& content) {
  EndlessTuning tuning;
  tuning.briefing = json.at("briefing").get<std::string>();
  tuning.first_points = positive(json, "first_points");
  tuning.growth = positive(json, "growth");
  tuning.more_ships = not_negative(json, "more_ships");
  tuning.most_ships = positive_count(json, "most_ships");
  tuning.most_present = positive_count(json, "most_present");
  tuning.most_fittings = count(json, "most_fittings");
  tuning.warning_seconds = not_negative(json, "warning_seconds");
  tuning.stagger_seconds = not_negative(json, "stagger_seconds");
  tuning.gap_seconds = positive(json, "gap_seconds");
  tuning.gap_shrink = share(json, "gap_shrink");
  tuning.least_gap_seconds = positive(json, "least_gap_seconds");
  tuning.visitors = json.at("visitors").get<std::vector<std::string>>();
  require(tuning.growth >= 1.0, "the growth of an endless visit must be at least 1");
  require(tuning.most_ships <= tuning.most_present, "most_ships must not be above most_present");
  // Otherwise nobody could come first.
  bool can_begin = false;
  for (const std::string& id : tuning.visitors) {
    const VisitorKind& kind = content.visitor(id);  // Refuses kinds that do not exist.
    can_begin = can_begin || (kind.every == 0 && kind.from_wave == 1);
  }
  require(can_begin,
          "an endless visit needs a kind of visitor that comes from the first wave on");
  return tuning;
}

Fitting read_fitting(const Json& json) {
  Fitting fitting;
  fitting.id = json.at("id").get<std::string>();
  fitting.name = json.at("name").get<std::string>();
  fitting.description = json.at("description").get<std::string>();
  fitting.price = positive(json, "price");
  for (const auto& [key, value] : json.at("changes").items()) {
    const auto stat = std::ranges::find_if(
        kStats, [&](const auto& entry) { return std::string(entry.first) == key; });
    require(stat != kStats.end(), "a fitting cannot change " + key);
    require(value.get<double>() > 0.0, key + " must be positive");
    fitting.changes.emplace_back(stat->second, value.get<double>());
  }
  return fitting;
}

VisitorKind read_visitor(const Json& json, const Content& content) {
  VisitorKind kind;
  kind.id = json.at("id").get<std::string>();
  kind.name = json.at("name").get<std::string>();
  kind.note = json.at("note").get<std::string>();
  const auto aim = json.at("aim").get<std::string>();
  require(aim == "ships" || aim == "station", "unknown aim: " + aim);
  kind.aim = aim == "ships" ? Aim::kShips : Aim::kStation;
  if (json.contains("every")) {
    kind.every = positive_count(json, "every");
  } else {
    kind.from_wave = positive_count(json, "from_wave");
    kind.weight = positive(json, "weight");
  }
  for (const auto& [id, weight] : json.at("classes").items()) {
    require(content.ship_class(id).max_acceleration > 0.0, id + " cannot visit anyone");
    require(weight.get<double>() > 0.0, "the weight of " + id + " must be positive");
    kind.classes.push_back({id, weight.get<double>()});
  }
  require(!kind.classes.empty(), kind.id + " needs a ship class");
  kind.points = positive(json, "points");
  kind.pay = positive(json, "pay");
  kind.groups = count(json, "groups");
  kind.around = json.at("around").get<bool>();
  kind.gap_seconds = not_negative(json, "gap_seconds");
  kind.condition = share(json, "condition");
  require(kind.condition > 0.0, "condition must be positive");
  kind.opinion = json.at("opinion").get<double>();
  require(kind.opinion >= -100.0 && kind.opinion <= 100.0, "opinion must be from -100 to 100");
  if (json.contains("fitting")) {
    kind.fitting = json.at("fitting").get<std::string>();
    content.fitting(kind.fitting);  // Throws if there is no such thing.
  }
  return kind;
}

Place read_place(const Json& json) {
  Place place;
  place.id = json.at("id").get<std::string>();
  place.name = json.at("name").get<std::string>();
  place.note = json.at("note").get<std::string>();
  for (const Json& body : json.at("bodies")) {
    place.bodies.push_back({vec2(body, "position"), positive(body, "mu"), positive(body, "radius"),
                            positive(body, "jump_radius")});
  }
  require(!place.bodies.empty(), place.id + " needs a planet");
  place.station = vec2(json, "station");
  place.turn = json.at("clockwise").get<bool>() ? -1.0 : 1.0;
  return place;
}

Content read_content(const Json& json, Content content) {
  content.station_class = json.at("station_class").get<std::string>();
  require(content.ship_class(content.station_class).max_acceleration <= 0.0,
          "station_class is not a station");
  content.tuning = read_tuning(json.at("tuning"), content);
  for (const Json& entry : json.at("fittings")) content.fittings.push_back(read_fitting(entry));
  require_unique(content.fittings, "fitting");
  for (const Json& entry : json.at("visitors")) {
    content.visitors.push_back(read_visitor(entry, content));
  }
  require_unique(content.visitors, "visitor");
  require(std::ranges::count_if(content.visitors,
                                [](const VisitorKind& kind) {
                                  return kind.every == 0 && kind.from_wave == 1;
                                }) >= content.tuning.parties,
          "too few visitors can come in the first wave");
  content.endless = read_endless(json.at("endless"), content);
  for (const Json& entry : json.at("places")) content.places.push_back(read_place(entry));
  require_unique(content.places, "place");
  for (const Json& entry : json.at("first_ships")) {
    content.first_ships.push_back(
        {entry.at("name").get<std::string>(), entry.at("class").get<std::string>()});
    require(content.ship_class(content.first_ships.back().ship_class).max_acceleration > 0.0,
            content.first_ships.back().name + " cannot maneuver");
  }
  for (const Json& entry : json.at("posts")) {
    const Vec2 post = vec2(entry);
    content.posts.push_back({post.x, post.y});
  }
  const auto most = static_cast<std::size_t>(content.tuning.most_ships);
  require(!content.first_ships.empty() && content.first_ships.size() <= most,
          "first_ships must fit into a fleet");
  require(content.posts.size() >= most, "posts must have room for a whole fleet");
  content.visitor_names = json.at("visitor_names").get<std::vector<std::string>>();
  content.hired_names = json.at("hired_names").get<std::vector<std::string>>();
  // Prizes keep their names, and may still be around when the next party comes.
  const std::size_t visitors = static_cast<std::size_t>(content.tuning.most_visitors) *
                               static_cast<std::size_t>(content.tuning.parties + 1);
  require(content.visitor_names.size() >= visitors + most, "there are too few visitor_names");
  require(content.hired_names.size() >= 2 * most, "there are too few hired_names");
  return content;
}

}  // namespace

const ShipClass& Content::ship_class(const std::string& id) const {
  return find_by_id(ship_classes, id, "ship class");
}
const Fitting& Content::fitting(const std::string& id) const {
  return find_by_id(fittings, id, "fitting");
}
const VisitorKind& Content::visitor(const std::string& id) const {
  return find_by_id(visitors, id, "visitor");
}
const Place& Content::place(const std::string& id) const { return find_by_id(places, id, "place"); }

Content load_content(const std::filesystem::path& data_dir) {
  Content content;
  content.rules = load_rules(data_dir);
  content.ship_classes = load_ship_classes(data_dir);
  return read_file(data_dir / "survival.json", [&](const Json& json) {
    return read_content(json, std::move(content));
  });
}

}  // namespace sim::survival
