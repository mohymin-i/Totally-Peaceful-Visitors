class_name Tutorial
extends RefCounted
## Walks through the lessons of a scenario. It only watches what the player does and never gives
## orders itself, so everything here works exactly as it does in other battles.

## What can complete a lesson. Scenario files refer to these names.
const CHECKS: Array[String] = ["view", "paused", "running", "selected", "course", "facing", "fleet",
		"fast", "attacking", "worn", "resting", "fighters", "taken", "alongside", "party", "met", "left"]
const WORN_POWER := 0.85

var battle: BattleView
var lessons: Array
var index := 0
## The current lesson was complete before it began, so it waits for the player to read it.
var already_done := false

var _view: Array


func _init(for_battle: BattleView, from_lessons: Array) -> void:
	battle = for_battle
	lessons = from_lessons


func begin() -> void:
	index = 0
	_enter()


func is_over() -> bool:
	return index >= lessons.size()


## The objective can no longer be met, so later lessons cannot be finished.
func is_stuck() -> bool:
	return not is_over() and battle.state.objective_status == "failed"


func advance() -> void:
	index += 1
	_enter()


## Moves on when the player has done what the lesson asks.
func update() -> void:
	# Windows pause the battle, which must not count as the player pausing it.
	if is_over() or already_done or battle.hud.is_blocking():
		return
	if _is_done(lessons[index]):
		advance()


func title() -> String:
	var part: String = lessons[index].part
	var steps := lessons.filter(func(lesson: Dictionary) -> bool: return lesson.part == part)
	return "%s, step %d of %d: %s" % [part, steps.find(lessons[index]) + 1, steps.size(),
			lessons[index].title]


## Whether the current lesson is about a ship, so that the map can mark it.
func points_at(ship: String) -> bool:
	return not is_over() and ship in lessons[index].get("show", [])


## The text of the lesson, with the player's own keys.
func text() -> String:
	var values: Dictionary = {rest_delay = roundi(battle.setup.rest_delay_seconds)}
	for action: String in Settings.ACTIONS:
		values[action] = battle.settings.input_name(action)
		values["press_" + action] = battle.settings.press_name(action)
	return lessons[index].text.format(values)


func _enter() -> void:
	_view = battle.map.view()
	already_done = not is_over() and _is_done(lessons[index])


func _is_done(lesson: Dictionary) -> bool:
	var own: Array = battle.ships.filter(func(ship: Dictionary) -> bool:
		return not ship.enemy and ship.status == "active")
	var target: int = battle.setup.objective.target
	var boarding: bool = battle.ships[target].status == "seized" or battle.state.parties.any(
			func(party: Dictionary) -> bool: return party.target == target)
	match lesson.done:
		"view":
			return battle.map.view() != _view
		"paused":
			return battle.paused
		"running":
			return not battle.paused
		"selected":
			return battle.selected.size() == 1 \
					and battle.ships[battle.selected[0]].name == lesson.ship
		"course":
			return own.any(func(ship: Dictionary) -> bool: return ship.order == "course")
		"facing":
			return own.any(func(ship: Dictionary) -> bool:
				return ship.fixed_facing or ship.planned_facing)
		"fleet":
			return battle.selected.size() == own.size()
		"fast":
			return battle.speed >= 2.0
		"attacking":
			return own.any(func(ship: Dictionary) -> bool: return ship.target == target) \
					or battle.state.target_taken
		"worn":
			return own.any(func(ship: Dictionary) -> bool:
				return ship.under_fire and ship.power < WORN_POWER) or battle.state.target_taken
		"resting":
			return not own.any(func(ship: Dictionary) -> bool: return ship.under_fire)
		"fighters":
			return battle.state.swarms.any(func(swarm: Dictionary) -> bool:
				return not swarm.enemy and swarm.target == target)
		"taken":
			return battle.state.target_taken
		"alongside":
			return boarding or range(battle.ships.size()).any(func(ship: int) -> bool:
				return not battle.ships[ship].enemy and battle.sim.check_boarding(ship, target) == "")
		"party":
			return boarding
		"met":
			return battle.state.objective_status == "met"
		"left":
			return battle.state.finished
	push_error("Unknown lesson check: %s" % lesson.done)
	return true
