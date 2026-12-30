// The part of Campaign that tells the story: which key battle comes next, the squadrons that fight
// them, and the peace at the end. Everything else in the campaign stays free, so the peace settles
// the borders whatever has happened to them.

#include <algorithm>
#include <utility>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/condition.hpp"

namespace sim::campaign {

const StoryAct* Campaign::story_act() const {
  const Story& story = state_.story;
  const bool over = story.phase == StoryPhase::kPeaceOffered || story.phase == StoryPhase::kPeace;
  if (over || story.act >= content_.story.acts.size()) return nullptr;
  return &content_.story.acts[story.act];
}

const KeyBattle* Campaign::key_battle() const {
  const StoryAct* act = story_act();
  return act == nullptr ? nullptr : &act->battles[state_.story.battle];
}

bool Campaign::knows_key_battle() const {
  const Story& story = state_.story;
  return key_battle() != nullptr && story.phase != StoryPhase::kWaiting &&
         has_heard(kPlayer, story.at, story.day);
}

void Campaign::run_story() {
  const KeyBattle* battle = key_battle();
  if (battle == nullptr) return;
  Story& story = state_.story;
  if (story.phase == StoryPhase::kWaiting) {
    if (state_.day >= story.next_day) open_key_battle(*battle);
    return;
  }
  const Fleet* force = story.force ? find_fleet(*story.force) : nullptr;
  if (force == nullptr) {  // Nobody else fights it, but it must never be able to block the story.
    restore_force(battle->from.value_or(battle->at));
    return;
  }
  if (!force->in_port() || in_battle(force->id)) return;
  if (story.phase == StoryPhase::kNotice) {
    if (state_.day < story.next_day) return;
    story.phase = StoryPhase::kOpen;
  }
  const PartyId power = force->owner;
  if (!(force->at == battle->at)) {
    execute(power, MoveFleet{force->id, battle->at});
    return;
  }
  if (!story.force_attacks) return;
  if (const auto target = defender(kPlayer, battle->at)) {
    if (!in_battle(*target)) execute(power, AttackFleet{force->id, *target});
  } else if (state_.systems[battle->at.index].owner == kPlayer) {
    lose_key_battle();  // Nobody came.
  } else {
    story.force_attacks = false;  // There is nobody to attack, so it waits for the player.
  }
}

void Campaign::open_key_battle(const KeyBattle& battle) {
  Story& story = state_.story;
  const StoryAct& act = *story_act();
  const SystemId start = battle.from.value_or(battle.at);
  if (story.battle == 0) {
    state_.parties[act.against.index].at_war = true;
    state_.parties[act.against.index].ally = false;
    state_.parties[act.against.index].strikes_from_day = state_.day + content_.powers.regroup_days;
    for (const PartyId party : act.truce) state_.parties[party.index].at_war = false;
    // A revolt is news from the colony itself, and anything else comes from the enemy.
    const SystemId origin = battle.rises.empty() ? start : battle.rises.front();
    report(EventKind::kActBegan, origin, kPlayer, act.against, act.id);
  }
  for (const SystemId system : battle.rises) {
    if (!(state_.systems[system.index].owner == kPlayer)) join(system, kPlayer, Way::kRevolt);
  }
  for (const std::size_t ship_class : battle.allies) {
    station(kPlayer, battle.at, new_ship(ship_class, unused_name(kPlayer)));
  }
  story.attempt = 0;
  story.force_attacks = battle.from.has_value();
  story.phase = story.force_attacks ? StoryPhase::kNotice : StoryPhase::kOpen;
  story.next_day = state_.day + content_.story.notice_days;
  restore_force(start);
  story.at = start;
  story.day = state_.day;
  report(EventKind::kKeyBattleNear, start, kPlayer, act.against, battle.id);
}

void Campaign::restore_force(SystemId at) {
  Story& story = state_.story;
  const PartyId power = story_act()->against;
  const KeyBattle& battle = *key_battle();
  if (!story.force || find_fleet(*story.force) == nullptr) story.force = add_fleet(power, at).id;
  std::vector<std::size_t> needed = battle.force;
  if (story.attempt > 0) {
    needed.insert(needed.end(), battle.reinforcements.begin(), battle.reinforcements.end());
  }
  // It hands its prizes over to the other ships of the faction. If it kept them, it would grow with
  // every victory, until nobody could beat it.
  std::vector<CampaignShip> prizes;
  std::vector<CampaignShip>& ships = own_fleet(power, *story.force)->ships;
  for (std::size_t i = 0; i < ships.size();) {
    if (!ships[i].taken_from) {
      ++i;
      continue;
    }
    prizes.push_back(std::move(ships[i]));
    ships.erase(ships.begin() + static_cast<std::ptrdiff_t>(i));
  }
  for (CampaignShip& ship : ships) {
    ship.condition = new_condition(ship_class(ship));
    ship.dock_until = 0;
    ship.repaired_share = 0.0;
    const auto same = std::ranges::find(needed, ship.ship_class);
    if (same != needed.end()) needed.erase(same);
  }
  for (const std::size_t missing : needed) {
    // The name has to be taken before the next one is picked.
    CampaignShip ship = new_ship(missing, unused_name(power));
    own_fleet(power, *story.force)->ships.push_back(std::move(ship));
  }
  if (prizes.empty()) return;
  Fleet& captured = add_fleet(power, at);
  captured.ships = std::move(prizes);
  // Left here, they would take the system that the squadron has just spared.
  if (!(state_.systems[at.index].owner == power)) retreat(captured);
}

void Campaign::settle_key_battle(bool player_holds_field) {
  const Fleet* force = find_fleet(*state_.story.force);
  if (player_holds_field || force == nullptr || battle_fleet(force->id).empty()) {
    win_key_battle();
  } else if (!state_.story.force_attacks || !defender(kPlayer, force->at)) {
    lose_key_battle();
  }
  // Otherwise another of the player's fleets still stands in its way, and is next.
}

void Campaign::win_key_battle() {
  Story& story = state_.story;
  const StoryAct& act = *story_act();
  const KeyBattle& battle = *key_battle();
  const SystemId at = battle.at;
  story.force.reset();  // Whoever is left joins the other ships of the faction.
  for (const SystemId system : battle.gains) {
    const int days = content_.courier_days(at, system);
    state_.rumors.push_back({system, state_.day + days, 0.0, act.against, kPlayer, true});
  }
  Purse& purse = state_.parties[kPlayer.index].purse;
  purse.materiel += battle.materiel;
  purse.intel += battle.intel;
  report(EventKind::kKeyBattleWon, at, kPlayer, act.against, battle.id);
  story.at = at;
  story.day = state_.day;
  story.attempt = 0;
  story.phase = StoryPhase::kWaiting;
  story.next_day = state_.day + content_.story.pause_days;
  if (++story.battle < act.battles.size()) return;
  story.battle = 0;
  if (++story.act < content_.story.acts.size()) return;
  story.phase = StoryPhase::kPeaceOffered;
  report(EventKind::kPeaceOffered, at, kPlayer, act.against);
}

void Campaign::lose_key_battle() {
  Story& story = state_.story;
  const KeyBattle& battle = *key_battle();
  const PartyId power = story_act()->against;
  const FleetId force = *story.force;
  const SystemId at = find_fleet(force)->at;
  ++story.attempt;
  report(EventKind::kKeyBattleLost, at, kPlayer, power, battle.id);
  story.at = at;
  story.day = state_.day;
  restore_force(at);
  if (!story.force_attacks) return;  // It stays where it is, for as long as it takes.
  if (!(state_.systems[battle.at.index].owner == kPlayer)) {
    story.force_attacks = false;
    return;
  }
  const auto held = std::ranges::count(state_.systems, kPlayer, &SystemState::owner);
  if (at == battle.at && held > 1) {
    execute(power, ConquerSystem{force});
    story.force_attacks = false;
    return;
  }
  // A key battle never takes the player's last system. The squadron goes home, and stays away
  // longer each time, so that even the poorest player can rebuild.
  story.phase = StoryPhase::kNotice;
  story.next_day = state_.day + story.attempt * content_.story.retry_days;
  if (!(at == *battle.from)) execute(power, MoveFleet{force, *battle.from});
}

void Campaign::expel(PartyId party, SystemId from) {
  for (Fleet& fleet : state_.fleets) {
    if (!(fleet.owner == party) || !fleet.in_port() || !(fleet.at == from)) continue;
    if (is_story_force(fleet.id)) continue;
    const bool ready = std::ranges::all_of(fleet.ships, [&](const CampaignShip& ship) {
      return ship.dock_until <= state_.day && fit(ship);
    });
    if (ready) retreat(fleet);
  }
}

void Campaign::give_up(SystemId system, PartyId to) {
  expel(state_.systems[system.index].owner, system);
  join(system, to, Way::kGivenUp);
}

Result Campaign::apply(PartyId from, const SignPeace&) {
  Story& story = state_.story;
  if (!(from == kPlayer) || story.phase != StoryPhase::kPeaceOffered ||
      !has_heard(kPlayer, story.at, story.day)) {
    return Result::kNoPeaceOffered;
  }
  // Nobody fights anymore, wherever they are. The treaty names a day late enough for all to hear.
  story.phase = StoryPhase::kPeace;
  state_.encounters.clear();
  std::erase_if(state_.rumors, [](const Rumor& rumor) { return rumor.abandons.has_value(); });
  for (PartyState& party : state_.parties) {
    party.at_war = false;
    party.missions.clear();
  }
  for (const auto& [system, party] : content_.story.borders) {
    state_.systems[system.index].revolt_ends.reset();
    const PartyId before = state_.systems[system.index].owner;
    if (before == party) continue;
    if (!(before == kPlayer)) expel(before, system);
    change_owner(system, party, "treaty");
  }
  report(EventKind::kPeaceSigned, seat(kPlayer).at, kPlayer, content_.story.acts.back().against);
  return Result::kAccepted;
}

}  // namespace sim::campaign
