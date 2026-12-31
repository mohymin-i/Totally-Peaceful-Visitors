#include "sim/campaign/content.hpp"

#include <algorithm>
#include <limits>

#include "sim/core/json_reader.hpp"
#include "sim/fleet/scenario.hpp"

namespace sim::campaign {
namespace {

using namespace json_reader;

constexpr int kFar = std::numeric_limits<int>::max() / 4;

double opinion(const Json& json) {
  const double value = json.at("opinion").get<double>();
  require(value >= -100.0 && value <= 100.0, "opinion must be from -100 to 100");
  return value;
}

int days(const Json& json, const char* key) {
  const int value = json.at(key).get<int>();
  require(value > 0, std::string(key) + " must be positive");
  return value;
}

template <typename Item>
std::size_t find_index(const std::vector<Item>& items, const std::string& id, const char* kind) {
  const auto found = std::ranges::find(items, id, &Item::id);
  require(found != items.end(), "unknown " + std::string(kind) + ": " + id);
  return static_cast<std::size_t>(found - items.begin());
}

Party read_party(const Json& json, PartyKind kind) {
  Party party;
  party.kind = kind;
  party.humaneness = {share(json, "quarter"), share(json, "custody")};
  party.gives_back = share(json, "return");
  party.opinion = opinion(json);
  party.materiel = not_negative(json, "materiel");
  party.manpower = not_negative(json, "manpower");
  party.support = json.value("support", 0.0);
  require(party.support >= 0.0 && party.support <= 100.0, "support must be from 0 to 100");
  party.at_war = json.value("at_war", false);
  return party;
}

StarSystem read_system(const Json& json) {
  StarSystem system;
  system.id = json.at("id").get<std::string>();
  system.name = json.at("name").get<std::string>();
  system.star = json.at("star").get<std::string>();
  system.planet = json.at("planet").get<std::string>();
  system.star_types = json.at("star_types").get<std::vector<std::string>>();
  require(!system.star_types.empty(), system.id + " needs a star");
  require(system.planet.starts_with(system.star), system.id + ": a planet is named for its star");
  system.world = json.at("world").get<std::string>();
  system.note = json.at("note").get<std::string>();
  system.ruler = json.value("ruler", "");
  system.position = vec2(json, "position");
  system.materiel = not_negative(json, "materiel");
  system.manpower = not_negative(json, "manpower");
  system.shipyard = json.at("shipyard").get<bool>();
  return system;
}

// Independent worlds become parties of their own, named after themselves.
void read_systems(const Json& json, const Json& parties, Content& content) {
  for (const Json& entry : json.at("systems")) {
    StarSystem system = read_system(entry);
    const auto same = [&](const StarSystem& other) {
      return other.id == system.id || other.name == system.name || other.star == system.star;
    };
    require(std::ranges::none_of(content.systems, same), "duplicate system: " + system.id);
    const SystemId here{content.systems.size()};
    const auto owner = entry.at("owner").get<std::string>();
    if (owner == system.id) {
      const bool pirates = entry.at("pirates").get<bool>();
      Party party = read_party(parties.at(pirates ? "pirates" : "independents"),
                               pirates ? PartyKind::kPirates : PartyKind::kIndependent);
      party.id = system.id;
      party.name = system.name;
      party.capital = here;
      content.parties.push_back(party);
    }
    system.owner = content.find_party(owner);
    content.systems.push_back(system);
  }
  for (const Json& entry : json.at("routes")) {
    const Json& ends = entry.at("between");
    require(ends.size() == 2, "a route joins two systems");
    const Route route{content.find_system(ends[0].get<std::string>()),
                      content.find_system(ends[1].get<std::string>()), days(entry, "days")};
    require(!(route.a == route.b), "a route must lead somewhere else");
    content.routes.push_back(route);
  }
}

void read_parties(const Json& json, Content& content) {
  Party player = read_party(json.at("player"), PartyKind::kPlayer);
  player.id = "player";
  player.name = json.at("player").at("name").get<std::string>();
  player.ship_names = json.at("player").at("ship_names").get<std::vector<std::string>>();
  require(!player.ship_names.empty(), "the player's allies need names for their ships");
  content.parties.push_back(player);
  for (const Json& entry : json.at("factions")) {
    Party party = read_party(entry, PartyKind::kFaction);
    party.id = entry.at("id").get<std::string>();
    party.name = entry.at("name").get<std::string>();
    content.parties.push_back(party);
  }
  for (const Json& entry : json.at("bands")) {
    Party party = read_party(json.at("pirates"), PartyKind::kBand);
    party.id = entry.at("id").get<std::string>();
    party.name = entry.at("name").get<std::string>();
    party.about = entry.at("about").get<std::string>();
    content.parties.push_back(party);
  }
}

std::vector<SystemId> read_places(const Json& json, const Content& content) {
  std::vector<SystemId> places;
  for (const Json& id : json) places.push_back(content.find_system(id.get<std::string>()));
  return places;
}

void read_capitals(const Json& json, Content& content) {
  for (const Json& entry : json.at("factions")) {
    const PartyId id = content.find_party(entry.at("id").get<std::string>());
    Party& party = content.parties[id.index];
    party.capital = content.find_system(entry.at("capital").get<std::string>());
    require(content.systems[party.capital.index].owner == id,
            party.id + " does not own its capital");
  }
  for (const Json& entry : json.at("factions")) {
    Party& party = content.parties[content.find_party(entry.at("id").get<std::string>()).index];
    for (const Json& enemy : entry.at("enemies")) {
      party.enemies.push_back(content.find_party(enemy.get<std::string>()));
    }
    party.aims = read_places(entry.at("aims"), content);
    party.ship_names = entry.at("ship_names").get<std::vector<std::string>>();
    require(!party.ship_names.empty(), party.id + " needs names for its ships");
  }
  for (const Json& entry : json.at("bands")) {
    Party& band = content.parties[content.find_party(entry.at("id").get<std::string>()).index];
    band.capital = content.find_system(entry.at("lair").get<std::string>());
    if (entry.contains("patron")) {
      band.patron = content.find_party(entry.at("patron").get<std::string>());
    }
  }
}

void read_rules(const Json& json, Content& content) {
  content.worst_weather = positive(json.at("travel"), "worst_weather");
  require(content.worst_weather >= 1.0, "ships cannot be faster than couriers");
  content.couriers_caught = share(json.at("travel"), "couriers_caught");

  const Json& economy = json.at("economy");
  EconomyRules& rules = content.economy;
  rules.days_per_month = days(json, "days_per_month");
  rules.minimum_materiel = positive(economy, "minimum_materiel");
  rules.minimum_manpower = positive(economy, "minimum_manpower");
  rules.administration = not_negative(economy, "administration");
  rules.settling_days = count(economy, "settling_days");
  rules.unpaid_days = days(economy, "unpaid_days");
  rules.lowest_morale = share(economy, "lowest_morale");
  rules.militia_days = days(economy, "militia_days");
  const auto class_of = [&](const std::string& id) {
    return find_index(content.ship_classes, id, "ship class");
  };
  rules.classes.resize(content.ship_classes.size());
  for (const auto& [id, value] : economy.at("upkeep").items()) {
    rules.classes[class_of(id)].upkeep = value.get<double>();
  }
  for (const auto& [id, value] : economy.at("shipyards").items()) {
    rules.classes[class_of(id)].price = {not_negative(value, "materiel"),
                                         not_negative(value, "manpower"), days(value, "days")};
  }
  rules.militia_class = class_of(economy.at("militia_class").get<std::string>());

  const Json& repairs = json.at("repairs");
  content.repairs = {share(repairs, "cost_share"), share(repairs, "hull_weight"),
                     days(repairs, "days"), share(repairs, "field_limit"),
                     share(repairs, "smallest_hull")};
  require(content.repairs.smallest_hull > 0.0, "smallest_hull must be positive");

  const Json& aftermath = json.at("aftermath");
  content.aftermath = {share(aftermath, "salvage"), share(aftermath, "drifting_crew"),
                       share(aftermath, "prize_crew"),
                       not_negative(aftermath, "intel_per_boarding")};
  require(content.aftermath.drifting_crew > 0.0 && content.aftermath.prize_crew > 0.0,
          "a recovered ship needs some crew");

  const Json& opinions = json.at("opinions");
  content.opinions = {share(opinions, "others_share"),
                      not_negative(opinions, "release_per_thousand"),
                      opinions.at("press_per_thousand").get<double>(),
                      not_negative(opinions, "largest_change"), not_negative(opinions, "legend")};
  require(content.opinions.press_per_thousand <= 0.0, "pressing prisoners must not please anyone");

  const Json& prisoners = json.at("prisoners");
  content.prisoners = {not_negative(prisoners, "ransom_per_thousand"),
                       not_negative(prisoners, "press_manpower_per_thousand"),
                       positive(prisoners, "price_without_return"),
                       share(prisoners, "ship_price_share"), share(prisoners, "smallest_return")};
  require(content.prisoners.price_without_return >= 1.0, "prices must not be negative");

  const auto number = [](const Json& from, const char* key) { return from.at(key).get<double>(); };
  const Json& war = json.at("war");
  content.war = {number(war, "first_strike"),   number(war, "betrayal"),
                 number(war, "conquest"),       number(war, "raid"),
                 number(war, "beaten_pirates"), not_negative(war, "raid_months"),
                 days(war, "raid_pause_days"),  count(war, "conquest_settling_days"),
                 positive(war, "major_loss"),   count(war, "systems_given_up")};

  const Json& hopeless = json.at("hopeless");
  content.hopeless = {not_negative(hopeless, "share"), count(hopeless, "months"),
                      days(hopeless, "days")};

  const Json& joining = json.at("joining");
  content.joining = {not_negative(joining, "support_per_materiel"),
                     number(joining, "aid_opinion"),
                     positive(joining, "revolt_support"),
                     days(joining, "revolt_days"),
                     not_negative(joining, "crushed_support"),
                     number(joining, "hope"),
                     number(joining, "dread"),
                     days(joining, "hope_days"),
                     number(joining, "alliance_opinion"),
                     number(joining, "treaty_opinion"),
                     not_negative(joining, "protection"),
                     count(joining, "protection_days"),
                     number(joining, "purchase_opinion"),
                     positive(joining, "purchase_months"),
                     number(joining, "vote_opinion"),
                     days(joining, "vote_days"),
                     not_negative(joining, "vote_uncertainty"),
                     number(joining, "lost_vote_support")};
  require(content.joining.crushed_support < content.joining.revolt_support,
          "a crushed revolt must not start again by itself");

  const Json& favors = json.at("favors");
  content.favors = {days(favors, "pause_days"),           days(favors, "patience_days"),
                    share(favors, "band_share"),          positive(favors, "smallest_supplies"),
                    positive(favors, "largest_supplies"), number(favors, "supplies_opinion"),
                    number(favors, "pirates_opinion")};
  const Json& powers = json.at("powers");
  content.powers = {days(powers, "plan_days"),
                    positive(powers, "attack_ratio"),
                    not_negative(powers, "smallest_fleet"),
                    days(powers, "reach_days"),
                    positive(powers, "own_worth"),
                    positive(powers, "defense_worth"),
                    not_negative(powers, "player_worth"),
                    positive(powers, "distance_days"),
                    days(powers, "slack_days"),
                    days(powers, "regroup_days"),
                    share(powers, "repair_below"),
                    not_negative(powers, "strength_per_materiel"),
                    not_negative(powers, "response"),
                    positive(powers, "largest_store")};
  const Json& bands = json.at("bands");
  content.bands = {days(bands, "rest_days"), days(bands, "reach_days"),
                   share(bands, "repair_below")};
}

void read_start(const Json& json, Content& content) {
  int flagships = 0;
  std::vector<std::string> names;
  for (const Json& entry : json.at("fleets")) {
    StartFleet fleet{content.find_party(entry.at("owner").get<std::string>()),
                     content.find_system(entry.at("system").get<std::string>()),
                     {}};
    for (const Json& ship : entry.at("ships")) {
      fleet.ships.push_back(
          {ship.at("name").get<std::string>(),
           find_index(content.ship_classes, ship.at("class").get<std::string>(), "ship class"),
           ship.value("flagship", false)});
      const StartShip& added = fleet.ships.back();
      require(std::ranges::find(names, added.name) == names.end(),
              "duplicate ship name: " + added.name);
      names.push_back(added.name);
      if (!added.flagship) continue;
      require(fleet.owner == kPlayer, "only the player has a flagship");
      ++flagships;
    }
    require(!fleet.ships.empty(), "a fleet needs ships");
    content.fleets.push_back(fleet);
  }
  require(flagships == 1, "there must be one flagship");
}

std::vector<std::size_t> read_classes(const Json& json, const Content& content) {
  std::vector<std::size_t> classes;
  for (const Json& id : json) {
    classes.push_back(find_index(content.ship_classes, id.get<std::string>(), "ship class"));
  }
  return classes;
}

KeyBattle read_key_battle(const Json& json, const Content& content) {
  KeyBattle battle;
  const auto text = [&](const char* key) { return json.at(key).get<std::string>(); };
  battle.id = text("id");
  battle.title = text("title");
  battle.briefing = text("briefing");
  battle.won = text("won");
  battle.lost = text("lost");
  battle.at = content.find_system(text("at"));
  if (json.contains("from")) battle.from = content.find_system(text("from"));
  require(!(battle.from == battle.at), battle.id + ": an attack comes from somewhere else");
  battle.force = read_classes(json.at("force"), content);
  require(!battle.force.empty(), battle.id + " needs an enemy");
  battle.reinforcements = read_classes(json.at("reinforcements"), content);
  battle.allies = read_classes(json.value("allies", Json::array()), content);
  battle.rises = read_places(json.value("rises", Json::array()), content);
  battle.gains = read_places(json.value("gains", Json::array()), content);
  if (json.contains("materiel")) battle.materiel = not_negative(json, "materiel");
  if (json.contains("intel")) battle.intel = not_negative(json, "intel");
  return battle;
}

void read_story(const Json& json, Content& content) {
  StoryInfo& story = content.story;
  story.first_day = days(json, "first_day");
  story.pause_days = days(json, "pause_days");
  story.notice_days = days(json, "notice_days");
  story.retry_days = days(json, "retry_days");
  for (const Json& entry : json.at("acts")) {
    StoryAct act;
    act.id = entry.at("id").get<std::string>();
    act.title = entry.at("title").get<std::string>();
    act.opening = entry.at("opening").get<std::string>();
    act.against = content.find_party(entry.at("against").get<std::string>());
    for (const Json& id : entry.value("truce", Json::array())) {
      act.truce.push_back(content.find_party(id.get<std::string>()));
    }
    for (const Json& battle : entry.at("battles")) {
      act.battles.push_back(read_key_battle(battle, content));
    }
    require(!act.battles.empty(), act.id + " needs a battle");
    story.acts.push_back(std::move(act));
  }
  const Json& peace = json.at("peace");
  story.peace = peace.at("text").get<std::string>();
  story.terms = peace.at("terms").get<std::vector<std::string>>();
  for (const auto& [party, places] : peace.at("borders").items()) {
    for (const SystemId place : read_places(places, content)) {
      const bool twice = std::ranges::any_of(
          story.borders, [&](const auto& border) { return border.first == place; });
      require(!twice, content.systems[place.index].id + " can only belong to one side");
      story.borders.emplace_back(place, content.find_party(party));
    }
  }
  for (std::size_t i = 0; i < content.systems.size(); ++i) {
    if (content.parties[content.systems[i].owner.index].kind != PartyKind::kFaction) continue;
    require(std::ranges::any_of(story.borders,
                                [&](const auto& border) { return border.first == SystemId{i}; }),
            "the peace forgets " + content.systems[i].id);
  }
}

// Shortest ways between all systems (Floyd-Warshall). Simple, and fast enough for a few dozen.
void find_paths(Content& content) {
  const std::size_t n = content.systems.size();
  auto& days = content.days_between;
  auto& step = content.first_step;
  days.assign(n, std::vector<int>(n, kFar));
  step.assign(n, std::vector<std::size_t>(n, 0));
  for (std::size_t i = 0; i < n; ++i) days[i][i] = 0;
  for (const Route& route : content.routes) {
    const std::size_t a = route.a.index;
    const std::size_t b = route.b.index;
    require(days[a][b] == kFar, "duplicate route from " + content.systems[a].id);
    days[a][b] = days[b][a] = route.days;
    step[a][b] = b;
    step[b][a] = a;
  }
  for (std::size_t via = 0; via < n; ++via) {
    for (std::size_t i = 0; i < n; ++i) {
      for (std::size_t j = 0; j < n; ++j) {
        if (days[i][via] + days[via][j] >= days[i][j]) continue;
        days[i][j] = days[i][via] + days[via][j];
        step[i][j] = step[i][via];
      }
    }
  }
  for (std::size_t i = 0; i < n; ++i) {
    require(days[0][i] < kFar, content.systems[i].id + " cannot be reached");
  }
}

}  // namespace

int Content::courier_days(SystemId from, SystemId to) const {
  return days_between[from.index][to.index];
}

std::vector<SystemId> Content::path(SystemId from, SystemId to) const {
  std::vector<SystemId> path;
  while (!(from == to)) {
    from = {first_step[from.index][to.index]};
    path.push_back(from);
  }
  return path;
}

const Route& Content::route(SystemId a, SystemId b) const {
  const auto found = std::ranges::find_if(routes, [&](const Route& route) {
    return (route.a == a && route.b == b) || (route.a == b && route.b == a);
  });
  require(found != routes.end(), "no route joins these systems");
  return *found;
}

SystemId Content::find_system(const std::string& id) const {
  return {find_index(systems, id, "system")};
}

PartyId Content::find_party(const std::string& id) const {
  return {find_index(parties, id, "party")};
}

Content load_content(const std::filesystem::path& data_dir) {
  const auto folder = data_dir / "campaign";
  Content content;
  content.battle_rules = load_rules(data_dir);
  content.ship_classes = load_ship_classes(data_dir);
  // Later files refer to earlier ones, so the order matters.
  const Json parties = read_file(folder / "parties.json", [&](const Json& json) {
    read_parties(json, content);
    return json;
  });
  const auto read = [&](const char* file, auto reader) {
    read_file(folder / file, [&](const Json& json) {
      reader(json);
      return 0;
    });
  };
  read("systems.json", [&](const Json& json) {
    read_systems(json, parties, content);
    find_paths(content);
  });
  read("parties.json", [&](const Json& json) { read_capitals(json, content); });
  read("rules.json", [&](const Json& json) { read_rules(json, content); });
  read("start.json", [&](const Json& json) { read_start(json, content); });
  read("story.json", [&](const Json& json) { read_story(json, content); });
  content.meeting = load_battle_template(folder / "battles/meeting.json", data_dir);
  return content;
}

}  // namespace sim::campaign
