class_name Aftermath
extends RefCounted
## Explains in words why a battle went the way it did, for the window at its end. It only reads what
## the simulation recorded about each loss.

## Fighting on without shields for less than this is hard to avoid, so it is not worth mentioning.
const LONG_EXPOSURE := 20.0


## Why the objective was not met and how each ship was lost, then what to do better. Empty if
## there is nothing to learn from.
static func explain(battle: BattleView) -> Array[String]:
	var lines: Array[String] = []
	var objective := _objective(battle)
	if objective != "":
		lines.append(objective)
	var losses: Array = battle.ships.filter(is_loss)
	for ship: Dictionary in losses:
		lines.append(describe(ship))
	var advice := _advice(battle, losses)
	if advice != "":
		lines.append(advice)
	return lines


## Whether one of the player's own ships is lost. One without air is, even if it gets home.
static func is_loss(ship: Dictionary) -> bool:
	return not ship.enemy and not ship.loss.is_empty()


## What happened to a ship, such as "Kind Regards was disabled after fighting on for 1:20 without
## shields, with 3 enemies shooting at it."
static func describe(ship: Dictionary) -> String:
	var text := "%s %s" % [ship.name, _fate(ship)]
	if ship.loss.exposed_seconds >= LONG_EXPOSURE:
		text += " after fighting on for %s without shields" % Hud.time_text(ship.loss.exposed_seconds)
	if ship.loss.attackers > 1:
		text += ", with %d enemies shooting at it" % ship.loss.attackers
	return text + "."


static func _fate(ship: Dictionary) -> String:
	if ship.air_lost:
		return "lost its air"
	match ship.status:
		"surrendered":
			return "surrendered"
		"mutinied":
			return "was lost to a mutiny"
		"seized":
			return "was seized"
		"destroyed":
			# Gunfire only destroys ships that have no hull left.
			if ship.hull > 0.0:
				return "drifted into a planet without engines" if "engines" in ship.failed \
						else "flew into a planet"
			return "was destroyed"
	return "was left without a crew" if "crew" in ship.failed else "was disabled"


## Only for battles about a single target, where the reason is easy to miss.
static func _objective(battle: BattleView) -> String:
	var objective: Dictionary = battle.setup.objective
	if objective.is_empty() or objective.target < 0 or battle.state.objective_status == "met" \
			or battle.survival.fighting:  # Survival has a title of its own for this.
		return ""
	var target: Dictionary = battle.ships[objective.target]
	match objective.type:
		"take":
			if target.status == "destroyed":
				return "%s was destroyed, but this battle was about taking it whole." % target.name
			if not battle.state.target_taken:
				return "%s was never disabled or seized." % target.name
			return "%s was taken, but not held for long enough." % target.name
		"destroy":
			return "%s was not destroyed or seized." % target.name
		"protect":
			return "" if target.status == "active" else "%s was lost." % target.name
	return ""


## The one thing that would have helped most.
static func _advice(battle: BattleView, losses: Array) -> String:
	if losses.any(func(ship: Dictionary) -> bool: return ship.loss.exposed_seconds >= LONG_EXPOSURE):
		return ("Next time: when a warning says that a ship is in trouble, pull it back with %s or the "
				+ "button in the warning. Out of reach of the enemy, its power and shields soon return.") \
				% battle.settings.input_name("pull_back")
	if losses.any(func(ship: Dictionary) -> bool: return ship.loss.attackers > 1):
		return "Next time: fight fewer of them at once. Ships that chase you leave the others behind."
	return ""
