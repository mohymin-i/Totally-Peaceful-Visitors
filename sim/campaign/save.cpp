#include "sim/campaign/save.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <utility>

namespace nlohmann {

// Empty values are saved as null.
template <typename T>
struct adl_serializer<std::optional<T>> {
  static void to_json(json& out, const std::optional<T>& value) {
    out = value ? json(*value) : json(nullptr);
  }
  static void from_json(const json& in, std::optional<T>& value) {
    if (in.is_null()) {
      value.reset();
    } else {
      value = in.get<T>();
    }
  }
};

}  // namespace nlohmann

namespace sim {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PerGauge<double>, values)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ShipCondition, hull, gauges, population, fighters,
                                   boarding_craft)

namespace campaign {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SystemId, index)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PartyId, index)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(FleetId, number)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ShipNumber, number)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(MoveFleet, fleet, to)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(TransferShip, ship, to)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RepairShip, ship, share)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(BuildShip, at, ship_class, name)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(NameFlagship, ship)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(CedeSystem, system, to)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ReleasePrisoners, people_of)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PressPrisoners, people_of)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RansomPrisoners, people_of)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(BuyBackPrisoners, holder)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(BuyBackShip, lost)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(AttackFleet, fleet, target)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RaidSystem, fleet)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ConquerSystem, fleet)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SendAid, system, materiel)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(CallRevolt, system)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(OfferAlliance, party)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(OfferTreaty, party)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(OfferPurchase, party)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(AskReferendum, party)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GrantFavor, party)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LocateBand, band)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ScrapShip, ship)
void to_json(nlohmann::json& json, const SignPeace&) { json = nlohmann::json::object(); }
void from_json(const nlohmann::json&, SignPeace&) {}
void to_json(nlohmann::json& json, const FightOn&) { json = nlohmann::json::object(); }
void from_json(const nlohmann::json&, FightOn&) {}
}  // namespace campaign
}  // namespace sim

namespace nlohmann {

// Commands are saved as [kind, content], where kind is the place in the list of commands.
template <>
struct adl_serializer<sim::campaign::Command> {
  static void to_json(json& out, const sim::campaign::Command& command) {
    std::visit([&](const auto& order) { out = json::array({command.index(), order}); }, command);
  }
  static void from_json(const json& in, sim::campaign::Command& command) { read<0>(in, command); }

 private:
  template <std::size_t kKind>
  static void read(const json& in, sim::campaign::Command& command) {
    if constexpr (kKind == std::variant_size_v<sim::campaign::Command>) {
      throw std::runtime_error("unknown order");
    } else if (in.at(0).get<std::size_t>() == kKind) {
      command = in.at(1).get<std::variant_alternative_t<kKind, sim::campaign::Command>>();
    } else {
      read<kKind + 1>(in, command);
    }
  }
};

}  // namespace nlohmann

namespace sim::campaign {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(CampaignShip, number, name, ship_class, condition, flagship,
                                   dock_until, repaired_share, taken_from)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Fleet, id, owner, at, path, arrives_day, ships)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SystemState, owner, joined_day, support, revolt_ends, vote_day,
                                   raided_until)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Purse, materiel, manpower, intel)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SeenShip, number, name, ship_class, hull, dock_until, points)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SeenFleet, id, owner, ships)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Attitude, ruler, opinion, ally)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SystemView, owner, fleets, attitudes, support, in_revolt)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Sighting, day, view)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Favor, band, materiel, asked_day, until_day)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Mission, fleet, to, points, over_day)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PartyState, purse, opinion, seat, unpaid_days,
                                   days_without_ships, at_war, ally, favor, next_plan_day, missions,
                                   strikes_from_day, lair_known, known)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Construction, at, owner, ship_class, name, ready_day)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Courier, from, command, to, arrives_day, sent_from, sent_day,
                                   caught)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Event, kind, day, at, who, other, detail)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Message, reader, event)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(HeardNews, day, event)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Act, at, day, victim, amount, others, unaware)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Prisoners, holder, people_of, people, at, day)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Offer, kind, from, to, price, people, ship, answered, accepted,
                                   arrives_day)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LostShip, number, name, ship_class, lost_by, taken_by, at, day)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Disappearance, number, owner, at, day)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Encounter, attacker, defender)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Rumor, at, day, support, abandons, joins, certain)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Story, act, battle, attempt, phase, next_day, force,
                                   force_attacks, at, day, hope, weak_since, fought_on)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Admiral, name, pronouns, relaxed, legend, campaign)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Dispatch, fleet, to, day, ships)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(State, day, random, next_number, systems, parties, fleets,
                                   constructions, couriers, history, mail, acts, prisoners, offers,
                                   lost_ships, disappearances, encounters, rumors, story, admiral,
                                   dispatches, log)

namespace {

using Json = nlohmann::json;

// Raise this whenever the saved state changes shape.
constexpr int kVersion = 7;

// Version 5 knew no last stands.
void update_from_5(Json& json) {
  json["version"] = 6;
  json.at("state").at("story").update(
      {{"hope", Hope::kSome}, {"weak_since", nullptr}, {"fought_on", false}});
  json.at("state").at("admiral").update({{"legend", false}, {"campaign", 0}});
}

// In version 6, nobody could catch a courier. Those on their way then still get through.
void update_from_6(Json& json) {
  json["version"] = 7;
  for (Json& courier : json.at("state").at("couriers")) {
    courier["sent_from"] = courier.at("to");
    courier["sent_day"] = courier.at("arrives_day");
    courier["caught"] = false;
  }
}

template <typename Items>
std::vector<std::string> ids(const Items& items) {
  std::vector<std::string> list;
  for (const auto& item : items) list.push_back(item.id);
  return list;
}

// A saved state refers to systems, parties, classes and battles by number, so those must be the
// same.
Json fingerprint(const Content& content) {
  std::vector<std::string> battles;
  for (const StoryAct& act : content.story.acts) {
    for (const KeyBattle& battle : act.battles) battles.push_back(battle.id);
  }
  return {{"systems", ids(content.systems)},
          {"parties", ids(content.parties)},
          {"story", battles},
          {"ship_classes", ids(content.ship_classes)}};
}

}  // namespace

std::string save(const Campaign& campaign) {
  return Json{{"version", kVersion},
              {"content", fingerprint(campaign.content())},
              {"state", campaign.state()}}
      .dump();
}

Campaign load(Content content, const std::string& text) {
  try {
    Json json = Json::parse(text);
    if (json.at("version") == 5) update_from_5(json);
    if (json.at("version") == 6) update_from_6(json);
    if (json.at("version").get<int>() != kVersion) {
      throw std::runtime_error("it comes from another version of the game");
    }
    if (json.at("content") != fingerprint(content)) {
      throw std::runtime_error("it was saved with other game data");
    }
    State state = json.at("state").get<State>();
    if (state.systems.size() != content.systems.size() ||
        state.parties.size() != content.parties.size()) {
      throw std::runtime_error("parts of it are missing");
    }
    return {std::move(content), std::move(state)};
  } catch (const std::exception& error) {
    throw std::runtime_error(std::string("cannot load the campaign: ") + error.what());
  }
}

}  // namespace sim::campaign
