#pragma once

#include <cstdint>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <optional>

#include "sim/campaign/campaign.hpp"
#include "sim/fleet/battle.hpp"

namespace client {

// Lets Godot scripts play a campaign. It only translates: every rule lives in the simulation.
// Whatever it returns is what the player knows, not what is true. Systems and parties are numbered
// as in campaign::Content. Orders return an empty string, or why they were refused.
class CampaignSim : public godot::RefCounted {
  GDCLASS(CampaignSim, godot::RefCounted)

 public:
  // Both return an empty string or an error message. Every other method requires one of them to
  // have succeeded.
  godot::String start(const godot::String& data_dir, int64_t seed);
  godot::String load(const godot::String& data_dir, const godot::String& text);
  godot::String save() const;
  // `legend` is whether an earlier last stand is remembered, and `campaign` a number that no other
  // campaign has.
  void set_admiral(const godot::String& name, const godot::PackedStringArray& pronouns,
                   bool relaxed, bool legend, int64_t campaign);

  // Advances by one day. Returns false while a battle is waiting for the player.
  bool step();

  godot::Dictionary get_state() const;
  godot::Array get_systems() const;
  godot::Array get_parties() const;
  godot::Array get_fleets() const;
  // Every ship class that can still be built, with its price.
  godot::Array get_prices() const;
  // What reached the player today, and everything they remember, oldest first.
  godot::Array get_news() const;
  godot::Array get_log() const;
  // Days until an order can reach a system. Zero where the admiral is.
  int64_t courier_days(int64_t system) const;
  // Systems on the way there where an enemy who may catch the courier was last seen.
  godot::Array courier_dangers(int64_t system) const;
  // Days between two systems in good weather.
  int64_t travel_days(int64_t from, int64_t to) const;

  // The systems to pass through, ending with the last.
  godot::Array find_route(int64_t from, int64_t to) const;

  // The battle waiting for the player, or an empty dictionary.
  godot::Dictionary get_battle() const;
  // Lets automatic commanders fight it. The player hears how it went when the news arrives.
  void fight();

  godot::String move_fleet(int64_t fleet, int64_t to);
  // A negative fleet gives the ship a new one of its own.
  godot::String transfer_ship(int64_t ship, int64_t to);
  godot::String repair_ship(int64_t ship, double share);
  godot::String build_ship(int64_t at, const godot::String& ship_class, const godot::String& name);
  godot::String scrap_ship(int64_t ship);
  godot::String name_flagship(int64_t ship);
  godot::String cede_system(int64_t system, int64_t to);
  godot::String attack(int64_t fleet, int64_t target);
  // Attacks a band in its lair, where only a fleet with the admiral aboard can look for it.
  godot::String attack_lair(int64_t fleet, int64_t band);
  godot::String raid(int64_t fleet);
  godot::String conquer(int64_t fleet);
  godot::String send_aid(int64_t system, double materiel);
  godot::String call_revolt(int64_t system);
  // An order that only needs the other party, by name. See the source for the names.
  godot::String deal(const godot::String& what, int64_t party);
  godot::String buy_back_ship(int64_t ship);
  godot::String sign_peace();
  godot::String fight_on();

  // For BattleSim, not for scripts.
  std::optional<sim::Scenario> battle_scenario() const;
  std::uint64_t battle_seed() const;
  void conclude(const sim::Battle& battle);

 protected:
  static void _bind_methods();

 private:
  godot::String submit(const sim::campaign::Command& command);
  godot::Dictionary describe_event(const sim::campaign::Event& event, int heard) const;
  godot::Dictionary describe_ship(const sim::campaign::SeenShip& ship) const;
  godot::Dictionary describe_own_ship(const sim::campaign::SeenShip& ship) const;

  std::optional<sim::campaign::Campaign> campaign_;
};

}  // namespace client
