class_name Level
extends RefCounted
## A level that is being made: the contents of a scenario file, and what was done to it. It knows how
## the parts of a level belong together, such as an objective and its target. Whether the result can
## be played is for the simulation to say. See LevelTools.

const MOST_UNDO := 200
## Anything bigger is not a level. Files may come from other people.
const MAX_FILE_BYTES := 1000000
const MOST_PARTS := 60
## In letters.
const LONGEST_LINE := 100
const LONGEST_BRIEFING := 2000
## How a ship moves when the battle begins. Files store it beside the velocity it stands for, which
## is all that the simulation reads. Ships from other files keep their velocity "as_is".
const MOVEMENTS: Array[String] = ["still", "ahead", "orbit_left", "orbit_right", "as_is"]
## Which side the target of an objective is on.
const TARGET_SIDES: Dictionary = {take = "enemy", destroy = "enemy", protect = "player"}
const OBJECTIVES: Array[String] = ["defeat", "destroy", "take", "protect", "wound"]
## What an objective needs besides a target.
const OBJECTIVE_VALUES: Dictionary = {take = {hold_seconds = 60.0, hold_radius = 60.0},
		protect = {until_seconds = 720.0}, wound = {share = 0.2}}

var data: Dictionary
var tools: LevelTools
## Limits, names and sizes from data/level_creator.json.
var guide: Dictionary

var _undo: Array[Dictionary] = []
var _redo: Array[Dictionary] = []
## What the last change was about, so that a number that is still being changed is one step to undo.
var _last_change := ""


func _init(level_tools: LevelTools, level_guide: Dictionary, contents: Dictionary) -> void:
	tools = level_tools
	guide = level_guide
	data = contents


## Reads a level, or returns null if the text is something else. Anything missing gets a usual value,
## so that an unfinished level can be opened too.
static func parse(level_tools: LevelTools, level_guide: Dictionary, text: String) -> Level:
	var json := JSON.new()
	var read: Variant = json.data if text.length() <= MAX_FILE_BYTES and json.parse(text) == OK else null
	if not read is Dictionary or not read.get("bodies") is Array or not read.get("ships") is Array \
			or read.bodies.size() + read.ships.size() > MOST_PARTS:
		return null
	var known: Array = level_tools.list_classes().map(
			func(entry: Dictionary) -> String: return entry.id)
	var clean: Dictionary = {}
	for key: String in read:
		clean[key] = read[key]
	for key: String in ["title", "goal", "briefing"]:
		clean[key] = str(read.get(key, "")).left(LONGEST_BRIEFING if key == "briefing" else LONGEST_LINE)
	clean.duration_seconds = _number(read.get("duration_seconds"), 1800.0)
	clean.start_scatter = _number(read.get("start_scatter"), 4.0)
	clean.script = read.script if read.get("script") is Array else []
	clean.bodies = []
	for body: Variant in read.bodies:
		if body is Dictionary:
			clean.bodies.append({position = _pair(body.get("position")), mu = _number(body.get("mu"), 1.0),
					radius = _number(body.get("radius"), 5.0),
					jump_radius = _number(body.get("jump_radius"), 100.0)})
	clean.ships = []
	for ship: Variant in read.ships:
		if not ship is Dictionary or str(ship.get("class")) not in known:
			continue
		var entry := {"name": str(ship.get("name", "")).left(40),
				"side": "enemy" if ship.get("side") == "enemy" else "player", "class": ship["class"],
				"position": _pair(ship.get("position")), "velocity": _pair(ship.get("velocity")),
				"heading_degrees": _number(ship.get("heading_degrees"), 0.0),
				"movement": ship.movement if str(ship.get("movement")) in MOVEMENTS else "as_is"}
		if _number(ship.get("arrives_at_seconds"), 0.0) > 0.0:
			entry.arrives_at_seconds = _number(ship.arrives_at_seconds, 0.0)
		clean.ships.append(entry)
	var objective: Dictionary = read.objective if read.get("objective") is Dictionary else {}
	var type: String = objective.type if str(objective.get("type")) in OBJECTIVES else "defeat"
	clean.objective = {type = type}
	if TARGET_SIDES.has(type):
		clean.objective.target = str(objective.get("target", ""))
	for key: String in OBJECTIVE_VALUES.get(type, {}):
		clean.objective[key] = _number(objective.get(key), OBJECTIVE_VALUES[type][key])
	if objective.get("withdraw") is bool and objective.withdraw:
		clean.objective.withdraw = true
	return Level.new(level_tools, level_guide, clean)


static func _number(value: Variant, otherwise: float) -> float:
	return float(value) if (value is float or value is int) and is_finite(value) else otherwise


static func _pair(value: Variant) -> Array:
	return [_number(value[0], 0.0), _number(value[1], 0.0)] if value is Array and value.size() == 2 \
			else [0.0, 0.0]


func text() -> String:
	return JSON.stringify(data, "  ", false) + "\n"


# --- Undo ---

## Remembers how things are before a change. Changes in a row with the same `about` count as one.
func remember(about := "") -> void:
	if about != "" and about == _last_change:
		return
	_last_change = about
	_undo.append(data.duplicate(true))
	if _undo.size() > MOST_UNDO:
		_undo.pop_front()
	_redo.clear()


## The next change is a new step, whatever it is about.
func finish_change() -> void:
	_last_change = ""


func can_undo() -> bool:
	return not _undo.is_empty()


func can_redo() -> bool:
	return not _redo.is_empty()


func undo() -> void:
	if can_undo():
		_redo.append(data)
		data = _undo.pop_back()
		_last_change = ""


func redo() -> void:
	if can_redo():
		_undo.append(data)
		data = _redo.pop_back()
		_last_change = ""


# --- Ships ---

func ships(side: String) -> Array:
	return data.ships.filter(func(ship: Dictionary) -> bool: return ship.side == side)


func has_room(side: String) -> bool:
	return ships(side).size() < guide.most_ships[side]


## Returns the number of the new ship. The position may be anywhere; the ship goes to the nearest
## place where it could start.
func add_ship(side: String, type: String, at: Vector2) -> int:
	remember()
	data.ships.append({"name": _free_name(side), "side": side, "class": type, "position": [0.0, 0.0],
			"velocity": [0.0, 0.0], "heading_degrees": 0.0, "movement": "orbit_left"})
	var index: int = data.ships.size() - 1
	_put(data.ships[index], _free_place(at))
	_aim_along(data.ships[index])
	_mend_objective()
	return index


## Returns the number of the copy, which starts beside the original.
func copy_ship(index: int) -> int:
	remember()
	var copy: Dictionary = data.ships[index].duplicate(true)
	copy.name = _free_name(copy.side)
	data.ships.append(copy)
	var beside := Vector2.from_angle(deg_to_rad(copy.heading_degrees)).orthogonal() * 25.0
	_put(copy, _free_place(place(copy) + beside))
	return data.ships.size() - 1


func remove_ship(index: int) -> void:
	remember()
	var name: String = data.ships[index].name
	data.ships.remove_at(index)
	data.script = data.script.filter(func(entry: Variant) -> bool:
		return entry is Dictionary and entry.get("ship") != name and entry.get("target") != name)
	_mend_objective()


## Returns why the name cannot be used, or "".
func rename_ship(index: int, name: String) -> String:
	var wanted := name.strip_edges()
	var old: String = data.ships[index].name
	if wanted == old:
		return ""
	if wanted == "":
		return "A ship needs a name"
	if data.ships.any(func(ship: Dictionary) -> bool: return ship.name == wanted):
		return "Another ship is already called %s" % wanted
	remember()
	_write_goal(func() -> void:
		data.ships[index].name = wanted
		for entry: Variant in data.script + [data.objective]:
			if entry is Dictionary:
				for key: String in ["ship", "target"]:
					if entry.get(key) == old:
						entry[key] = wanted)
	return ""


func set_side(index: int, side: String) -> void:
	remember()
	data.ships[index].side = side
	_mend_objective()


func set_class(index: int, type: String) -> void:
	remember()
	data.ships[index]["class"] = type


func set_movement(index: int, movement: String) -> void:
	remember()
	data.ships[index].movement = movement
	_set_off(data.ships[index])
	if movement.begins_with("orbit"):
		_aim_along(data.ships[index])


func set_heading(index: int, degrees: float) -> void:
	remember("heading %d" % index)
	data.ships[index].heading_degrees = snappedf(fposmod(degrees, 360.0), 0.1)
	_set_off(data.ships[index])


## 0 seconds means from the start.
func set_arrival(index: int, seconds: float) -> void:
	remember("arrival %d" % index)
	if seconds > 0.0:
		data.ships[index].arrives_at_seconds = seconds
	else:
		data.ships[index].erase("arrives_at_seconds")


## The nearest place where a ship could start without covering another one.
func _free_place(wanted: Vector2) -> Vector2:
	var at := tools.find_place(data.bodies, wanted)
	for i in range(1, 60):
		var found := at
		if not data.ships.any(func(ship: Dictionary) -> bool: return place(ship).distance_to(found) < 15.0):
			break
		# A golden-angle spiral tries every side, a little farther out each time.
		at = tools.find_place(data.bodies, wanted + Vector2.from_angle(i * 2.4) * 8.0 * sqrt(i))
	return at


func _free_name(side: String) -> String:
	var taken: Array = data.ships.map(func(ship: Dictionary) -> String: return ship.name)
	for name: String in guide.names[side]:
		if name not in taken:
			return name
	var number := 2
	while "%s %d" % [guide.names[side][0], number] in taken:
		number += 1
	return "%s %d" % [guide.names[side][0], number]


# --- Places ---

## Where a ship or a body is.
static func place(item: Dictionary) -> Vector2:
	return Vector2(item.position[0], item.position[1])


## Moves a ship or a body, called "ship" or "body". Whoever circles a body follows it.
func move(kind: String, index: int, to: Vector2) -> void:
	remember("move %s %d" % [kind, index])
	if kind == "ship":
		_put(data.ships[index], to)
	else:
		data.bodies[index].position = _tidy(to)
		_settle()


## Tenths are precise enough, and keep the files readable.
func _tidy(at: Vector2) -> Array:
	return [snappedf(at.x, 0.1), snappedf(at.y, 0.1)]


func _put(ship: Dictionary, at: Vector2) -> void:
	ship.position = _tidy(at)
	_set_off(ship)


## Every orbit depends on every body.
func _settle() -> void:
	for ship: Dictionary in data.ships:
		if ship.movement.begins_with("orbit"):
			_set_off(ship)


## Gives a ship the velocity of its movement. One that circles a body turns along with its course.
func _set_off(ship: Dictionary) -> void:
	var before := Vector2(ship.velocity[0], ship.velocity[1])
	var velocity := before
	match ship.movement:
		"still": velocity = Vector2.ZERO
		"ahead": velocity = Vector2.from_angle(deg_to_rad(ship.heading_degrees)) * guide.ahead_speed
		"orbit_left": velocity = tools.orbit_velocity(data.bodies, place(ship), 1.0)
		"orbit_right": velocity = tools.orbit_velocity(data.bodies, place(ship), -1.0)
	ship.velocity = [snappedf(velocity.x, 1e-6), snappedf(velocity.y, 1e-6)]
	if ship.movement.begins_with("orbit") and before.length() > 1e-5 and velocity.length() > 1e-5:
		ship.heading_degrees = snappedf(fposmod(ship.heading_degrees
				+ rad_to_deg(before.angle_to(velocity)), 360.0), 0.1)


func _aim_along(ship: Dictionary) -> void:
	var velocity := Vector2(ship.velocity[0], ship.velocity[1])
	if velocity.length() > 1e-5:
		ship.heading_degrees = snappedf(fposmod(rad_to_deg(velocity.angle()), 360.0), 0.1)


# --- Planets and moons ---

func add_body(kind: Dictionary, at: Vector2) -> int:
	remember()
	data.bodies.append({position = _tidy(at), mu = kind.mu, radius = kind.radius,
			jump_radius = kind.jump_radius})
	_settle()
	return data.bodies.size() - 1


func remove_body(index: int) -> void:
	remember()
	data.bodies.remove_at(index)
	_settle()


func set_body(index: int, key: String, value: float) -> void:
	remember("%s %d" % [key, index])
	data.bodies[index][key] = value
	_settle()


func set_body_kind(index: int, kind: Dictionary) -> void:
	remember()
	for key: String in ["mu", "radius", "jump_radius"]:
		data.bodies[index][key] = kind[key]
	_settle()


## What a body is usually called, by the kind it is closest to in size.
func body_name(index: int) -> String:
	var radius: float = data.bodies[index].radius
	var best: Dictionary = guide.body_kinds[0]
	for kind: Dictionary in guide.body_kinds:
		if absf(kind.radius - radius) < absf(best.radius - radius):
			best = kind
	return best.name


# --- The level as a whole ---

func set_text(key: String, value: String) -> void:
	remember("text " + key)
	data[key] = value


## Ships that the objective could be about.
func targets() -> Array:
	var side: String = TARGET_SIDES.get(data.objective.type, "")
	return ships(side).map(func(ship: Dictionary) -> String: return ship.name)


func set_objective(type: String) -> void:
	remember()
	_write_goal(func() -> void:
		var withdraw: bool = must_withdraw()
		data.objective = {type = type}
		if withdraw:
			data.objective.withdraw = true
		data.objective.merge(OBJECTIVE_VALUES.get(type, {}))
		_pick_target())


func set_target(name: String) -> void:
	remember()
	_write_goal(func() -> void: data.objective.target = name)


func set_objective_value(key: String, value: float) -> void:
	remember("objective " + key)
	_write_goal(func() -> void: data.objective[key] = value)


## Whether the player's ships have to leave before the battle ends. Files only mention it if so.
func must_withdraw() -> bool:
	return data.objective.get("withdraw", false)


func set_must_withdraw(on: bool) -> void:
	remember()
	_write_goal(func() -> void:
		data.objective.erase("withdraw")
		if on:
			data.objective.withdraw = true)


## After ships have changed, the target may be gone or on the wrong side.
func _mend_objective() -> void:
	if TARGET_SIDES.has(data.objective.type) and data.objective.target not in targets():
		_write_goal(_pick_target)


## Prefers stations, because most objectives are about one.
func _pick_target() -> void:
	if not TARGET_SIDES.has(data.objective.type):
		return
	var candidates := ships(TARGET_SIDES[data.objective.type])
	data.objective.target = "" if candidates.is_empty() else candidates[0].name
	for ship: Dictionary in candidates:
		if "station" in ship["class"]:
			data.objective.target = ship.name
			return


## Makes a change that the goal may depend on. The goal and the briefing follow the objective until
## somebody writes better ones.
func _write_goal(change: Callable) -> void:
	var before := usual_goal()
	change.call()
	for key: String in ["goal", "briefing"]:
		if data[key] in ["", before]:
			data[key] = usual_goal()


func usual_goal() -> String:
	var target: String = data.objective.get("target", "")
	match data.objective.type:
		"destroy": return "Destroy or seize %s." % target
		"take": return "Take %s and hold it." % target
		"protect": return "Protect %s for %d minutes." % [target, roundi(data.objective.until_seconds / 60.0)]
		"wound": return "Weaken the enemy by %d%%%s." % [roundi(100.0 * data.objective.share),
				", then withdraw" if must_withdraw() else ""]
	return "Put every enemy ship out of action."
