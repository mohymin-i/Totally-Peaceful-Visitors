class_name Settings
extends RefCounted
## Everything a player can adjust, in one place: how the game looks, and which input does what.
## Applied at once and saved separately from battles. Nothing here changes the rules.

signal changed

## Fixed, so that nobody can lock themselves out of the menus.
const RESERVED: Array[String] = ["key:%d" % KEY_ESCAPE, "key:%d" % KEY_TAB]
const DEFAULT_DIFFICULTY := "normal"
const MIN_TEXT := 0.8
const MAX_TEXT := 2.0
## Bigger files are not ours.
const MAX_FILE_BYTES := 100000

## Orange and blue stay apart with every common kind of color blindness, which red and green do not.
## The interface tests check that, and the contrast.
const COLORS: Dictionary = {
	normal = {player = Color("d08a62"), enemy = Color("5f8fc0"), warning = Color("e8cf6a"),
			text = Color("e3e2d5"), dim = Color("a3aaa8"), panel = Color("1e2427"),
			button = Color("2b3236"), hover = Color("333b41"), pressed = Color("6d4542"),
			edge = Color("7f8a91"), track = Color("2b3033"), space = Color("13171a")},
	high_contrast = {player = Color("ff9d5c"), enemy = Color("6fb7ff"), warning = Color("ffe45c"),
			text = Color("ffffff"), dim = Color("e0e0e0"), panel = Color("000000"),
			button = Color("101010"), hover = Color("303030"), pressed = Color("503000"),
			edge = Color("ffffff"), track = Color("202020"), space = Color("000000")},
}

## Every action: what players see, and its default input.
const ACTIONS: Dictionary = {
	map_select = ["Select on the map", "mouse:%d" % MOUSE_BUTTON_LEFT],
	map_order = ["Move or attack on the map", "mouse:%d" % MOUSE_BUTTON_RIGHT],
	map_pan = ["Drag the view", "mouse:%d" % MOUSE_BUTTON_MIDDLE],
	pause = ["Pause or resume, or advance the date", "key:%d" % KEY_SPACE],
	slower = ["Slower", "key:%d" % KEY_MINUS],
	faster = ["Faster", "key:%d" % KEY_EQUAL],
	report = ["Report", "key:%d" % KEY_T],
	help = ["Help and briefing", "key:%d" % KEY_F1],
	messages = ["Battle log or news", "key:%d" % KEY_J],
	hide_panels = ["Hide or show panels", "key:%d" % KEY_H],
	ship_1 = ["Select ship or fleet 1", "key:%d" % KEY_1],
	ship_2 = ["Select ship or fleet 2", "key:%d" % KEY_2],
	ship_3 = ["Select ship or fleet 3", "key:%d" % KEY_3],
	ship_4 = ["Select ship or fleet 4", "key:%d" % KEY_4],
	ship_5 = ["Select ship or fleet 5", "key:%d" % KEY_5],
	ship_6 = ["Select ship or fleet 6", "key:%d" % KEY_6],
	fleet = ["Select every ship", "key:%d" % KEY_QUOTELEFT],
	next_target = ["Next enemy or system", "key:%d" % KEY_E],
	previous_target = ["Previous enemy or system", "key:%d" % KEY_Q],
	engage = ["Attack the enemy shown", "key:%d" % KEY_C],
	close_in = ["Close in to board", "key:%d" % KEY_V],
	board = ["Send boarding party", "key:%d" % KEY_B],
	finish_off = ["Finish off the disabled ship shown", "key:%d" % KEY_DELETE],
	pull_back = ["Pull back to rest", "key:%d" % KEY_BACKSPACE],
	launch = ["Launch fighters", "key:%d" % KEY_L],
	recall = ["Recall fighters", "key:%d" % KEY_R],
	repairs = ["Change what to repair first", "key:%d" % KEY_P],
	arm_crew = ["Arm crew as defenders", "key:%d" % KEY_I],
	quell_mutiny = ["Put down a mutiny", "key:%d" % KEY_Y],
	quarter = ["Give or refuse quarter", "key:%d" % KEY_U],
	surrender = ["Surrender", "key:%d" % KEY_Z],
	orbit = ["Hold orbit", "key:%d" % KEY_O],
	face = ["Face the pointer", "key:%d" % KEY_F],
	free_guns = ["Let the crew turn the ship", "key:%d" % KEY_G],
	clear = ["Cancel orders", "key:%d" % KEY_X],
	leave = ["Withdraw", "key:%d" % KEY_K],
	set_course = ["Set course to the pointer, or send a fleet", "key:%d" % KEY_M],
	add_waypoint = ["Add a waypoint at the pointer", "key:%d" % KEY_N],
	pointer_select = ["Select at the pointer", "key:%d" % KEY_ENTER],
	pointer_up = ["Pointer up", "key:%d" % KEY_UP],
	pointer_down = ["Pointer down", "key:%d" % KEY_DOWN],
	pointer_left = ["Pointer left", "key:%d" % KEY_LEFT],
	pointer_right = ["Pointer right", "key:%d" % KEY_RIGHT],
	pan_up = ["Move view up", "key:%d" % KEY_W],
	pan_down = ["Move view down", "key:%d" % KEY_S],
	pan_left = ["Move view left", "key:%d" % KEY_A],
	pan_right = ["Move view right", "key:%d" % KEY_D],
	zoom_in = ["Zoom in", "key:%d" % KEY_PAGEUP],
	zoom_out = ["Zoom out", "key:%d" % KEY_PAGEDOWN],
	reset_view = ["Show the whole battle", "key:%d" % KEY_HOME],
}

## Headings for the list of controls, by the first action below each.
const GROUPS: Dictionary = {map_select = "Mouse", pause = "Time", report = "Windows",
		ship_1 = "Choosing ships and enemies", engage = "Orders",
		pointer_select = "Pointing without a mouse", pan_up = "Moving the view"}

## Keys that Godot names in words. Players look for what is printed on them.
const KEY_SYMBOLS: Dictionary = {KEY_QUOTELEFT: "` (left of 1)", KEY_MINUS: "- (minus)",
		KEY_EQUAL: "= (equals)", KEY_BRACKETLEFT: "[", KEY_BRACKETRIGHT: "]", KEY_SEMICOLON: ";",
		KEY_APOSTROPHE: "' (apostrophe)", KEY_COMMA: ", (comma)", KEY_PERIOD: ". (period)",
		KEY_SLASH: "/", KEY_BACKSLASH: "\\", KEY_PAGEUP: "Page Up", KEY_PAGEDOWN: "Page Down"}

## Where to save. Tests replace it, so that they never touch a player's settings.
var path := "user://settings.cfg"
var text_scale := 1.0
var high_contrast := false
var reduce_motion := false
var reduce_flashing := false
## Clicking ships adds them to the selection, so Shift never has to be held.
var click_adds := false
var pause_on_events := false
## Says at the pointer what a click would do.
var pointer_hints := true
## Whether the rarer orders and the buttons that move the view are on screen.
var more_orders := false
var more_view := false
var tutorial_done := false
## How well the enemy plays, from data/difficulties.json. Applies from the next battle.
var difficulty := DEFAULT_DIFFICULTY
var bindings: Dictionary = {}
## Best score of each challenge at each difficulty, by "scenario/difficulty".
var best_scores: Dictionary = {}


func _init() -> void:
	reset_bindings()


func color(name: StringName) -> Color:
	return COLORS["high_contrast" if high_contrast else "normal"][name]


## Changes one setting, applies it and saves.
func change(setting: StringName, value: Variant) -> void:
	set(setting, value)
	text_scale = clampf(text_scale, MIN_TEXT, MAX_TEXT)
	save()
	changed.emit()


## The best score so far, or NAN if there is none.
func best_score(scenario: String, level: String) -> float:
	return best_scores.get("%s/%s" % [scenario, level], NAN)


func record_score(scenario: String, level: String, score: float) -> void:
	var best := best_score(scenario, level)
	if is_nan(best) or score > best:
		best_scores["%s/%s" % [scenario, level]] = score
		save()


# --- Input ---

func reset_bindings() -> void:
	for action: String in ACTIONS:
		bindings[action] = ACTIONS[action][1]


## Name of an input for storage, such as "key:32", or "" if it cannot be bound. Keys are stored by
## position, so other keyboard layouts keep the same arrangement.
static func code_of(event: InputEvent) -> String:
	if event is InputEventKey:
		var key: Key = event.physical_keycode if event.physical_keycode != KEY_NONE else event.keycode
		return "key:%d" % key if key != KEY_NONE else ""
	# The wheel always zooms, and moving the pointer is never an input to bind.
	if event is InputEventMouseButton and event.button_index not in [MOUSE_BUTTON_WHEEL_UP,
			MOUSE_BUTTON_WHEEL_DOWN, MOUSE_BUTTON_WHEEL_LEFT, MOUSE_BUTTON_WHEEL_RIGHT]:
		return "mouse:%d" % event.button_index
	return ""


func action_for(event: InputEvent) -> String:
	var code := code_of(event)
	var action: Variant = bindings.find_key(code) if code != "" else null
	return action if action != null else ""


func is_held(action: String) -> bool:
	var parts: PackedStringArray = bindings[action].split(":")
	if parts[0] == "mouse":
		return Input.is_mouse_button_pressed(int(parts[1]) as MouseButton)
	return Input.is_physical_key_pressed(int(parts[1]) as Key)


## Binds an action. If another action used that input, the two swap, so nothing is ever left
## without one. Returns the other action, "" if there was none, or "reserved" if refused.
func rebind(action: String, code: String) -> String:
	if code == "" or code in RESERVED:
		return "reserved"
	var other: Variant = bindings.find_key(code)
	if other == action:
		return ""
	if other != null:
		bindings[other] = bindings[action]
	bindings[action] = code
	save()
	changed.emit()
	return other if other != null else ""


## What to call the input of an action, using the names on the player's own keyboard.
func input_name(action: String) -> String:
	var parts: PackedStringArray = bindings[action].split(":")
	if parts[0] == "mouse":
		var names: Dictionary = {MOUSE_BUTTON_LEFT: "Left mouse button",
				MOUSE_BUTTON_RIGHT: "Right mouse button", MOUSE_BUTTON_MIDDLE: "Middle mouse button"}
		return names.get(int(parts[1]), "Mouse button %s" % parts[1])
	var key := int(parts[1]) as Key
	# Arrows, F1 and the like print nothing, so only their own names make sense.
	if DisplayServer.get_name() != "headless" and key & KEY_SPECIAL == 0:
		var printed := DisplayServer.keyboard_get_label_from_physical(key)
		if printed != KEY_NONE:
			key = printed
	return KEY_SYMBOLS.get(key, OS.get_keycode_string(key))


## The same as an instruction, such as "Left-click" or "Press M".
func press_name(action: String) -> String:
	var clicks: Dictionary = {"mouse:%d" % MOUSE_BUTTON_LEFT: "Left-click",
			"mouse:%d" % MOUSE_BUTTON_RIGHT: "Right-click",
			"mouse:%d" % MOUSE_BUTTON_MIDDLE: "Middle-click"}
	return clicks.get(bindings[action], "Press " + input_name(action))


# --- Storage ---

func save() -> void:
	var file := ConfigFile.new()
	file.set_value("file", "version", 1)
	for setting: String in ["text_scale", "high_contrast", "reduce_motion", "reduce_flashing",
			"click_adds", "pause_on_events", "pointer_hints", "more_orders", "more_view",
			"tutorial_done", "difficulty"]:
		file.set_value("settings", setting, get(setting))
	for action: String in bindings:
		file.set_value("bindings", action, bindings[action])
	for challenge: String in best_scores:
		file.set_value("best_scores", challenge, best_scores[challenge])
	var error := file.save(path)
	if error != OK:
		push_warning("Settings could not be saved: %s" % error_string(error))


## Reads saved settings. Anything missing or damaged keeps its default. On the first run, follows
## what the player has already told their computer.
func load_saved() -> void:
	var size := FileAccess.get_file_as_bytes(path).size() if FileAccess.file_exists(path) else 0
	var file := ConfigFile.new()
	if size == 0 or size > MAX_FILE_BYTES or file.load(path) != OK:
		# 1 means yes; 0 and -1 mean no and unknown.
		reduce_motion = DisplayServer.accessibility_should_reduce_animation() == 1
		reduce_flashing = reduce_motion
		high_contrast = DisplayServer.accessibility_should_increase_contrast() == 1
		return
	for setting: String in ["high_contrast", "reduce_motion", "reduce_flashing", "click_adds",
			"pause_on_events", "pointer_hints", "more_orders", "more_view", "tutorial_done"]:
		var value: Variant = file.get_value("settings", setting, get(setting))
		if value is bool:
			set(setting, value)
	# An unknown one is replaced when a battle starts.
	var saved_difficulty: Variant = file.get_value("settings", "difficulty", difficulty)
	if saved_difficulty is String:
		difficulty = saved_difficulty
	var saved_scale: Variant = file.get_value("settings", "text_scale", 1.0)
	if saved_scale is float and is_finite(saved_scale):
		text_scale = clampf(saved_scale, MIN_TEXT, MAX_TEXT)
	if file.has_section("best_scores"):
		for challenge: String in file.get_section_keys("best_scores"):
			var score: Variant = file.get_value("best_scores", challenge)
			if score is float and is_finite(score) and absf(score) <= 100.0:
				best_scores[challenge] = score
	_load_bindings(file)


## Takes the saved inputs only if they work as a whole: one valid, unshared input for each action.
func _load_bindings(file: ConfigFile) -> void:
	var valid := RegEx.create_from_string("^(key|mouse):[0-9]{1,8}$")
	var loaded: Dictionary = {}
	for action: String in ACTIONS:
		if not file.has_section_key("bindings", action):
			continue
		var code: Variant = file.get_value("bindings", action)
		if code is not String or valid.search(code) == null or code in RESERVED \
				or loaded.find_key(code) != null:
			return
		loaded[action] = code
	# Actions added since the file was saved. The player may already use their default input, and
	# that must not cost them the rest of their controls.
	for action: String in ACTIONS:
		if action in loaded:
			continue
		var code: String = ACTIONS[action][1]
		var spare: int = KEY_F1
		while loaded.find_key(code) != null:
			code = "key:%d" % spare
			spare += 1
		loaded[action] = code
	bindings = loaded
