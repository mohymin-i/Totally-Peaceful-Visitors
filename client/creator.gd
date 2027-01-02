class_name LevelCreator
extends Node
## Runs the level creator: the list of levels, their files, and what the player does on the map. Every
## change is saved at once, and undo covers mistakes, so there is nothing to forget.

## What the select button does on the map, so that one button is enough: mode, name and explanation.
const CLICK_MODES: Array[Array] = [
	["select", "Select", "Clicks choose a ship or a planet, and dragging moves it."],
	["move", "Move here", "Clicks move whatever is chosen to that point."],
	["turn", "Turn here", "Clicks turn the chosen ship toward that point."],
]
## Shorter drags count as a click.
const DRAG_PIXELS := 8.0

var battle: BattleView
var hud: Hud
var map: LevelMap
var panels: CreatorPanels

var tools: LevelTools
## Limits, names and sizes from data/level_creator.json.
var guide: Dictionary = {}
var classes: Array = []
## The open level, or null, and the name of its file without the extension.
var level: Level
var file := ""
## Whether the map of the level is on screen, and whether it is being played.
var active := false
var playing := false
## What is chosen: "ship", "body" or "", and its number.
var kind := ""
var index := -1
var click_mode := "select"
## Why the level cannot be played yet, or "".
var problem := ""
## The boundary and the bodies, for the map.
var space: Dictionary = {outline = PackedVector2Array(), bodies = []}
## Where levels are kept. Tests replace it, so that they never touch a player's levels.
var save_dir := "user://levels"

var _drag_start := Vector2.INF
var _is_dragging := false
## Grows whenever trial battles start or stop, so that older ones notice.
var _trials := 0


## Runs before the panels start, and they need all of these.
func _enter_tree() -> void:
	battle = get_parent()
	hud = $"../Layer/Hud"
	map = $"../LevelMap"
	map.creator = self
	map.battle = battle
	panels = $"../Layer/CreatorPanels"
	panels.creator = self


# --- Menu ---

## Loads what the creator needs. Returns whether that worked, and says so if not.
func _prepare() -> bool:
	tools = LevelTools.new()
	var error := tools.load(battle.data_dir)
	var read: Variant = JSON.parse_string(FileAccess.get_file_as_string(
			battle.data_dir.path_join("level_creator.json")))
	if error == "" and not read is Dictionary:
		error = "level_creator.json is missing or damaged."
	if error != "":
		hud.show_error(error)
		return false
	guide = read
	classes = tools.list_classes()
	return true


func show_menu() -> void:
	close()
	battle.close_battle()
	if not _prepare():
		return
	hud.show_window("Level creator", "Make battles of your own and play them. Each level is a file. To "
			+ "share one, send the file, and whoever gets it puts it in the same folder.", [
			["Open the folder", _open_folder], ["Back", hud.show_menu]])
	hud.add_choice("New level", show_new)
	for name: String in list_files():
		var found := _read(name)
		if found == null:
			_add_note("%s.json is not a level." % name)
			continue
		var reason := tools.check(found.text())
		hud.add_choice(_title(found), show_level.bind(name)).autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		_add_note(found.data.goal if reason == "" else "Not ready to play: %s." % reason)
	hud.focus_window()


func _open_folder() -> void:
	var folder := ProjectSettings.globalize_path(save_dir)
	DirAccess.make_dir_recursive_absolute(folder)
	OS.shell_open(folder)
	show_menu()


## Names of the files with levels, without the extension.
func list_files() -> Array:
	if not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path(save_dir)):
		return []
	return Array(DirAccess.get_files_at(save_dir)).filter(
			func(name: String) -> bool: return name.get_extension() == "json").map(
			func(name: String) -> String: return name.get_basename())


func _read(name: String) -> Level:
	return Level.parse(tools, guide, FileAccess.get_file_as_string(_path(name)))


func _path(name: String) -> String:
	return save_dir.path_join(name + ".json")


func _title(of: Level) -> String:
	return of.data.title if of.data.title.strip_edges() != "" else "Untitled"


## A new level begins with an even fight or as a copy of a challenge, because an empty map says
## little about what a level needs.
func show_new() -> void:
	hud.show_window("New level", "Start from something that works, and change whatever you like.",
			[["Back", show_menu]])
	hud.add_choice("A planet and two ships", _begin.bind(JSON.stringify(guide.new_level), "Untitled"))
	for entry: Array in battle.list_battles():
		var text := FileAccess.get_file_as_string(
				battle.data_dir.path_join("scenarios").path_join(entry[0] + ".json"))
		hud.add_choice("Copy of %s" % entry[1], _begin.bind(text, "%s, altered" % entry[1]))
		_add_note(entry[2])
	hud.focus_window()


func _begin(text: String, title: String) -> void:
	var fresh := Level.parse(tools, guide, text)
	if fresh == null:
		hud.show_error("That challenge cannot be read.")
		return
	fresh.data.title = title
	fresh.data.erase("menu_order")  # Its place in a list it is not part of.
	level = fresh
	file = _free_file(title)
	edit()


## A file name that is not taken yet and works on every system.
func _free_file(title: String) -> String:
	var plain := RegEx.create_from_string("[^a-z0-9]+").sub(title.to_lower(), "_", true)
	plain = plain.trim_prefix("_").left(40).trim_suffix("_")
	if plain == "":
		plain = "level"
	var name := plain
	var number := 2
	while FileAccess.file_exists(_path(name)):
		name = "%s_%d" % [plain, number]
		number += 1
	return name


## What can be done with one level.
func show_level(name: String) -> void:
	var found := _read(name)
	if found == null:
		show_menu()
		return
	level = found
	file = name
	problem = tools.check(level.text())
	hud.show_window(_title(level), "%s\n\n%s" % [level.data.goal, _summary()], [["Back", show_menu]])
	if problem == "":
		hud.add_choice("Play", play)
	hud.add_choice("Edit", edit)
	hud.add_choice("Make a copy", _copy)
	hud.add_choice("Delete", _ask_delete)
	hud.focus_window()


func _summary() -> String:
	var late: int = level.data.ships.filter(
			func(ship: Dictionary) -> bool: return ship.has("arrives_at_seconds")).size()
	var text := "Your side has %d, the enemy %d%s." % [level.ships("player").size(),
			level.ships("enemy").size(), "" if late == 0 else ", and %d of all these arrive later" % late]
	return text if problem == "" else "%s\n\nNot ready to play: %s." % [text, problem]


func _copy() -> void:
	level.data.title = "%s, copy" % _title(level)
	file = _free_file(level.data.title)
	_store()
	show_level(file)


func _ask_delete() -> void:
	hud.show_window("Delete %s?" % _title(level), "Its file is moved to the trash.", [
			["Delete", _delete], ["Back", show_level.bind(file)]])


func _delete() -> void:
	# Not every system has a trash for this folder, and deleting for good is not what was promised.
	if OS.move_to_trash(ProjectSettings.globalize_path(_path(file))) != OK:
		hud.show_window("The level is still there", "It could not be moved to the trash. You can delete "
				+ "its file yourself: %s.json" % file, [["Back", show_level.bind(file)]])
		return
	show_menu()


func _add_note(text: String) -> void:
	var note := hud.add_label(hud.window_content, 14)
	note.text = text
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART


# --- Editing ---

func edit() -> void:
	kind = ""
	index = -1
	set_click_mode("select")
	_show_map()
	changed()
	# The panels have to find their places before the map can be fitted between them.
	await get_tree().process_frame
	await get_tree().process_frame
	if active:
		map.reset()


func _show_map() -> void:
	battle.close_battle()
	battle.map.hide()
	hud.hide_panels()
	hud.close_window()
	playing = false
	active = true
	map.show()
	panels.show()


## Puts the level away. It is saved already.
func close() -> void:
	_hide_map()
	playing = false
	level = null
	_trials += 1


func _hide_map() -> void:
	active = false
	_drag_start = Vector2.INF
	_is_dragging = false
	map.hide()
	panels.hide()
	battle.map.show()


## Called after every change to the level. While something is dragged, the file can wait.
func changed(store := true) -> void:
	var known: int = level.data.ships.size() if kind == "ship" else level.data.bodies.size()
	if kind != "" and index >= known:
		kind = ""
		index = -1
	problem = tools.check(level.text())
	var described := tools.describe_space(level.data.bodies)
	var bodies: Array = []
	for i: int in level.data.bodies.size():
		bodies.append({position = Level.place(level.data.bodies[i]), radius = level.data.bodies[i].radius,
				safe_radius = described.safe_radii[i]})
	space = {outline = described.outline, bodies = bodies}
	map.allow(space.outline)
	if store:
		_store()
	panels.refresh()


func _store() -> void:
	if not SafeFile.write(_path(file), level.text()):
		panels.announce("The level could not be saved. Is the disk full?")


func class_info(id: String) -> Dictionary:
	for entry: Dictionary in classes:
		if entry.id == id:
			return entry
	return {}


func choose(new_kind: String, new_index: int) -> void:
	panels.finish_typing()
	level.finish_change()
	kind = new_kind
	index = new_index
	panels.refresh()


## Steps through every ship and then every body.
func cycle(direction: int) -> void:
	var ships: int = level.data.ships.size()
	var total: int = ships + level.data.bodies.size()
	if total == 0:
		return
	var now := index + (ships if kind == "body" else 0) if kind != "" else (-1 if direction > 0 else 0)
	var next := posmod(now + direction, total)
	choose("ship" if next < ships else "body", next if next < ships else next - ships)
	panels.announce(describe(kind, index))


func add_ship(side: String, type: String) -> void:
	choose("ship", level.add_ship(side, type, map.to_world(panels.free_area().get_center())))
	changed()
	panels.announce("%s is added. Move it where you want it." % level.data.ships[index].name)


## Puts a new body where it is as far from all others as the boundary allows.
func add_body(body_kind: Dictionary) -> void:
	var best := map.to_world(panels.free_area().get_center())
	var most := -1.0
	for point: Vector2 in space.outline:
		var least := INF
		for body: Dictionary in space.bodies:
			least = minf(least, point.distance_to(body.position) - float(body.radius))
		if least > most:
			most = least
			best = point
	choose("body", level.add_body(body_kind, best))
	changed()
	panels.announce("%s is added. Move it where you want it." % level.body_name(index))


func copy_chosen() -> void:
	if kind == "ship" and level.has_room(level.data.ships[index].side):
		choose("ship", level.copy_ship(index))
		changed()


func remove_chosen() -> void:
	panels.finish_typing()
	if kind == "ship":
		level.remove_ship(index)
	elif kind == "body":
		level.remove_body(index)
	choose("", -1)
	changed()


func undo() -> void:
	panels.finish_typing()
	level.undo()
	changed()


func redo() -> void:
	level.redo()
	changed()


func move_chosen(to: Vector2) -> void:
	if kind == "":
		panels.announce("Choose a ship or a planet first.")
		return
	level.finish_change()
	level.move(kind, index, to)
	level.finish_change()
	changed()


func turn_chosen(toward: Vector2) -> void:
	if kind != "ship":
		panels.announce("Choose a ship first.")
		return
	level.set_heading(index, rad_to_deg((toward - Level.place(level.data.ships[index])).angle()))
	changed()


func set_click_mode(mode: String) -> void:
	click_mode = mode
	panels.refresh()


# --- Playing ---

func play() -> void:
	panels.finish_typing()
	problem = tools.check(level.text())
	if problem != "":
		panels.announce("Not ready to play: %s." % problem)
		return
	_hide_map()
	playing = true
	battle.new_battle(int(Time.get_unix_time_from_system()))


## Lets automatic commanders fight the level, so that its maker can see whether it is fair. One
## battle a frame, so that the window can be closed.
func run_trials() -> void:
	if problem != "":
		panels.announce("Not ready to play: %s." % problem)
		return
	_trials += 1
	var number := _trials
	var text := level.text()
	var count: int = guide.trial_battles
	var won := 0
	var seconds := 0.0
	hud.show_window("Trial battles", "Automatic commanders take their places...",
			[["Close", func() -> void: _trials += 1]])
	for i in count:
		await get_tree().process_frame
		await get_tree().process_frame
		if _trials != number:
			return
		var result := tools.fight(text, i + 1, battle.difficulty.id)
		if result.is_empty():
			return
		won += 1 if result.score > 0.0 else 0
		seconds += result.seconds
		hud.set_window_text("Battle %d of %d is over. Your side has won %d." % [i + 1, count, won])
	hud.set_window_text(("Automatic commanders fought it %d times, with the enemy on %s. Your side won %d, "
			+ "and a battle took %s on average.\n\n%s\n\nPeople fight better than this in some ways and worse in "
			+ "others, so take it as a rough guide.") % [count, battle.difficulty.name, won,
			Hud.time_text(seconds / count), _verdict(float(won) / count)])


func _verdict(share: float) -> String:
	if share >= 0.9:
		return "That looks easy."
	if share >= 0.6:
		return "That leans your way."
	if share > 0.4:
		return "That looks even."
	return "That leans the enemy's way." if share > 0.1 else "That looks very hard."


# --- Words ---

func describe(item_kind: String, item: int) -> String:
	if item_kind == "body":
		return "%s, %s" % [level.body_name(item), _where(Level.place(level.data.bodies[item]), item == 0)]
	var ship: Dictionary = level.data.ships[item]
	var text := "%s%s, %s, %s, facing %s" % ["Enemy " if ship.side == "enemy" else "", ship.name,
			class_name_of(ship["class"]), _where(Level.place(ship), false),
			Hud.compass(deg_to_rad(ship.heading_degrees))]
	return text + (", arrives at %s" % Hud.time_text(ship.arrives_at_seconds)
			if ship.has("arrives_at_seconds") else "")


func _where(at: Vector2, is_first: bool) -> String:
	if is_first or level.data.bodies.is_empty():
		return "at %d, %d" % [roundi(at.x), roundi(at.y)]
	var offset := at - Level.place(level.data.bodies[0])
	return "%d %s of the first planet" % [roundi(offset.length()), Hud.compass(offset.angle())]


func class_name_of(id: String) -> String:
	return id.replace("_", " ")


# --- Input ---

func _unhandled_input(event: InputEvent) -> void:
	if not active or hud.is_blocking():
		return
	var settings := battle.settings
	if event is InputEventMouseMotion:
		map.hide_pointer()
		if settings.is_held("map_pan"):
			map.pan(event.relative)
		elif _drag_start != Vector2.INF:
			_drag(event.position)
	elif event is InputEventMouseButton and event.button_index in [MOUSE_BUTTON_WHEEL_UP,
			MOUSE_BUTTON_WHEEL_DOWN]:
		if event.pressed:
			map.zoom_at(event.position, BattleView.ZOOM_STEP if event.button_index == MOUSE_BUTTON_WHEEL_UP
					else 1.0 / BattleView.ZOOM_STEP)
	elif event is InputEventKey and event.pressed and event.is_command_or_control_pressed():
		if event.keycode == KEY_Z and not event.shift_pressed:
			undo()
		elif event.keycode in [KEY_Y, KEY_Z]:
			redo()
	elif (event is InputEventMouseButton or event is InputEventKey) and not event.is_echo():
		var action := settings.action_for(event)
		if event.is_pressed():
			_on_action(action, event)
		elif action == "map_select":
			_drop()


func _on_action(action: String, event: InputEvent) -> void:
	var at: Vector2 = event.position if event is InputEventMouseButton else map.pointer()
	panels.finish_typing()
	match action:
		"map_select":
			if click_mode == "move":
				move_chosen(map.to_world(at))
			elif click_mode == "turn":
				turn_chosen(map.to_world(at))
			else:
				_select_at(at)
				_drag_start = at if kind != "" else Vector2.INF
		"pointer_select":
			_select_at(at)
			if kind != "":
				panels.announce(describe(kind, index))
		"map_order", "set_course":
			move_chosen(map.to_world(at))
		"face":
			turn_chosen(map.to_world(at))
		"next_target":
			cycle(1)
		"previous_target":
			cycle(-1)
		"report":
			panels.show_report()
		"help":
			panels.show_help()
		"hide_panels":
			panels.toggle()
		"reset_view":
			map.reset()
		"zoom_in":
			map.zoom_at(at, BattleView.ZOOM_STEP)
		"zoom_out":
			map.zoom_at(at, 1.0 / BattleView.ZOOM_STEP)


func _select_at(screen: Vector2) -> void:
	var hit := map.item_at(screen)
	choose(hit[0] if not hit.is_empty() else "", hit[1] if not hit.is_empty() else -1)


func _drag(screen: Vector2) -> void:
	if not _is_dragging and screen.distance_to(_drag_start) < DRAG_PIXELS:
		return
	if not _is_dragging:
		_is_dragging = true
		level.finish_change()
	level.move(kind, index, map.to_world(screen))
	changed(false)


func _drop() -> void:
	if _is_dragging:
		level.finish_change()
		changed()
	_is_dragging = false
	_drag_start = Vector2.INF
