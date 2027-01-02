#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "sim/fleet/command.hpp"
#include "sim/fleet/rules.hpp"
#include "sim/physics/orbit.hpp"

namespace sim {

enum class Side { kPlayer, kEnemy };

enum class ShipStatus {
  kNotArrived,
  kActive,
  kDisabled,
  kDestroyed,
  kSeized,
  kDeparted,
  kSurrendered,
  kMutinied,  // Its own crew has taken it and no longer fights.
};

// What a crew does when its morale is broken: first it wavers, then it may mutiny.
enum class Unrest { kNone, kWavering, kMutiny };

struct CourseOrder {
  std::vector<Vec2> waypoints;
  std::size_t next = 0;
  std::optional<double> final_heading;
  Vec2 start;  // Where the ship was when it got the order.

  Vec2 previous() const { return next == 0 ? start : waypoints[next - 1]; }
  bool on_last() const { return next + 1 == waypoints.size(); }
};
struct RangeOrder {
  ShipId target;
  double range = 0.0;
};
struct OrbitOrder {
  std::size_t body = 0;
  double radius = 0.0;
  // +1 counterclockwise, -1 clockwise.
  double turn = 1.0;
};
struct CrashOrder {
  std::size_t body = 0;
};
struct RetreatOrder {};

// No order means the ship acts on its stance.
using Order = std::variant<std::monostate, CourseOrder, RangeOrder, OrbitOrder, CrashOrder,
                           RetreatOrder>;

// The latest shots from one enemy ship.
struct Attack {
  ShipId from;
  double bearing = 0.0;  // From the target toward the shooter.
  double seconds_ago = 0.0;
};

// How a ship was put out of the fight, so that its commander can learn from it.
struct Loss {
  double at_seconds = 0.0;
  // For how long it had been fighting on without shields.
  double exposed_seconds = 0.0;
  // How many enemy ships were shooting at it.
  int attackers = 0;
};

// What a ship keeps between battles. Its power is always restored by then.
struct ShipCondition {
  double hull = 0.0;
  PerGauge<double> gauges;
  double population = 0.0;
  double fighters = 0.0;
  int boarding_craft = 0;
};

struct Ship {
  std::string name;
  Side side = Side::kPlayer;
  ShipClass ship_class;
  Motion motion;
  double heading = 0.0;
  double arrives_at_seconds = 0.0;

  ShipStatus status = ShipStatus::kActive;
  double hull = 0.0;
  PerGauge<double> gauges;
  // Set when a gauge reaches zero, until it has been repaired far enough to work again.
  PerGauge<bool> failed;
  // What the repair crews were told to work on. Without an order they decide for themselves.
  std::optional<Gauge> repairs;
  // How long the ship has been without air, and then how long its vital crew has been alone.
  double airless_seconds = 0.0;
  // Only the vital crew in sealed compartments is left. The ship still fights, but not for long,
  // and it is lost even if it gets home.
  bool air_lost = false;
  double population = 0.0;
  Unrest unrest = Unrest::kNone;
  // For how long, not counting time in which a wavering crew was left in peace.
  double unrest_seconds = 0.0;
  // Whether the ship spares enemies who have surrendered.
  bool quarter = true;
  // Fired on after it had surrendered.
  bool betrayed = false;
  // Lost to a mutiny for good, and not only for this battle.
  bool deserted = false;
  // Crew taken alive when the ship was seized.
  double captives = 0.0;
  double power = 0.0;
  // Set when an attack uses up the last power, until the ship has recovered enough of it.
  bool shields_down = false;
  int boarding_craft = 0;
  // Fighters aboard. Fractions are damaged craft.
  double fighters = 0.0;
  // Seconds until fighters that landed can launch again.
  double rearm_seconds = 0.0;
  // Seconds until each battery can fire again, in the class's battery order.
  std::vector<double> reloads;

  Order order;
  Vec2 hold_position;
  std::optional<double> ordered_heading;
  std::optional<ShipId> target;
  double shield_share = 0.5;
  Stance stance = Stance::kStandard;
  // Set while a cautious ship pulls back to regain power.
  bool withdrawing = false;

  // Share of engine power used on the last tick.
  double thrust_used = 0.0;
  // Seconds since an enemy last shot at the ship, whether or not it hit. Starts out rested.
  double quiet_seconds = 1e9;
  // Whether that was too recent for the ship to rest.
  bool under_fire = false;
  // Who fired guns at the ship lately, and whether that puts it in crossfire.
  std::vector<Attack> attacks;
  bool in_crossfire = false;
  // For how long it has been under fire since its shields collapsed.
  double exposed_seconds = 0.0;
  // Set once, when the ship is out of the fight.
  std::optional<Loss> loss;

  bool active() const { return status == ShipStatus::kActive; }
  // Whether someone aboard can steer: its own crew or a prize crew, with engines that work.
  // Without them a ship only drifts, and nothing keeps it from falling.
  bool under_control() const {
    return can_maneuver() && !failed[Gauge::kEngines] && present() &&
           status != ShipStatus::kDisabled;
  }
  // Still physically present, working or not.
  bool present() const {
    return status != ShipStatus::kNotArrived && status != ShipStatus::kDestroyed &&
           status != ShipStatus::kDeparted;
  }
  bool can_maneuver() const { return ship_class.max_acceleration > 0.0; }
  double power_fraction() const { return power / ship_class.power_capacity; }
  double hull_fraction() const { return hull / ship_class.hull; }
  // Full for a gauge that the class does not have.
  double gauge_fraction(Gauge gauge) const {
    const double total = ship_class.gauges[gauge];
    return total > 0.0 ? gauges[gauge] / total : 1.0;
  }
};

}  // namespace sim
