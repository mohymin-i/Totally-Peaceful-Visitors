class_name CreatorPanels
extends Control
## Panels and windows of the level creator. Widgets and windows come from Hud, so that every part of
## the game looks and behaves the same. Everything that can be done on the map also works from here.

const MOVEMENT_NAMES: Dictionary = {still = "Standing still", ahead = "Straight ahead",
		orbit_left = "In orbit, counterclockwise", orbit_right = "In orbit, clockwise",
		as_is = "As in the file"}
const OBJECTIVE_NAMES: Dictionary = {defeat = "Put every enemy ship out of action",
		destroy = "Destroy or seize one ship", take = "Take one ship and hold it",
		protect = "Protect one ship for a while", wound = "Weaken the enemy, then leave"}
const FARTHEST := 2000.0

var creator: LevelCreator
var hud: Hud

var _column: VBoxContainer
var _top: PanelContainer
var _play: Button
var _undo: Button
var _redo: Button
var _status: Label
var _middle: HBoxContainer
var _left: ScrollContainer
var _right: ScrollContainer
var _list: VBoxContainer
var _details: VBoxContainer
var _modes: Array[Button] = []
var _message: PanelContainer
var _latest: Label
var _hide: Button
## What the list and the details show now, so that they are only rebuilt when that changes.
var _shown: Dictionary = {}
## Puts the current values into the fields of the details.
var _fillers: Array[Callable] = []
## Set while fields are filled, which is not a change by the player.
var _is_filling := false


## Called by Hud once it can make widgets.
func build(owner_: Hud) -> void:
	hud = owner_
	_column = VBoxContainer.new()
	_column.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT, Control.PRESET_MODE_MINSIZE, 12)
	_column.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_column.add_theme_constant_override("separation", 8)
	add_child(_column)
	_build_top_bar()
	_middle = HBoxContainer.new()
	_middle.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_middle.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_column.add_child(_middle)
	_left = hud.make_scroll(_middle)
	_left.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	var left := VBoxContainer.new()
	left.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_left.add_child(left)
	_list = VBoxContainer.new()
	hud.make_panel(_list, left)
	_build_map_buttons(left)
	var gap := Control.new()
	gap.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	gap.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_middle.add_child(gap)
	_right = hud.make_scroll(_middle)
	_right.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	_details = VBoxContainer.new()
	hud.make_panel(_details, _right).size_flags_horizontal = Control.SIZE_EXPAND_FILL
	var box := VBoxContainer.new()
	_message = hud.make_panel(box, _column)
	_message.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
	_latest = _text(box, "", 15)
	_latest.set(&"accessibility_live", Hud.LIVE_POLITE)
	hide()


func _build_top_bar() -> void:
	var row := HFlowContainer.new()
	row.add_theme_constant_override("h_separation", 12)
	_top = hud.make_panel(row, _column)
	_play = hud.make_button("Play", creator.play, "Play the level as it is now.")
	row.add_child(_play)
	row.add_child(hud.make_button("Trial battles", creator.run_trials,
			"Let automatic commanders fight it, to see whether it is fair."))
	_undo = hud.make_button("Undo", creator.undo, "Control and Z.")
	row.add_child(_undo)
	_redo = hud.make_button("Redo", creator.redo, "Control and Y.")
	row.add_child(_redo)
	row.add_child(hud.make_button("Goal and texts", show_level_settings,
			"The title, the objective and what the player is told."))
	for entry: Array in [["Report", "report", show_report, "read the whole level in words."],
			["Help", "help", show_help, "read how the level creator works."]]:
		var button := hud.make_button(entry[0], entry[2])
		hud.add_tip(button, entry[1], entry[3])
		row.add_child(button)
	row.add_child(hud.make_button("Settings", func() -> void: hud.show_settings(),
			"Escape: text size, contrast, motion, controls and more."))
	_hide = hud.make_button("Hide panels", toggle)
	hud.add_tip(_hide, "hide_panels", "show more of the map, or bring the panels back.")
	row.add_child(_hide)
	row.add_child(hud.make_button("Done", creator.show_menu, "Back to the list. The level is saved."))
	_status = hud.add_label(row, 15)
	_status.set(&"accessibility_live", Hud.LIVE_POLITE)


## Everything the map needs, for players who use only one mouse button and no keyboard.
func _build_map_buttons(parent: Control) -> void:
	var box := VBoxContainer.new()
	hud.make_panel(box, parent)
	hud.add_label(box, 16).text = "Map"
	var row := HFlowContainer.new()
	box.add_child(row)
	for mode: Array in LevelCreator.CLICK_MODES:
		var button := hud.make_button(mode[1], creator.set_click_mode.bind(mode[0]), mode[2])
		button.toggle_mode = true
		_modes.append(button)
		row.add_child(button)
	var map := creator.map
	var middle := func() -> Vector2: return free_area().get_center()
	for entry: Array in [
			["Left", "pan_left", func() -> void: map.pan(Vector2(Hud.PAN_STEP, 0))],
			["Right", "pan_right", func() -> void: map.pan(Vector2(-Hud.PAN_STEP, 0))],
			["Up", "pan_up", func() -> void: map.pan(Vector2(0, Hud.PAN_STEP))],
			["Down", "pan_down", func() -> void: map.pan(Vector2(0, -Hud.PAN_STEP))],
			["Zoom in", "zoom_in", func() -> void: map.zoom_at(middle.call(), Hud.BUTTON_ZOOM)],
			["Zoom out", "zoom_out", func() -> void: map.zoom_at(middle.call(), 1.0 / Hud.BUTTON_ZOOM)],
			["Show all", "reset_view", func() -> void: map.reset()]]:
		var button := hud.make_button(entry[0], entry[2])
		hud.add_tip(button, entry[1], "%s." % Settings.ACTIONS[entry[1]][0].to_lower())
		row.add_child(button)


# --- Layout ---

func apply_settings() -> void:
	theme = hud.theme
	_shown.clear()
	if creator.level != null:
		refresh()


## Tab must not wander behind an open window.
func set_blocked(blocked: bool) -> void:
	focus_behavior_recursive = Control.FOCUS_BEHAVIOR_DISABLED if blocked \
			else Control.FOCUS_BEHAVIOR_INHERITED


func focus_first() -> void:
	_play.grab_focus()


func toggle() -> void:
	_middle.visible = not _middle.visible
	_hide.text = "Hide panels" if _middle.visible else "Show panels"


func side_panels() -> Array[Rect2]:
	var result: Array[Rect2] = []
	for panel: Control in [_left, _right, _message]:
		if panel.is_visible_in_tree():
			result.append(panel.get_global_rect())
	return result


## The part of the window that no panel covers.
func free_area() -> Rect2:
	var view := get_viewport_rect().size
	var side := hud.side_width() + 24.0 if _middle.visible else 0.0
	var top := maxf(60.0, _top.get_global_rect().end.y)
	return Rect2(side, top, view.x - 2.0 * side, view.y - top - 20.0)


func _process(_delta: float) -> void:
	if not visible:
		return
	var view := get_viewport_rect().size
	var side := hud.side_width()
	_message.visible = _latest.text != ""
	_message.custom_minimum_size.x = minf(560.0 * creator.battle.settings.text_scale, view.x - 24.0)
	var room := view.y - _top.size.y - 48.0
	if _message.visible:
		room -= _message.get_combined_minimum_size().y
	hud.fit(_left, side, room)
	hud.fit(_right, side, room)


## Called after every change.
func refresh() -> void:
	if creator.level == null:
		return
	_status.text = "%s. %s" % [creator.level.data.title, "Ready to play" if creator.problem == ""
			else "Not ready: %s" % creator.problem]
	_undo.disabled = not creator.level.can_undo()
	_redo.disabled = not creator.level.can_redo()
	for i in _modes.size():
		_modes[i].set_pressed_no_signal(creator.click_mode == LevelCreator.CLICK_MODES[i][0])
	_refresh_list()
	_refresh_details()


func announce(text: String) -> void:
	_latest.text = text


## Applies what is still being typed. It belongs to what is chosen now, so this has to happen before
## anything else is.
func finish_typing() -> void:
	var focus := get_viewport().gui_get_focus_owner()
	if focus is LineEdit and _details.is_ancestor_of(focus):
		focus.release_focus()


func _text(parent: Control, text: String, size: int) -> Label:
	var label := hud.add_label(parent, size)
	label.text = text
	label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	return label


func _clear(column: Control) -> void:
	for child in column.get_children():
		column.remove_child(child)
		child.queue_free()


# --- What is in the level ---

func _refresh_list() -> void:
	var level := creator.level
	var entries: Array = []
	for i: int in level.data.ships.size():
		var ship: Dictionary = level.data.ships[i]
		entries.append(["ship", i, ("◆ " if ship.side == "enemy" else "") + ship.name])
	for i: int in level.data.bodies.size():
		entries.append(["body", i, level.body_name(i)])
	if _shown.get("list") != entries:
		_shown["list"] = entries
		var focus := get_viewport().gui_get_focus_owner()
		var at := _list.get_children().find(focus) if focus != null else -1
		_clear(_list)
		_text(_list, "In this level", 16)
		for entry: Array in entries:
			var button := _list_button(entry[2], creator.choose.bind(entry[0], entry[1]))
			button.toggle_mode = true
			button.set_meta("item", [entry[0], entry[1]])
		_list_button("Add a ship of yours", _show_add_ship.bind("player"))
		_list_button("Add an enemy", _show_add_ship.bind("enemy"))
		_list_button("Add a planet or moon", _show_add_body)
		if at > 0 and _list.get_child(mini(at, _list.get_child_count() - 1)) is Button:
			_list.get_child(mini(at, _list.get_child_count() - 1)).grab_focus()
	for button in _list.get_children():
		if button.has_meta("item"):
			button.set_pressed_no_signal(button.get_meta("item") == [creator.kind, creator.index])


func _list_button(text: String, action: Callable) -> Button:
	var button := hud.make_button(text, action)
	button.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	button.alignment = HORIZONTAL_ALIGNMENT_LEFT
	_list.add_child(button)
	return button


func _show_add_ship(side: String) -> void:
	if not creator.level.has_room(side):
		announce("There is room for %d ships on that side." % creator.guide.most_ships[side])
		return
	hud.show_window("Add a ship of yours" if side == "player" else "Add an enemy",
			"It goes to the middle of the map, and you can move it from there.",
			[["Back", func() -> void: pass]])
	for type: Dictionary in creator.classes:
		hud.add_choice("%s, %d points" % [creator.class_name_of(type.id).capitalize(), roundi(type.points)],
				creator.add_ship.bind(side, type.id))
	hud.focus_window()


func _show_add_body() -> void:
	if creator.level.data.bodies.size() >= creator.guide.most_bodies:
		announce("There is room for %d planets and moons." % creator.guide.most_bodies)
		return
	hud.show_window("Add a planet or moon", "Each one bends courses, blocks shots and moves the boundary "
			+ "outward.", [["Back", func() -> void: pass]])
	for body_kind: Dictionary in creator.guide.body_kinds:
		hud.add_choice(body_kind.name, creator.add_body.bind(body_kind))
	hud.focus_window()


# --- What is chosen ---

func _refresh_details() -> void:
	var level := creator.level
	var about: Array = [creator.kind, creator.index]
	if creator.kind == "ship":
		about.append(level.data.ships[creator.index].movement == "as_is")
	if _shown.get("details") != about:
		_shown["details"] = about
		_fillers.clear()
		_clear(_details)
		match creator.kind:
			"ship": _build_ship()
			"body": _build_body()
			_: _text(_details, "Choose a ship or a planet, on the map or in the list, to change it.", 14)
	_is_filling = true
	for fill in _fillers:
		fill.call()
	_is_filling = false


func _ship() -> Dictionary:
	return creator.level.data.ships[creator.index]


func _body() -> Dictionary:
	return creator.level.data.bodies[creator.index]


func _build_ship() -> void:
	var level := creator.level
	_text(_details, "Ship", 16)
	var name := LineEdit.new()
	name.max_length = 40
	_add_field("Name", name)
	var rename := func() -> void:
		if _is_filling or creator.kind != "ship":
			return
		var refusal := level.rename_ship(creator.index, name.text)
		if refusal != "":
			announce(refusal + ".")
		creator.changed()
	name.text_submitted.connect(func(_text_: String) -> void: rename.call())
	name.focus_exited.connect(rename)
	_fillers.append(func() -> void: name.text = _ship().name)
	_add_choice("Side", ["Yours", "Enemy"], func() -> int: return 1 if _ship().side == "enemy" else 0,
			func(choice: int) -> void: _set_side("enemy" if choice == 1 else "player"))
	var types := creator.classes.map(func(entry: Dictionary) -> String: return entry.id)
	_add_choice("Class", types.map(func(id: String) -> String: return id.capitalize()),
			func() -> int: return types.find(_ship()["class"]),
			func(choice: int) -> void: level.set_class(creator.index, types[choice]))
	_add_position()
	_add_number("Facing, in degrees", 0.0, 359.9, 1.0, func() -> float: return _ship().heading_degrees,
			func(value: float) -> void: level.set_heading(creator.index, value))
	var movements := Level.MOVEMENTS.filter(
			func(id: String) -> bool: return id != "as_is" or _ship().movement == "as_is")
	_add_choice("When the battle begins", movements.map(func(id: String) -> String: return MOVEMENT_NAMES[id]),
			func() -> int: return movements.find(_ship().movement),
			func(choice: int) -> void: level.set_movement(creator.index, movements[choice]))
	_add_number("Arrives after seconds", creator.guide.seconds.least, creator.guide.seconds.most, 10.0,
			func() -> float: return _ship().get("arrives_at_seconds", 0.0),
			func(value: float) -> void: level.set_arrival(creator.index, value))
	_details.add_child(hud.make_button("Make a copy", creator.copy_chosen, "Another one beside it."))
	_details.add_child(hud.make_button("Remove", creator.remove_chosen, "Undo brings it back."))


func _set_side(side: String) -> void:
	if creator.level.has_room(side):
		creator.level.set_side(creator.index, side)
	else:
		announce("There is room for %d ships on that side." % creator.guide.most_ships[side])


func _build_body() -> void:
	var level := creator.level
	_text(_details, "Planet or moon", 16)
	var kinds: Array = creator.guide.body_kinds
	_add_choice("Usual sizes", ["Your own"] + kinds.map(func(entry: Dictionary) -> String: return entry.name),
			func() -> int: return _kind_of(_body()) + 1,
			func(choice: int) -> void:
				if choice > 0:
					level.set_body_kind(creator.index, kinds[choice - 1]))
	_add_position()
	var limits: Dictionary = creator.guide.body_limits
	for entry: Array in [["Size", "radius", 1.0], ["Gravity", "mu", 0.05],
			["Reach of the boundary", "jump_radius", 5.0]]:
		_add_number(entry[0], limits[entry[1]][0], limits[entry[1]][1], entry[2],
				func() -> float: return _body()[entry[1]],
				func(value: float) -> void: level.set_body(creator.index, entry[1], value))
	_details.add_child(hud.make_button("Remove", creator.remove_chosen, "Undo brings it back."))


## Which of the usual sizes a body has, or -1.
func _kind_of(body: Dictionary) -> int:
	for i: int in creator.guide.body_kinds.size():
		var usual: Dictionary = creator.guide.body_kinds[i]
		if ["mu", "radius", "jump_radius"].all(func(key: String) -> bool:
				return is_equal_approx(usual[key], body[key])):
			return i
	return -1


func _add_position() -> void:
	for axis in 2:
		_add_number(["East", "North"][axis], -FARTHEST, FARTHEST, 1.0, func() -> float: return _item().position[axis],
				func(value: float) -> void:
					var to := Level.place(_item())
					to[axis] = value
					creator.level.move(creator.kind, creator.index, to))


func _item() -> Dictionary:
	return _ship() if creator.kind == "ship" else _body()


func _add_field(title: String, field: Control) -> void:
	_text(_details, title, 14)
	field.set(&"accessibility_name", title)
	_details.add_child(field)


func _add_choice(title: String, options: Array, read: Callable, change: Callable) -> void:
	var field := OptionButton.new()
	field.fit_to_longest_item = false
	for option: String in options:
		field.add_item(option)
	_add_field(title, field)
	_fillers.append(func() -> void: field.select(read.call()))
	field.item_selected.connect(func(choice: int) -> void:
		change.call(choice)
		creator.changed())


func _add_number(title: String, least: float, most: float, step: float, read: Callable,
		change: Callable) -> void:
	var field := _number_field(least, most, step, read.call())
	_add_field(title, field)
	field.get_line_edit().set(&"accessibility_name", title)
	_fillers.append(func() -> void: field.value = read.call())
	field.value_changed.connect(func(value: float) -> void:
		if not _is_filling:
			change.call(value)
			creator.changed())


## Arrow buttons go in steps, and any value can be typed.
func _number_field(least: float, most: float, step: float, value: float) -> SpinBox:
	var field := SpinBox.new()
	field.min_value = least
	field.max_value = most
	field.step = 0.01 if step < 1.0 else 0.1
	field.custom_arrow_step = step
	field.value = value
	# Godot forgets a typed number that was not confirmed with Enter.
	field.get_line_edit().focus_exited.connect(func() -> void:
		if creator.level != null:
			field.apply()
			creator.level.finish_change())
	return field


# --- Windows ---

## The title, what the player has to do, and what they are told about it.
func show_level_settings() -> void:
	var level := creator.level
	hud.show_window("Goal and texts", "The goal is the line in the list of levels. The briefing is what the "
			+ "player reads before the battle.", [["Close", func() -> void: pass]])
	for entry: Array in [["Title", "title"], ["Goal", "goal"]]:
		var field := hud.add_input(entry[0], level.data[entry[1]])
		field.max_length = Level.LONGEST_LINE
		field.text_changed.connect(func(text: String) -> void:
			level.set_text(entry[1], text)
			creator.changed())
		field.focus_exited.connect(level.finish_change)
	var briefing := hud.add_text("Briefing", level.data.briefing)
	# Unlike other fields, this one reports changes at the end of the frame.
	briefing.text_changed.connect(func() -> void:
		if creator.level != level:
			return
		if briefing.text.length() > Level.LONGEST_BRIEFING:
			briefing.text = briefing.text.left(Level.LONGEST_BRIEFING)
			briefing.set_caret_line(briefing.get_line_count() - 1)
			briefing.set_caret_column(briefing.get_line(briefing.get_line_count() - 1).length())
		level.set_text("briefing", briefing.text)
		creator.changed())
	briefing.focus_exited.connect(level.finish_change)
	var type: String = level.data.objective.type
	var objective := hud.add_options("Objective", Level.OBJECTIVES.map(
			func(id: String) -> String: return OBJECTIVE_NAMES[id]))
	objective.select(Level.OBJECTIVES.find(type))
	objective.item_selected.connect(func(choice: int) -> void:
		level.set_objective(Level.OBJECTIVES[choice])
		creator.changed()
		show_level_settings()  # Each objective has values of its own.
		_focus_field("Objective"))
	if Level.TARGET_SIDES.has(type):
		var names := level.targets()
		if names.is_empty():
			_window_note("There is no ship to choose yet. This objective needs %s."
					% ("one of yours" if Level.TARGET_SIDES[type] == "player" else "an enemy"))
		else:
			var target := hud.add_options("Which ship", names)
			target.select(names.find(level.data.objective.target))
			target.item_selected.connect(func(choice: int) -> void:
				level.set_target(names[choice])
				creator.changed()
				show_level_settings()
				_focus_field("Which ship"))
	match type:
		"take":
			_objective_number("Hold it for seconds", "hold_seconds", 10.0, 600.0, 10.0, 1.0)
			_objective_number("Within a distance of", "hold_radius", 20.0, 150.0, 5.0, 1.0)
		"protect":
			_objective_number("For minutes", "until_seconds", 1.0, 30.0, 1.0, 60.0)
		"wound":
			_objective_number("Enemy points lost, in percent", "share", 5.0, 100.0, 5.0, 0.01)
	var ending := hud.add_options("After the objective", ["End on the spot", "Withdraw first"])
	ending.select(1 if level.must_withdraw() else 0)
	ending.item_selected.connect(func(choice: int) -> void:
		level.set_must_withdraw(choice == 1)
		creator.changed())


## `scale` turns what players read into what the file stores.
func _objective_number(title: String, key: String, least: float, most: float, step: float,
		scale_: float) -> void:
	var level := creator.level
	var field := _number_field(least, most, step, level.data.objective[key] / scale_)
	hud.add_field(title, field)
	field.get_line_edit().set(&"accessibility_name", title)
	field.value_changed.connect(func(value: float) -> void:
		level.set_objective_value(key, value * scale_)
		creator.changed())


func _window_note(text: String) -> void:
	_text(hud.window_content, text, 14)


## Puts the keyboard back on a field of a window that was built again.
func _focus_field(title: String) -> void:
	for field in hud.window_buttons():
		if field.accessibility_name == title:
			field.grab_focus()


## The whole level in words, for anyone who cannot read it off the map.
func show_report() -> void:
	var level := creator.level
	var lines: Array[String] = ["%s. %s" % [_status.text, level.data.goal]]
	for side: String in ["player", "enemy"]:
		lines.append("\nEnemy ships" if side == "enemy" else "\nYour ships")
		for i: int in level.data.ships.size():
			if level.data.ships[i].side == side:
				lines.append(creator.describe("ship", i) + ".")
	lines.append("\nPlanets and moons")
	for i: int in level.data.bodies.size():
		lines.append(creator.describe("body", i) + ".")
	hud.show_window("Report", "\n".join(lines), [["Close", func() -> void: pass]])


func show_help() -> void:
	var key := creator.battle.settings.input_name
	hud.show_window("How the level creator works", "\n\n".join([
			"%s chooses a ship or a planet, and dragging moves it. %s moves whatever is chosen to that point."
					% [key.call("map_select"), key.call("map_order")],
			"Without a mouse, %s steps through everything, %s, %s, %s and %s move the pointer, %s moves what "
					% [key.call("next_target"), key.call("pointer_up"), key.call("pointer_down"),
					key.call("pointer_left"), key.call("pointer_right"), key.call("set_course")]
					+ "is chosen there, and %s turns a ship toward it. With one mouse button, the Map panel chooses "
					% key.call("face") + "what a click does.",
			"The panel on the right holds every detail of what is chosen, and numbers can be typed there. "
					+ "The panel on the left lists everything and adds more.",
			"Ships cannot start outside the dashed boundary or inside the dashed ring around a planet for "
					+ "long. A station cannot move by itself, so put it in orbit, or it falls.",
			"The bar at the top says whether the level can be played, and if not, why. Trial battles show how "
					+ "automatic commanders do in it. The circle around a chosen ship is the reach of its guns.",
			"Every change is saved at once. Undo takes back as many as you like until you close the level."]),
			[["Close", func() -> void: pass]])
