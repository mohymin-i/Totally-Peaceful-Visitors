class_name Hud
extends Control
## Panels, orders and messages. Shows what the simulation reports and asks BattleView for orders.

## Announce a change once the player is idle. Godot 4.8 moved this name to another class, so a number
## and set() are used to work with older and newer versions alike.
const LIVE_POLITE := 1
const STANCES: Array[String] = ["Cautious", "Standard", "Aggressive"]
const STANCE_HELP: Array[String] = [
	"With no orders: keep away from enemies and pull back when power runs low.",
	"With no orders: hold position.",
	"With no orders: close in on the nearest enemy and keep fighting.",
]
const ORDER_NAMES: Dictionary = {none = "Waiting for orders", course = "Moving",
		range = "Attacking", orbit = "Holding orbit", crash = "Crashing on purpose",
		retreat = "Pulling back to rest"}
## What can fail aboard besides the hull, as the simulation names it. Only machines can be repaired.
const MACHINES: Array[String] = ["engines", "guns", "reactor", "air"]
const PEOPLE: Array[String] = ["crew", "defenders", "morale"]
const LOG_LINES := 7
const MAX_MESSAGES := 500
## Widths at normal text size: a window, one with a grid, and the least for a card in that grid.
const WINDOW_WIDTH := 680.0
const GRID_WIDTH := 1100.0
const CARD_WIDTH := 300.0
## How far one press of a Map button moves the view, in pixels, and how much it zooms.
const PAN_STEP := 150.0
const BUTTON_ZOOM := 1.4
## How long a warning stays after its reason is gone, in battle time. Otherwise it would flicker while
## a ship is close to the limit.
const WARNING_SECONDS := 5.0
## How long its place then stays empty, in real time. A click meant for one ship could otherwise land
## on the button for the next.
const EMPTY_MSEC := 1000
const COMPASS: Array[String] = ["east", "northeast", "north", "northwest", "west", "southwest",
		"south", "southeast"]

var battle: BattleView

var _panels: VBoxContainer
var _top: PanelContainer
## Everything below the bars at the top, and the part of it to the left of the right column.
var _body: HBoxContainer
var _middle: HBoxContainer
var _bottom: HBoxContainer
var _left_scroll: ScrollContainer
var _right_scroll: ScrollContainer
var _orders_scroll: ScrollContainer
## Every label with its size at normal text scale, and every button that explains its key.
var _labels: Array[Array] = []
var _tips: Array[Array] = []
var _lesson: PanelContainer
var _lesson_title: Label
var _lesson_text: Label
var _lesson_button: Button
## The action waiting for a new input on the controls screen, or "".
var _capturing := ""
var _used_mouse := false
var _clock: Label
var _objective: Label
var _score: Label
var _reinforcements: Label
var _pause: Button
var _speeds: Array[Button] = []
var _fleet: VBoxContainer
var _cards: Dictionary = {}
## Warnings over the map, and what each is about: {ship, until, ended}, or empty if its place is free.
## "ended" is when it went away, or -1 while it shows.
var _warning_scroll: ScrollContainer
var _warnings: VBoxContainer
var _warned: Array[Dictionary] = []
var _orders: PanelContainer
var _orders_title: Label
## Buttons for orders that only ships with engines can follow.
var _moves: Array[Button] = []
var _arm: Button
## Takes the place of _arm during a mutiny, when nobody can be armed.
var _quell: Button
var _quarter: Button
## Says what a button is waiting for.
var _prompt: Label
var _shield: HSlider
var _shield_label: Label
var _stances: Array[Button] = []
## What to repair first: the crew's own choice, then each of MACHINES.
var _repairs: OptionButton
var _launch: Button
var _fighters_label: Label
var _target: PanelContainer
## The enemy whose buttons were last brought into view, or -1.
var _revealed := -1
var _target_title: Label
var _target_info: Label
var _range: HSlider
var _range_label: Label
var _board: Button
var _engage: Button
var _finish: Button
## Recent messages, with the newest in their own label so that only those are spoken.
var _log_box: VBoxContainer
var _log: Label
var _latest: Label
var _latest_count := 0
var _latest_frame := -1
## The main orders, in sight whenever a ship is selected.
var _move: Button
var _attack: Button
var _board_order: Button
var _pull_back: Button
var _leave: Button
var _all_ships: Button
## Buttons that wait for a click on the map, by click mode.
var _click_modes: Dictionary = {}
## The rarer orders and view buttons, and the buttons that show them.
var _more: VBoxContainer
var _more_button: Button
var _view_more: HFlowContainer
var _view_button: Button
## Frames around whatever the current lesson is about.
var _spotlights: Array[Panel] = []
var _follow: Button
var _hide: Button
var _log_lines: Array[String] = []
var _overlay: PanelContainer
var _overlay_title: Label
var _overlay_text: Label
var _overlay_scroll: ScrollContainer
var window_content: VBoxContainer
## Grids of cards in the open window, which make it wider. Empty for most windows.
var _grids: Array[GridContainer] = []
var _overlay_buttons: HFlowContainer
var _crash_dialog: ConfirmationDialog
var _finish_dialog: ConfirmationDialog
var _surrender_dialog: ConfirmationDialog


func _ready() -> void:
	# Space pauses, so it must not also press whichever button has the keyboard. Enter does that.
	for event in InputMap.action_get_events("ui_accept"):
		if event is InputEventKey and KEY_SPACE in [event.keycode, event.physical_keycode]:
			InputMap.action_erase_event("ui_accept", event)
	theme = _make_theme()
	_build_layout()
	_build_top_bar()
	_build_lesson()
	_build_fleet_and_log()
	_build_orders()
	_build_target()
	_build_overlay()
	_crash_dialog = _dialog("Crash on purpose?", "Crash", func() -> void:
		battle.order(func(ship: int) -> String: return battle.sim.crash_into_planet(ship)))
	_surrender_dialog = _dialog("Surrender?", "Surrender", battle.surrender)
	_finish_dialog = _dialog("Destroy the objective?", "Destroy it", func() -> void:
		battle.finish_off(battle.focus))
	battle.settings.changed.connect(apply_settings)
	battle.campaign.panels.build(self)
	battle.creator.panels.build(self)
	apply_settings()


## Redraws everything the player can adjust. Safe at any time, including during a battle.
func apply_settings() -> void:
	theme = _make_theme()
	_labels = _labels.filter(func(entry: Array) -> bool: return is_instance_valid(entry[0]))
	for entry in _labels:
		entry[0].add_theme_font_size_override("font_size", scaled(entry[1]))
	for entry in _tips:
		entry[0].tooltip_text = "%s: %s" % [battle.settings.input_name(entry[1]), entry[2]]
		entry[0].accessibility_description = entry[0].tooltip_text
	_show_recent()
	_revealed = -1  # Another text size moves everything.
	if not battle.ships.is_empty():
		_rebuild_fleet()
	battle.campaign.panels.apply_settings()
	battle.creator.panels.apply_settings()


func scaled(size: float) -> int:
	return roundi(size * battle.settings.text_scale)


func side_width() -> float:
	return minf(290.0 * battle.settings.text_scale, get_viewport_rect().size.x * 0.32)


## Fits the panels to the window. They wrap and scroll when large text leaves too little room.
func _lay_out() -> void:
	var view := get_viewport_rect().size
	var text: float = battle.settings.text_scale
	var side := side_width()
	var orders := minf(680.0 * text, view.x * 0.66)
	# As wide as their longest texts, so the bar does not shift under the mouse.
	_clock.custom_minimum_size.x = scaled(60)
	_pause.custom_minimum_size.x = scaled(76)
	_hide.custom_minimum_size.x = scaled(110)
	_log_box.custom_minimum_size.x = minf(400.0 * text, view.x - orders - 40.0)
	fit(_orders_scroll, orders, view.y * 0.4)
	var lesson := _lesson.size.y + 8.0 if _lesson.visible else 0.0
	var room := view.y - _top.size.y - lesson - maxf(_orders_scroll.custom_minimum_size.y,
			_log_box.get_combined_minimum_size().y) - 48.0
	fit(_left_scroll, side, room)
	fit(_warning_scroll, minf(460.0 * text, view.x - 2.0 * side - 48.0), room)
	# The right column runs the full height if the orders leave room beside them, so that everything
	# about a target shows at once. With large text it has to stay above them.
	var beside := _log_box.custom_minimum_size.x + orders + side + 56.0 <= view.x
	var column: Control = _body if beside else _middle
	if _right_scroll.get_parent() != column:
		_right_scroll.reparent(column, false)
	# Where it may have to scroll, it keeps room for the bar. Otherwise the bar would narrow the column
	# when an enemy is chosen, and move the button under the mouse to another row.
	_right_scroll.vertical_scroll_mode = ScrollContainer.SCROLL_MODE_AUTO if beside \
			else ScrollContainer.SCROLL_MODE_RESERVE
	fit(_right_scroll, side, view.y - _top.size.y - lesson - 32.0 if beside else room)
	if _overlay.visible:
		var width := minf((WINDOW_WIDTH if _grids.is_empty() else GRID_WIDTH) * text, view.x - 60.0)
		for grid in _grids:
			grid.columns = clampi(floori(width / (CARD_WIDTH * text)), 1, 3)
		fit(_overlay_scroll, width,
				view.y - _overlay_buttons.size.y - _overlay_title.size.y - 100.0)
		_overlay_buttons.custom_minimum_size.x = _overlay_scroll.custom_minimum_size.x


## Gives a scrolling area the height of its content, up to a limit.
func fit(scroll: ScrollContainer, width: float, most: float) -> void:
	var content: Control = scroll.get_child(0)
	var height := minf(content.get_combined_minimum_size().y, maxf(most, 60.0))
	scroll.custom_minimum_size = Vector2(width, height)


# --- Keyboard ---

func _input(event: InputEvent) -> void:
	if _capturing != "":
		_capture(event)
		return
	if event is InputEventMouseButton:
		_used_mouse = true
	elif event is InputEventKey and event.pressed:
		_used_mouse = false
		if event.keycode == KEY_ESCAPE or event.physical_keycode == KEY_ESCAPE:
			if not _is_asking():
				get_viewport().set_input_as_handled()
				_on_escape()
		elif _overlay.visible and event.keycode in [KEY_PAGEUP, KEY_PAGEDOWN]:
			# Text has nothing to focus, so without this it could only be scrolled by mouse.
			get_viewport().set_input_as_handled()
			var page := roundi(_overlay_scroll.size.y * 0.8)
			_overlay_scroll.scroll_vertical += page if event.keycode == KEY_PAGEDOWN else -page
		elif event.keycode == KEY_TAB and not _overlay.visible \
				and get_viewport().gui_get_focus_owner() == null:
			# Godot only moves the keyboard on from a control that already has it.
			get_viewport().set_input_as_handled()
			if battle.campaign.active:
				battle.campaign.panels.focus_first()
			elif battle.creator.active:
				battle.creator.panels.focus_first()
			else:
				_pause.grab_focus()


## Backs out of one thing at a time, then opens the settings.
func _on_escape() -> void:
	if _overlay.visible:
		var back: Button = _overlay_buttons.get_children().filter(
				func(button: Button) -> bool: return not button.is_queued_for_deletion()).back()
		if back != null and back.text in ["Back", "Close"]:
			back.pressed.emit()
	elif get_viewport().gui_get_focus_owner() != null:
		get_viewport().gui_release_focus()
	elif not battle.cancel_course():
		show_settings()


func hide_panels() -> void:
	_panels.hide()
	# The frames of a lesson lie outside the panels.
	for frame in _spotlights:
		frame.hide()


func toggle_panels() -> void:
	# Warnings stay, because a ship may not have time to wait for the panels.
	_left_scroll.visible = not _left_scroll.visible
	_bottom.visible = _left_scroll.visible
	_right_scroll.visible = _left_scroll.visible
	_hide.text = "Hide panels" if _left_scroll.visible else "Show panels"


## Shows a line and lets screen readers speak it.
func announce(text: String) -> void:
	log_line(text)


## Where the map begins below the bars at the top, in pixels.
func map_top() -> float:
	return (_lesson if _lesson.visible else _top).get_global_rect().end.y


## Where the columns on both sides cover the map.
func side_panels() -> Array[Rect2]:
	var result: Array[Rect2] = []
	for panel: Control in [_left_scroll, _right_scroll]:
		if panel.is_visible_in_tree():
			result.append(panel.get_global_rect())
	return result


## The player's ships in the order of their cards, which is also the order of the number keys.
func card_ships() -> Array[int]:
	var result: Array[int] = []
	result.assign(_cards.keys())
	return result


## True while a window covers the battle, so the map ignores input.
func is_blocking() -> bool:
	return _overlay.visible or _is_asking()


## Whether a question waits for an answer.
func _is_asking() -> bool:
	return _crash_dialog.visible or _surrender_dialog.visible or _finish_dialog.visible


# --- Messages ---

## The first screen.
func show_menu() -> void:
	battle.campaign.close()
	battle.survival.close()
	battle.creator.close()
	battle.close_battle()
	hide_panels()
	if battle.difficulties.is_empty():
		show_error("The files in %s are missing or damaged." % battle.data_dir, false)
		return
	show_window("Totally Peaceful Visitors", "",
			[["Quit", func() -> void: get_tree().quit()]])
	for entry: Array in [
			["Tutorial", "Learn the controls and the basics of combat." if battle.settings.tutorial_done
					else "New admirals start here. Takes about 10 minutes.", battle.start_tutorial],
			["Campaign", "Lead a rebellion in a far corner of the galaxy.", battle.campaign.panels.show_menu],
			["Survival", "Defend one station against endless visitors.", battle.survival.show_menu],
			["Challenges", "Single battles, playable in any order.", show_battles],
			["Level creator", "Make your own battles and play them.", battle.creator.show_menu],
			["Settings", "Display, accessibility and controls.",
				show_settings.bind(show_menu)]]:
		_add_card(window_content, entry[0], [[entry[1], 14, &"dim"]], entry[2])
	# Below everything and outside the cards, so that it does not seem to describe one of them.
	var gap := Control.new()
	gap.custom_minimum_size.y = 10.0
	window_content.add_child(gap)
	var motto := add_label(window_content, 14)
	motto.add_theme_color_override("font_color", battle.settings.color(&"dim"))
	motto.text = "We come in peace. Please disregard the railguns."
	motto.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	motto.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	focus_window()


## Asks first, because a battle cannot be continued later.
func show_abandon() -> void:
	if battle.campaign.active or battle.creator.active:
		show_menu()  # Both are saved.
		return
	var text := "Your progress in this battle will be lost."
	if battle.campaign.fighting:
		text += " The campaign resumes just before it."
	elif battle.survival.endless:
		text = "You cannot continue this battle later. The time you have held out counts."
	elif battle.survival.fighting:
		text = "Your progress in this wave will be lost. The run resumes from the lull before it."
	show_window("Quit to main menu?", text, [["Main menu", show_menu], ["Back", show_settings]])


func show_briefing() -> void:
	_panels.show()
	_refresh_lesson()
	_log_lines.clear()
	_log.text = ""
	_latest.text = ""
	_warned.clear()
	_rebuild_fleet()
	var buttons: Array = [["Begin", func() -> void: battle.paused = false],
			["Settings", show_settings.bind(show_briefing)],
			["Main menu", show_menu]]
	var text: String = battle.setup.briefing
	if _standing_text() != "":
		text += "\n\n" + _standing_text()
	if battle.tutorial == null:
		var key := battle.settings.input_name
		text += "\n\nPress %s to pause. You can give orders while paused. Press %s for help." \
				% [key.call("pause"), key.call("help")]
		buttons.insert(1, ["How to play", show_help.bind(show_briefing)])
		if battle.survival.fighting and not battle.survival.endless:
			buttons.insert(3, ["Back to the lull", battle.survival.resume])
		else:
			buttons.insert(2, ["Difficulty: %s" % battle.difficulty.name, show_difficulties])
		if battle.is_separate():
			buttons.insert(4, ["Challenges", show_battles])
		elif battle.creator.playing:
			buttons.insert(4, ["Edit the level", battle.creator.edit])
	show_window(battle.setup.title, text, buttons)


## The controls in a few lines, for the help and before a battle.
func _how_to_play() -> String:
	var key := battle.settings.input_name
	var press := battle.settings.press_name
	return ("1. %s a ship of yours, or press its number.\n" % press.call("map_select")
			+ "2. %s empty space to move there. Or choose Move, then click.\n" % press.call("map_order")
			+ "3. %s an enemy to attack it. Or choose Attack, then click it.\n" % press.call("map_order")
			+ "4. %s pauses the battle. You can still give orders.\n\n" % key.call("pause")
			+ "Orange ships with a plain number are yours. Blue ones marked ◆ are enemies. Move the "
			+ "mouse over anything on the map to read what it is and what a click does.")


## Everything else worth knowing, one short text at a time: title and text.
func _topics() -> Array:
	var key := battle.settings.input_name
	var press := battle.settings.press_name
	return [
		["Moving and turning", "The dashed line leads to where a ship is going, and the dots show the "
			+ "way it will really take. Ships are heavy and planets pull at them, so expect some "
			+ "drift.\n\nHold %s and drag to draw a path. The end of the stroke sets the direction "
				% key.call("map_order").to_lower()
			+ "the ship will face. %s turns selected ships toward the pointer.\n\n" % key.call("face")
			+ "To withdraw, set a course across the dashed boundary."],
		["Attacking", "An attacking ship flies to the range set in the enemy's panel, stays there and "
			+ "fires by itself. Most guns fire to the sides. The shaded areas show where the guns of a "
			+ "selected ship reach.\n\nThe ring around the enemy you choose shows how far it can shoot. "
			+ "Ships with longer guns can hit it from outside.\n\nA ship shot at from two sides is in "
			+ "crossfire, and its shields stop far less. Surround your target whenever you can."],
		["Power, shields and rest", "Shields and railguns share one power supply. Shields hold until it "
			+ "runs out, then collapse. Pull a worn ship back before that, and let another take the "
			+ "fire: after %d seconds without being shot at, its power returns quickly.\n\n"
				% roundi(battle.setup.rest_delay_seconds)
			+ "A warning appears when a ship is in trouble, with a button that pulls it back. Pull back "
			+ "below the map, or %s, does the same for the ships you have selected."
				% key.call("pull_back")],
		["Damage and repairs", "Whatever gets past the shields can also ruin a ship's engines, guns, "
			+ "reactor or air. A ship without engines drifts, and may fall into a planet. One without "
			+ "air has little time before only its vital crew is left, and then it is lost even if it "
			+ "gets home.\n\nCrews repair one thing at a time, much faster at rest. They choose well on "
			+ "their own. %s or the list under More orders changes what comes first."
				% key.call("repairs")],
		["Crew and morale", "Without crew, guns and repairs slow down, and at zero nobody is left to work "
			+ "the ship. New crew comes from the population, but only at rest. Defenders keep boarders "
			+ "out. If they run low, %s arms part of the crew.\n\nMorale falls when people die, shields "
				% key.call("arm_crew")
			+ "collapse, friends are lost nearby or crossfire goes on, and a shaken crew aims badly. "
			+ "Rest restores it, faster beside a friendly ship."],
		["Surrender", "A crew whose morale is gone surrenders after %d seconds under fire. Pull back in "
				% roundi(battle.setup.warning_seconds)
			+ "time and it recovers. Your guns spare enemies who surrender, and boarders take them "
			+ "without a fight and with everyone alive. %s refuses them quarter instead. That wins "
				% key.call("quarter")
			+ "faster, but the enemy will think less of you and do the same to you.\n\nIf every faction "
			+ "despises you, your own crews mutiny instead, and %s sends the defenders against them."
				% key.call("quell_mutiny")],
		["Boarding", "Boarding works on ships that are disabled, have surrendered or are almost out of "
			+ "power. Choose the enemy, then Board: your ship comes alongside. Choose Board again to send "
			+ "the party, and stay close until it reports back. The enemy's panel shows the odds.\n\n"
			+ "Attacking a disabled ship brings yours alongside instead. Only Finish off, in the enemy's "
			+ "panel, destroys it."],
		["Fighters", "%s sends fighters at the enemy you chose, and %s brings them back. Both are also "
				% [key.call("launch"), key.call("recall")]
			+ "under More orders. Fighters aboard protect their own ship from swarms and boarders, so "
			+ "every one you launch leaves it weaker."],
		["Objectives and score", "Your objective is shown at the top. Once it is complete, most battles "
			+ "can be ended on the spot. In raids, your ships have to withdraw across the boundary "
			+ "first. The objective is worth the most, followed by enemy losses and your surviving "
			+ "ships. Any score above zero is a victory. Until you complete the objective, it "
			+ "counts against you."],
		["Without a right mouse button, or without a mouse", "Move, Attack, Turn and Waypoints each wait "
			+ "for a click on the map, so one mouse button is enough. View, on the right, moves and "
			+ "zooms the map.\n\nWith the keyboard, %s, %s, %s and %s move a pointer. %s moves ships "
				% [key.call("pointer_up"), key.call("pointer_down"), key.call("pointer_left"),
				key.call("pointer_right"), key.call("set_course")]
			+ "there, %s steps through enemies and %s attacks the one shown. Tab moves through the "
				% [key.call("next_target"), key.call("engage")]
			+ "panels. %s the pointer to select what is under it." % [
				press.call("pointer_select") + " at"]],
	]


## The goal, the basics and a list of topics. `back` returns to the window it was opened from.
func show_help(back := Callable()) -> void:
	battle.paused = true
	var close: Array = ["Back", back] if back.is_valid() else ["Close", func() -> void: pass]
	var standing := _standing_text()
	show_window("Help: %s" % battle.setup.title, "Objective: %s.\n\n%s\n\n%s\n\nTopics:" % [
			_objective_text(), _how_to_play(),
			battle.setup.briefing + ("\n\n" + standing if standing != "" else "")],
			[["Battle log", show_messages.bind(back)], ["Controls", show_controls.bind(show_help.bind(back))],
			close])
	for topic: Array in _topics():
		add_choice(topic[0], func() -> void:
			show_window(topic[0], topic[1], [["Back", show_help.bind(back)]]))


## Every message of this battle, newest first. `back` returns to the window before the help.
func show_messages(back := Callable()) -> void:
	battle.paused = true
	var lines := _log_lines.duplicate()
	lines.reverse()
	show_window("Battle log", "\n".join(lines) if not lines.is_empty() else "Nothing to report yet.",
			[["Help", show_help.bind(back)],
			["Back", back] if back.is_valid() else ["Close", func() -> void: pass]])


## Settings open over whatever was there. `back` returns to it.
func show_settings(back := Callable()) -> void:
	battle.paused = true
	var close := back if back.is_valid() else func() -> void: pass
	var buttons: Array = [["Controls", show_controls.bind(back)]]
	if not back.is_valid():
		buttons.append(["Main menu", show_abandon])
	buttons.append(["Back" if back.is_valid() else "Close", close])
	show_window("Settings", "Changes are saved automatically.", buttons)
	var settings := battle.settings
	var row := HFlowContainer.new()
	window_content.add_child(row)
	var title := add_label(row, 15)
	var slider := _slider(row, "Text size", Settings.MIN_TEXT, Settings.MAX_TEXT, 0.1)
	slider.value = settings.text_scale
	title.text = "Text size %d%%" % roundi(100.0 * settings.text_scale)
	slider.value_changed.connect(func(value: float) -> void:
		settings.change(&"text_scale", value)
		title.text = "Text size %d%%" % roundi(100.0 * value)
		battle.map.reset())
	for entry: Array in [
			[&"high_contrast", "High contrast", "Black panels, white text and brighter colors."],
			[&"reduce_motion", "Reduce motion", "Stops decorative movement of swarms and gunfire."],
			[&"reduce_flashing", "Reduce flashing", "Shows gunfire as steady lines."],
			[&"click_adds", "Select several ships without holding Shift",
				"Selecting a ship adds it, and selecting it again removes it."],
			[&"pause_on_events", "Pause when something important happens",
				"Arrivals, disabled ships, boarding results, crews about to surrender and changes to "
				+ "the objective."],
			[&"pointer_hints", "Hints at the pointer",
				"Show what is under the pointer and what a click there does."]]:
		var box := make_button("", func() -> void: pass)
		box.toggle_mode = true
		box.alignment = HORIZONTAL_ALIGNMENT_LEFT
		box.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		box.accessibility_description = entry[2]
		# Says so in words, because a filled box is easy to miss.
		var describe := func() -> void:
			box.text = "%s: %s" % [entry[1], "on" if settings.get(entry[0]) else "off"]
		describe.call()
		box.button_pressed = settings.get(entry[0])
		box.toggled.connect(func(on: bool) -> void:
			settings.change(entry[0], on)
			describe.call())
		window_content.add_child(box)
		var help := add_label(window_content, 14)
		help.text = entry[2]
		help.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART


func show_controls(back := Callable()) -> void:
	show_window("Controls", "Choose an action, then press a new key or mouse button for it. If "
			+ "it is already in use, the two actions swap. Escape cancels. Escape, Tab and the mouse "
			+ "wheel cannot be reassigned.", [
			["Restore defaults", func() -> void:
				battle.settings.reset_bindings()
				battle.settings.save()
				battle.settings.changed.emit()
				show_controls(back)],
			["Back", show_settings.bind(back)]])
	for action: String in Settings.ACTIONS:
		if Settings.GROUPS.has(action):
			add_label(window_content, 18).text = Settings.GROUPS[action]
		var button := make_button("", func() -> void: pass)
		button.set_meta("action", action)
		button.alignment = HORIZONTAL_ALIGNMENT_LEFT
		button.pressed.connect(func() -> void:
			button.text = "%s: press a key or mouse button" % Settings.ACTIONS[action][0]
			# Wait for the press that chose this row to end, or it would bind itself.
			await get_tree().process_frame
			_capturing = action)
		window_content.add_child(button)
	_name_controls()


func _name_controls() -> void:
	for button in window_content.get_children():
		if button.has_meta("action"):
			var action: String = button.get_meta("action")
			button.text = "%s: %s" % [Settings.ACTIONS[action][0], battle.settings.input_name(action)]


func _capture(event: InputEvent) -> void:
	var is_press: bool = (event is InputEventKey or event is InputEventMouseButton) \
			and event.is_pressed() and not event.is_echo()
	if not is_press:
		return
	get_viewport().set_input_as_handled()
	var code := Settings.code_of(event)
	var action := _capturing
	if code == "key:%d" % KEY_ESCAPE:
		_overlay_text.text = "Nothing changed."
	else:
		var other := battle.settings.rebind(action, code)
		if other == "reserved":
			_overlay_text.text = "That key is reserved. Press another, or Escape to cancel."
			return
		_overlay_text.text = "%s is now %s." % [Settings.ACTIONS[action][0],
				battle.settings.input_name(action)]
		if other != "":
			_overlay_text.text += " %s is now %s." % [Settings.ACTIONS[other][0],
					battle.settings.input_name(other)]
	_capturing = ""
	_name_controls()


## The whole situation in words, for anyone who cannot read it off the map.
func show_report() -> void:
	battle.paused = true
	var lines: Array[String] = ["%s. %s.%s" % [_time(battle.state.seconds), _objective_text(),
			"" if battle.survival.fighting else " Score %+d." % roundi(battle.state.score)]]
	if _reinforcement_text() != "":
		lines.append(_reinforcement_text() + ".")
	if _standing_text() != "":
		lines.append(_standing_text())
	for enemy: bool in [false, true]:
		lines.append("\nEnemy ships" if enemy else "\nYour ships")
		for i: int in battle.ships.size():
			if battle.ships[i].enemy == enemy and battle.ships[i].status != "not_arrived":
				lines.append(describe_ship(i))
	for swarm: Dictionary in battle.state.swarms:
		var count := roundi(swarm.fighters)
		lines.append("%s swarm of %d fighter%s, %s." % ["Enemy" if swarm.enemy else "Your", count,
				"" if count == 1 else "s", _where(swarm.position)])
	for party: Dictionary in battle.state.parties:
		lines.append("Party from %s aboard %s, %d seconds left." % [_name_of(party.ship),
				_name_of(party.target), ceili(party.seconds_remaining)])
	show_window("Report", "\n".join(lines), [["Close", func() -> void: pass]])


func describe_ship(index: int) -> String:
	var ship: Dictionary = battle.ships[index]
	var text := "%s  %s, %s" % [battle.tag(index), ship.name, ship["class"].capitalize().to_lower()]
	if ship.status != "active":
		return "%s: %s." % [text, ship.status]
	return "%s: hull %d%%, power %d%%, %s%s." % [text, _hull_percent(ship),
			roundi(100.0 * ship.power), _where(ship.position),
			(", shields down" if ship.shields_down else "")
			+ (", in crossfire" if ship.in_crossfire else ", under fire" if ship.under_fire else "")
			+ (", needs to pull back" if ship.needs_rest and not ship.enemy else "")
			+ "".join(troubles(ship).map(func(trouble: String) -> String: return ", " + trouble))
			+ (", repairing the %s" % ship.repairing if ship.repairing != "" else "")]


## What the enemy thinks of the player and what follows from it, or "" if nothing sets it apart.
func _standing_text() -> String:
	var standing: Dictionary = battle.state.standing
	var parts: Array[String] = []
	if roundi(standing.opinion) != 0:
		parts.append("The enemy's opinion of you is %+d, on a scale from -100 to 100."
				% roundi(standing.opinion))
	if standing.enemy_never_surrenders:
		parts.append("Its crews expect no mercy, so they never surrender and scuttle their ships "
				+ "rather than lose them.")
	elif standing.enemy_gives_up_at > 0.005:
		parts.append("Its crews trust you to spare them, so they surrender before their morale is gone.")
	if not standing.enemy_gives_quarter:
		parts.append("It gives no quarter to ships that surrender.")
	if standing.own_crews_mutiny:
		parts.append("Your reputation is %+d. Below %d, your crews mutiny instead of surrendering."
				% [roundi(standing.reputation), roundi(battle.setup.mutiny_below)])
	return " ".join(parts)


## What a crew that is about to give up will do, or "". The time left follows it.
func unrest_text(ship: Dictionary) -> String:
	match ship.unrest:
		"mutiny":
			return "mutiny"
		"wavering":
			return "mutiny in" if not ship.enemy and battle.state.standing.own_crews_mutiny \
					else "surrenders in"
	return ""


## What is wrong aboard, most urgent first: whatever has failed, then whatever is damaged.
func troubles(ship: Dictionary) -> Array[String]:
	var found: Array[String] = []
	if ship.unrest != "none":
		found.append("%s %s%s" % [unrest_text(ship), _time(maxf(0.0, ceilf(ship.unrest_seconds))),
				" left" if ship.unrest == "mutiny" else ""])
	if ship.air_lost:
		found.append("vital crew only, %s left" % _time(maxf(0.0, ship.air_seconds)))
	elif "air" in ship.failed:
		found.append("no air, %s left" % _time(maxf(0.0, ship.air_seconds)))
	for gauge: String in ["engines", "reactor", "guns"]:
		if gauge in ship.failed:
			found.append(gauge + " out")
	if "defenders" in ship.failed and not ship.air_lost:
		found.append("no defenders")
	if "morale" in ship.failed and ship.unrest == "none":
		found.append("morale broken")
	# With the air gone, it goes without saying that hardly anyone is left.
	var worn := (MACHINES + (["morale"] if ship.air_lost else PEOPLE)).filter(
			func(gauge: String) -> bool:
				return gauge not in ship.failed and ship.gauges.get(gauge, 1.0) < 0.995)
	worn.sort_custom(func(a: String, b: String) -> bool: return ship.gauges[a] < ship.gauges[b])
	for gauge: String in worn:
		found.append("%s %d%%" % [gauge, ceili(100.0 * ship.gauges[gauge])])
	return found


## Distance and direction from the first selected ship, or else from the planet.
func _where(position: Vector2) -> String:
	var from := Vector2.ZERO
	var origin := "the planet"
	if not battle.selected.is_empty():
		from = battle.ships[battle.selected[0]].position
		origin = battle.ships[battle.selected[0]].name
	var offset := position - from
	if offset.length() < 1.0:
		return "selected"
	return "%d %s of %s" % [roundi(offset.length()), compass(offset.angle()), origin]


static func compass(angle: float) -> String:
	return COMPASS[posmod(roundi(angle / (TAU / 8.0)), 8)]


func show_difficulties() -> void:
	var lines: Array[String] = ["Difficulty changes how well the enemy commander fights. Ships and "
			+ "rules stay the same."]
	var buttons: Array = []
	for entry: Dictionary in battle.difficulties:
		lines.append("%s%s: %s" % [entry.name, " (selected)" if entry.id == battle.difficulty.id
				else "", entry.description])
		buttons.append([entry.name, func() -> void: battle.choose_difficulty(entry.id)])
	buttons.append(["Back", show_battles if battle.setup.is_empty() else show_briefing])
	show_window("Difficulty", "\n\n".join(lines), buttons)


## Separate battles, chosen from the menu.
func show_battles() -> void:
	battle.close_battle()
	hide_panels()
	show_window("Challenges", "", [
			["Difficulty: %s" % battle.difficulty.name, show_difficulties], ["Back", show_menu]])
	var group := ""
	for entry: Array in battle.list_battles():
		if entry[4] != group:
			group = entry[4]
			add_label(window_content, 20).text = group
			var grid := GridContainer.new()
			grid.add_theme_constant_override("h_separation", 10)
			grid.add_theme_constant_override("v_separation", 10)
			window_content.add_child(grid)
			_grids.append(grid)
		var best := battle.best_result(entry[0])
		_add_card(_grids[-1], entry[1], [[entry[2], 14, &"text"],
				[best if best != "" else "Not attempted", 14, &"dim"]],
				func() -> void: battle.choose_battle(entry[0]))
	focus_window()


## A button with a title and smaller lines inside it, each as [text, size, color]. Choosing it closes
## the window.
func _add_card(parent: Container, title: String, details: Array, action: Callable) -> void:
	var card := MarginContainer.new()  # Gives the button and the text on top of it the same place.
	card.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	parent.add_child(card)
	var button := make_button("", func() -> void:
		_overlay.hide()
		action.call())
	button.accessibility_name = title
	button.accessibility_description = "  ".join(details.map(
			func(line: Array) -> String: return line[0]))
	card.add_child(button)
	var inside := MarginContainer.new()
	inside.mouse_filter = Control.MOUSE_FILTER_IGNORE
	for side: String in ["left", "right", "top", "bottom"]:
		inside.add_theme_constant_override("margin_" + side, 12)
	card.add_child(inside)
	var lines := VBoxContainer.new()
	lines.mouse_filter = Control.MOUSE_FILTER_IGNORE
	inside.add_child(lines)
	for line: Array in [[title, 18, &"text"]] + details:
		var label := add_label(lines, line[1])
		label.text = line[0]
		label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		label.add_theme_color_override("font_color", battle.settings.color(line[2]))


## A large button inside a window. Choosing it closes the window.
func add_choice(text: String, action: Callable) -> Button:
	var button := make_button(text, func() -> void:
		_overlay.hide()
		action.call())
	window_content.add_child(button)
	return button


## The objective is met or lost, and nobody has to withdraw. The player decides when to stop.
func show_decided() -> void:
	battle.paused = true
	var won: bool = battle.state.objective_status == "met"
	show_window("Objective complete" if won else "Objective failed",
			"The battle is yours. End it now, or stay to board disabled ships for a better score."
			if won else "You can end the battle now, or keep fighting to limit the damage.", [
			["End battle", battle.end_battle],
			["Keep fighting", func() -> void: battle.paused = false]])


func show_result() -> void:
	var score: float = battle.state.score
	var title := "Stalemate"
	if roundi(score) > 0:
		title = "Victory"
	elif roundi(score) < 0:
		title = "Defeat"
	var objective := "met" if battle.state.objective_status == "met" else "not met"
	if battle.state.held_without_survivors:
		objective = "taken, but no ship is left to hold it\nEnemy fleet weakened by %d%%" \
				% roundi(100.0 * battle.state.enemy_weakness)
	var lines: Array[String] = ["Objective " + objective,
			"Difficulty: %s" % battle.difficulty.name, ""]
	var explanation := Aftermath.explain(battle)
	if not explanation.is_empty():
		lines.append("\n".join(explanation) + "\n")
	for ship: Dictionary in battle.ships:
		if ship.status != "not_arrived":
			lines.append("%s%s: %s%s, %d of %d points left" % ["◆ " if ship.enemy else "", ship.name,
					ship.status, _fate(ship), roundi(ship.points), roundi(ship.max_points)])
	if roundi(battle.state.standing.opinion) != 0:
		lines.append("\nThe enemy's opinion of you: %+d" % roundi(battle.state.standing.opinion))
	if battle.tutorial != null:
		var is_met: bool = battle.state.objective_status == "met"
		show_window("Orientation complete" if is_met else "Orientation failed",
				"You are now qualified to visit strangers. Help covers fighters, repairs and other details. "
				+ "For more practice, try the Basic training challenges." if is_met
				else "The station is still open for business. Your ships have to capture it and hold it."
				+ "".join(explanation.map(func(line: String) -> String: return "\n\n" + line)), [
			["Challenges", show_battles],
			["Replay tutorial", battle.start_tutorial],
			["Main menu", show_menu]])
		return
	if battle.campaign.fighting:
		lines.append("\nWrecks and prisoners will be dealt with over the next few days.")
		show_window("%s: %+d" % [title, roundi(score)], "\n".join(lines),
				[["Back to the map", battle.campaign.finish_battle]])
		return
	show_window("%s: %+d" % [title, roundi(score)], "\n".join(lines), [
		["Retry", func() -> void: battle.new_battle(int(Time.get_unix_time_from_system()))],
		["Replay same battle", func() -> void: battle.replay()],
		["Edit the level", battle.creator.edit] if battle.creator.playing else ["Challenges", show_battles],
		["Main menu", show_menu],
	])


## What became of the people aboard, for the result.
func _fate(ship: Dictionary) -> String:
	if ship.air_lost:
		return ", lost with its air"
	if ship.deserted:
		return " and gone for good"
	var text := ""
	if ship.betrayed:
		text += " after it had surrendered"
	if ship.status == "seized":
		text += ", %s of its crew captured" % _people(ship.captives) if ship.captives >= 1.0 \
				else ", no survivors among its crew"
	return text


func show_error(message: String, has_menu := true) -> void:
	_panels.hide()
	show_window("Cannot start the battle", message, [["Main menu", show_menu]] if has_menu
			else [["Quit", func() -> void: get_tree().quit()]])


func log_line(line: String) -> void:
	_log_lines.append(line)
	if _log_lines.size() > MAX_MESSAGES:
		_log_lines.pop_front()
	# Messages from the same moment are spoken together.
	if Engine.get_process_frames() != _latest_frame:
		_latest_frame = Engine.get_process_frames()
		_latest_count = 0
	_latest_count += 1
	_show_recent()


func _show_recent() -> void:
	# Fewer when text is large, or they would leave no room for the panels.
	var shown := floori(LOG_LINES / pow(maxf(1.0, battle.settings.text_scale), 1.5))
	var recent := _log_lines.slice(-shown)
	var older := recent.slice(0, maxi(0, recent.size() - mini(_latest_count, shown)))
	_log.text = "\n".join(older)
	_log.visible = not older.is_empty()
	_latest.text = "\n".join(recent.slice(older.size()))


func log_event(event: Dictionary) -> void:
	var ship := _name_of(event.ship)
	var target := _name_of(event.target)
	var text := ""
	match event.kind:
		"arrived": text = "%s has arrived" % ship
		"disabled": text = "%s %s" % [ship, "has no crew left to work it"
				if "crew" in battle.ships[event.ship].failed else "is disabled"]
		"destroyed": text = "%s is destroyed" % ship
		"departed": text = "%s has left" % ship
		"party_started": text = "%s sends its regards to %s" % [ship, target]
		"party_won": text = "%s has seized %s" % [ship, target]
		"party_lost":
			text = "%s lost its party on %s" % [ship, target]
			if event.gauge != "":
				text += ", but not before it damaged the " + event.gauge
		"fighters_launched":
			text = "%s launches fighters %s" % [ship, "to stand guard" if ship == target
					else "toward %s" % target]
		"gauge_failed":
			if battle.ships[event.ship].status != "active":
				return  # The same hit put it out of action, which is the news that matters.
			match event.gauge:
				"engines": text = "%s has lost its engines and is adrift" % ship
				"guns": text = "%s has no working guns" % ship
				"reactor": text = "%s has lost its reactor and cannot recharge" % ship
				"air": text = "%s has lost its air, with %d seconds to repair it" % [ship,
						ceili(battle.ships[event.ship].air_seconds)]
				"defenders": text = "%s has no defenders left" % ship
				"morale":
					if not _fights_on(event.ship):
						return  # "wavering" says so already.
					text = "The crew of %s has lost heart" % ship
		"gauge_restored":
			match event.gauge:
				"defenders": text = "%s has defenders again" % ship
				"morale":
					if not _fights_on(event.ship):
						return  # "steadied" says so already.
					text = "Morale has recovered on %s" % ship
				_: text = "%s has repaired its %s" % [ship, event.gauge]
		"air_lost": text = "Only the vital crew is left on %s" % ship
		"wavering":
			var aboard: Dictionary = battle.ships[event.ship]
			text = "The crew of %s has lost heart" % ship
			if aboard.unrest != "none" and aboard.enemy:
				text += " and may surrender"
			elif aboard.unrest != "none":
				text += ". It will %s after %d more seconds under fire" % ["mutiny"
						if battle.state.standing.own_crews_mutiny else "surrender",
						ceili(aboard.unrest_seconds)]
		"steadied": text = "The crew of %s will fight on" % ship
		"surrendered": text = "%s has surrendered" % ship
		"mutiny": text = "Mutiny on %s! %s sends the defenders against it" % [ship,
				battle.settings.input_name("quell_mutiny")]
		"mutiny_quelled": text = "The defenders of %s have put down the mutiny" % ship
		"mutiny_lost":
			var aboard: Dictionary = battle.ships[event.ship]
			text = "Mutineers have taken %s out of the battle" % ship
			if aboard.deserted:
				text = "Mutineers have taken %s for good" % ship
			elif aboard.status == "seized":
				text = "Mutineers hand %s to the enemy" % ship
		"quarter_refused": text = "%s fires on %s, which has surrendered" % [ship, target]
		"scuttled": text = "The crew of %s scuttled it rather than lose it to %s" % [target, ship]
		"shields_down": text = "%s has lost its shields" % ship
		"rested": text = "%s has rested and can fight again" % ship
		"shields_restored": text = "%s has its shields back" % ship
		"fighters_lost": text = "%s lost a fighter swarm" % ship
		_: return
	log_line("%s  %s" % [_time(battle.state.seconds), text])


## Whether a crew keeps fighting whatever happens to its morale.
func _fights_on(ship: int) -> bool:
	return battle.ships[ship].enemy and battle.state.standing.enemy_never_surrenders


## Says that the objective has been met or lost, or is open again.
func log_objective() -> void:
	log_news(_objective_text())


func log_news(text: String) -> void:
	log_line("%s  %s" % [_time(battle.state.seconds), text])


## A ship's name with its number on the map, which also marks enemies.
func _name_of(index: int) -> String:
	return "%s (%s)" % [battle.ships[index].name, battle.tag(index)]


## Rounded up, so that a ship with any hull left never seems to have none.
func _hull_percent(ship: Dictionary) -> int:
	return ceili(100.0 * ship.hull)


# --- Every frame ---

func refresh() -> void:
	if battle.state.is_empty():
		_lay_out()
		return
	_refresh_lesson()
	_clock.text = _time(battle.state.seconds)
	_pause.text = "Resume" if battle.paused else "Pause"
	for i in _speeds.size():
		_speeds[i].set_pressed_no_signal(battle.speed == BattleView.SPEEDS[i])
	_objective.text = _objective_text() if battle.survival.fighting else "Objective: " + _objective_text()
	# Until the goal is met it counts against the player, which would look like losing.
	_score.visible = battle.state.objective_status != "pending" and not battle.survival.fighting
	_score.text = "Score: %+d" % roundi(battle.state.score)
	_reinforcements.text = _reinforcement_text()
	_reinforcements.visible = _reinforcements.text != ""
	for i: int in _cards:
		_refresh_card(i)
	_refresh_warnings()
	_refresh_orders()
	_view_more.visible = battle.settings.more_view
	_leave.text = "End battle" if battle.state.can_end else "Withdraw"
	_view_button.text = "Less" if _view_more.visible else "Move view"
	_refresh_target()
	_lay_out()


func _objective_text() -> String:
	if battle.survival.fighting:
		return battle.survival.wave_text()
	var objective: Dictionary = battle.setup.objective
	if objective.is_empty():
		return "No objective"
	if battle.state.can_end:
		return "%s. End the battle when you are ready" \
				% ("Complete" if battle.state.objective_status == "met" else "Failed")
	if battle.state.objective_status == "met":
		return "Complete. Withdraw across the boundary"
	if battle.state.objective_status == "failed":
		return "Failed. Withdraw across the boundary"
	var target := _name_of(objective.target) if objective.target >= 0 else ""
	match objective.type:
		"destroy":
			# Attacking a disabled ship does not destroy it, so this names the order that does.
			return "%s or seize %s" % ["Finish off" if battle.state.target_taken else "Destroy", target]
		"protect":
			return "Protect %s for %s" % [target,
					_time(maxf(0.0, objective.until_seconds - battle.state.seconds))]
		"defeat":
			return "Put every enemy ship out of action"
		"wound":
			return "Enemy points lost: %d%% of %d%%" % [
					floori(100.0 * battle.state.enemy_points_lost), roundi(100.0 * objective.share)]
	if not battle.state.target_taken:
		return "Disable or seize %s, then hold it" % target
	return "Hold %s: %d of %ds%s" % [target, floori(battle.state.held_seconds),
			roundi(objective.hold_seconds), ", enemy too close" if battle.state.contested else ""]


func _reinforcement_text() -> String:
	if battle.survival.endless:
		return battle.survival.coming_text()
	var next: Dictionary = {}
	for ship: Dictionary in battle.ships:
		if ship.status == "not_arrived" and (next.is_empty() or ship.arrives_at < next.arrives_at):
			next = ship
	if next.is_empty():
		return ""
	return "%s reinforcements in %s" % ["Enemy" if next.enemy else "Your",
			_time(maxf(0.0, next.arrives_at - battle.state.seconds))]


func _refresh_card(index: int) -> void:
	var ship: Dictionary = battle.ships[index]
	var card: Dictionary = _cards[index]
	card.button.set_pressed_no_signal(index in battle.selected)
	card.button.disabled = ship.status != "active"
	card.button.text = "%s  (%d points)" % [card.title, roundi(ship.points)]
	_set_meter(card.hull, ship.hull, "Hull %d%%" % _hull_percent(ship))
	_set_meter(card.power, ship.power, "Power %d%%" % roundi(100.0 * ship.power))
	_set_meter(card.fighters, ship.fighters / maxf(1.0, ship.max_fighters),
			"Fighters %d" % roundi(ship.fighters))
	var status: String = ship.status.capitalize()
	if ship.status == "active":
		status = "Withdrawing" if ship.leaving else ORDER_NAMES[ship.order]
		if ship.order == "range" and ship.target >= 0:
			status = "Attacking %s" % battle.tag(ship.target)
		elif ship.order == "range":
			status = "Staying close to an enemy"
		if ship.shields_down:
			status += ", SHIELDS DOWN"
		elif ship.in_crossfire:
			status += ", IN CROSSFIRE"
		elif ship.under_fire:
			status += ", under fire"
		elif ship.power < 0.99:
			status += ", recharging fast"
		if "engines" in ship.failed:
			status = "Adrift" + status.substr(status.find(",")) if "," in status else "Adrift"
	card.status.text = status
	var wrong := troubles(ship)
	card.condition.text = _condition_text(wrong)
	card.condition.tooltip_text = "%s: %s.\nShows or hides a meter for everything that can fail." \
			% [card.title, ", ".join(wrong) if not wrong.is_empty() else "no damage"]
	card.condition.accessibility_description = card.condition.tooltip_text
	card.condition.disabled = ship.status != "active"
	for gauge: String in card.gauges:
		_set_meter(card.gauges[gauge], ship.gauges[gauge],
				"%s %d%%" % [gauge.capitalize(), ceili(100.0 * ship.gauges[gauge])])
	card.details_text.text = "%s crew, %s defenders\n%s" % [_people(ship.crew),
			_people(ship.defenders), "Repairing the %s" % ship.repairing if ship.repairing != ""
			else "Nothing to repair here"]


## Warns about the player's ships that should pull back. A warning keeps its place while it lasts.
func _refresh_warnings() -> void:
	var now: float = battle.state.seconds
	for i in _warned.size():
		if _warned[i].is_empty():
			continue
		var ship: Dictionary = battle.ships[_warned[i].ship]
		if ship.needs_rest:
			_warned[i].until = now + WARNING_SECONDS
			_warned[i].ended = -1
		elif _warned[i].ended >= 0:
			if Time.get_ticks_msec() - _warned[i].ended > EMPTY_MSEC:
				_warned[i] = {}
		# Gone at once if someone acted on it, or if it is too late.
		elif now > _warned[i].until or ship.status != "active" or ship.order == "retreat" \
				or ship.leaving:
			_warned[i].ended = Time.get_ticks_msec()
	while not _warned.is_empty() and _warned.back().is_empty():
		_warned.pop_back()
	for i: int in _cards:
		if not battle.ships[i].needs_rest or _warned.any(func(warning: Dictionary) -> bool:
				return warning.get("ship", -1) == i):
			continue
		var place := _warned.find({})
		if place < 0:
			place = _warned.size()
			_warned.append({})
		_warned[place] = {ship = i, until = now + WARNING_SECONDS, ended = -1}
	while _warnings.get_child_count() < _warned.size():
		_add_warning(_warnings.get_child_count())
	for i in _warnings.get_child_count():
		var panel: Control = _warnings.get_child(i)
		var is_used := _is_warning(i)
		panel.visible = i < _warned.size()
		panel.modulate.a = 1.0 if is_used else 0.0
		var button: Button = panel.get_meta("button")
		button.disabled = not is_used
		var label: Label = panel.get_meta("label")
		var text := warning_text(battle.ships[_warned[i].ship]) if is_used else ""
		if label.text != text:  # Or screen readers would keep repeating it.
			label.text = text
			button.accessibility_name = "Pull back %s" % battle.ships[_warned[i].ship].name \
					if is_used else ""


func _is_warning(place: int) -> bool:
	return place < _warned.size() and not _warned[place].is_empty() and _warned[place].ended < 0


## Why a ship should pull back.
func warning_text(ship: Dictionary) -> String:
	var reason := "it is almost out of power"
	if ship.unrest == "wavering":
		reason = "its crew is about to %s" % ("mutiny" if battle.state.standing.own_crews_mutiny
				else "surrender")
	elif ship.shields_down:
		reason = "its shields are down"
	return "%s is under fire, and %s." % [ship.name, reason]


func _add_warning(place: int) -> void:
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 12)
	var panel := make_panel(row, _warnings)
	panel.theme_type_variation = &"WarningPanel"
	var label := add_label(row, 16)
	label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	label.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	label.set(&"accessibility_live", LIVE_POLITE)
	var button := make_button("Pull back", func() -> void:
		if _is_warning(place):
			battle.pull_back_ship(_warned[place].ship),
			"Send this ship out of reach of the enemy until it has its power back.")
	button.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	row.add_child(button)
	panel.set_meta("label", label)
	panel.set_meta("button", button)


## The two most urgent problems. The tooltip has the rest.
func _condition_text(wrong: Array[String]) -> String:
	if wrong.is_empty():
		return "No damage"
	var text := ", ".join(wrong.slice(0, 2))
	return text[0].to_upper() + text.substr(1)


func _refresh_orders() -> void:
	_orders.visible = not battle.selected.is_empty()
	if not _orders.visible:
		return
	var ship: Dictionary = battle.ships[battle.selected[0]]
	_orders_title.text = "Orders for %s" % (_name_of(battle.selected[0])
			if battle.selected.size() == 1 else battle.selected_tags())
	_refresh_main_orders()
	var can_move := battle.selected.any(
			func(i: int) -> bool: return battle.ships[i].can_maneuver)
	for button in _moves:
		button.visible = can_move
	var mutinies := battle.selected.filter(
			func(i: int) -> bool: return battle.ships[i].unrest == "mutiny")
	_arm.visible = mutinies.is_empty()
	_quell.visible = not mutinies.is_empty()
	_repairs.visible = mutinies.is_empty()  # Nobody repairs anything now, and the row needs the room.
	if _quell.visible:
		_quell.text = "Quell mutiny (%d%% odds)" % roundi(100.0 * battle.ships[mutinies[0]].quell_odds)
	_quarter.set_pressed_no_signal(ship.quarter)
	_quarter.text = "Quarter: given" if ship.quarter else "Quarter: refused"
	_shield.set_value_no_signal(ship.shield_share)
	_shield_label.text = "Guns %d%%  /  Shields %d%%" % [
			roundi(100.0 - 100.0 * ship.shield_share), roundi(100.0 * ship.shield_share)]
	for i in _stances.size():
		_stances[i].set_pressed_no_signal(ship.stance == i)
		_stances[i].visible = can_move  # Stances only decide how a ship moves.
	_repairs.selected = MACHINES.find(ship.repairs) + 1
	for i in MACHINES.size():
		_repairs.set_item_disabled(i + 1, not ship.gauges.has(MACHINES[i]))  # Stations have no engines.
	_refresh_fighters()


func _refresh_main_orders() -> void:
	var focus := battle.focus
	_attack.text = "Attack..."
	if battle.can_attack_focus():
		_attack.text = "Attack %s" % battle.tag(focus)
	_board_order.disabled = focus < 0
	var waypoints := battle.drawn_path.size()
	_follow.visible = battle.click_mode == "waypoint"
	_follow.disabled = waypoints == 0
	_follow.text = "Follow %d waypoint%s" % [waypoints, "" if waypoints == 1 else "s"]
	for mode: String in _click_modes:
		_click_modes[mode].set_pressed_no_signal(battle.click_mode == mode)
	_prompt.text = {move = "Click a destination.", attack = "Click an enemy, marked ◆.",
			face = "Click a point to face.",
			waypoint = "Click each point in turn, then Follow."}.get(battle.click_mode, "")
	_more.visible = battle.settings.more_orders
	_more_button.text = "Fewer orders" if _more.visible else "More orders"


func _refresh_fighters() -> void:
	var aboard := 0.0
	var rearming := 0.0
	for ship in battle.selected:
		aboard += battle.ships[ship].fighters
		rearming = maxf(rearming, battle.ships[ship].rearm_seconds)
	_fighters_label.text = "Send %d%% of %d aboard%s" % [roundi(100.0 * battle.launch_share),
			roundi(aboard), "" if rearming <= 0.0 else ", rearming %ds" % ceili(rearming)]
	_launch.text = "Launch to stand guard" if battle.focus < 0 \
			else "Launch at %s" % battle.tag(battle.focus)


func _refresh_lesson() -> void:
	var tutorial := battle.tutorial
	var cleared := battle.survival.is_cleared()
	_lesson.visible = cleared or (tutorial != null and not tutorial.is_over())
	if not _lesson.visible:
		for frame in _spotlights:
			frame.hide()
		return
	var title := "The visitors have had enough"
	var text := "Board their ships now if you want to keep any. Otherwise, show everyone out."
	if not cleared:
		title = tutorial.title()
		text = tutorial.text()
	if cleared:
		_lesson_button.text = "End visiting hours"
	elif tutorial.is_stuck():
		title = "Station destroyed"
		text = "You need the station intact, so this step cannot be completed. Fortunately, it was insured."
		_lesson_button.text = "Restart"
	else:
		_lesson_button.text = "Next" if tutorial.already_done else "Skip"
	_refresh_spotlights(tutorial)
	# Only changes, or screen readers would keep repeating it.
	if _lesson_title.text != title or _lesson_text.text != text:
		_lesson_title.text = title
		_lesson_text.text = text


## Frames the buttons and cards that the current lesson mentions.
func _refresh_spotlights(tutorial: Tutorial) -> void:
	var wanted: Array[Control] = []
	# A wave of survival has no lessons, but uses their panel.
	for name: String in tutorial.lessons[tutorial.index].get("show", []) if tutorial != null else []:
		var places: Dictionary = {pause = _pause, fast = _speeds[3], move = _move, attack = _attack,
				board = _board_order, leave = _leave, pull_back = _pull_back,
				 all_ships = _all_ships, goal = _objective}
		var place: Control = places.get(name)
		for i: int in _cards:
			if battle.ships[i].name == name:
				place = _cards[i].button
		if place != null and place.is_visible_in_tree() and not is_blocking():
			wanted.append(place)
	while _spotlights.size() < wanted.size():
		var frame := Panel.new()
		frame.mouse_filter = Control.MOUSE_FILTER_IGNORE
		add_child(frame)
		move_child(frame, _overlay.get_index())
		_spotlights.append(frame)
	for i in _spotlights.size():
		_spotlights[i].visible = i < wanted.size()
		if i < wanted.size():
			var area := wanted[i].get_global_rect().grow(5.0)
			_spotlights[i].global_position = area.position
			_spotlights[i].size = area.size
			_spotlights[i].add_theme_stylebox_override("panel",
					_box(Color.TRANSPARENT, 0, battle.settings.color(&"warning"), 4))


func _refresh_target() -> void:
	_target.visible = battle.focus >= 0
	if battle.focus != _revealed:
		_revealed = battle.focus
		_reveal_target()
	if not _target.visible:
		return
	var ship: Dictionary = battle.ships[battle.focus]
	_target_title.text = "%s  %s" % [battle.tag(battle.focus), ship.name]
	var wrong := troubles(ship)
	_target_info.text = "%s\n%s\nHull %d%%    Power %d%%\n%s\nCrew %s, defenders %s\nFighters aboard %d\nPoints %d of %d\nPopulation %s" % [ship["class"].capitalize(),
			ship.status.capitalize()
			+ (", shields down" if ship.shields_down and ship.status == "active" else "")
			+ (", in crossfire" if ship.in_crossfire else ""),
			_hull_percent(ship), roundi(100.0 * ship.power),
			"Everything aboard works" if wrong.is_empty() else "Damage: " + ", ".join(wrong),
			_people(ship.crew), _people(ship.defenders),
			roundi(ship.fighters), roundi(ship.points), roundi(ship.max_points),
			"gone, except for the vital crew" if ship.air_lost else _people(ship.population)]
	_range_label.text = "Range %d" % roundi(battle.engage_range)
	if ship.status == "active":
		var reach := BattleView.reach(ship)
		_range_label.text += ", %s its reach of %d" % [
				"within" if battle.engage_range <= reach else "beyond", roundi(reach)]
	_engage.disabled = ship.status == "disabled"
	_finish.disabled = ship.status != "disabled"
	var boarder := _best_boarder()
	if boarder < 0:
		_board.disabled = true
		_board.text = "Select a ship to board with"
		return
	var refusal: String = battle.sim.check_boarding(boarder, battle.focus)
	_board.disabled = refusal != ""
	_board.text = refusal if refusal != "" else "Send boarding party (%d%% odds)" % roundi(
			100.0 * battle.sim.boarding_odds(battle.focus))


## Scrolls to the buttons for a newly chosen enemy, in case large text has left them out of view.
func _reveal_target() -> void:
	for control: Control in [get_viewport().gui_get_hovered_control(),
			get_viewport().gui_get_focus_owner()]:
		# Someone is using the column, for example to step through enemies. It must not move then.
		if control != null and _right_scroll.is_ancestor_of(control):
			return
	# The panel has just appeared, so it gets its place first.
	for i in 2:
		await get_tree().process_frame
	if _target.is_visible_in_tree():
		_right_scroll.ensure_control_visible(_range_label)
		_right_scroll.ensure_control_visible(_finish)


## The selected ship that can board now, or else any selected ship, to explain why not.
func _best_boarder() -> int:
	for ship in battle.selected:
		if battle.sim.check_boarding(ship, battle.focus) == "":
			return ship
	return -1 if battle.selected.is_empty() else battle.selected[0]


func _people(count: float) -> String:
	if count >= 1e5:
		return "%.1f million" % (count / 1e6)
	var people := roundi(count)
	return str(people) if people < 1000 else "%d,%03d" % [people / 1000, people % 1000]


func _time(seconds: float) -> String:
	return time_text(seconds)


static func time_text(seconds: float) -> String:
	return "%d:%02d" % [int(seconds) / 60, int(seconds) % 60]


# --- Building the panels ---

## Panels in rows that never overlap: a bar, then both sides, then orders and messages.
func _build_layout() -> void:
	_panels = VBoxContainer.new()
	_panels.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT, Control.PRESET_MODE_MINSIZE, 12)
	_panels.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_panels.add_theme_constant_override("separation", 8)
	add_child(_panels)
	_body = HBoxContainer.new()
	_body.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_body.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_panels.add_child(_body)
	var main := VBoxContainer.new()
	main.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	main.mouse_filter = Control.MOUSE_FILTER_IGNORE
	main.add_theme_constant_override("separation", 8)
	_body.add_child(main)
	_middle = HBoxContainer.new()
	_middle.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_middle.mouse_filter = Control.MOUSE_FILTER_IGNORE
	main.add_child(_middle)
	_left_scroll = make_scroll(_middle)
	_left_scroll.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	_warning_scroll = make_scroll(_middle)
	# No larger than the warnings, so that clicks beside them reach the map.
	_warning_scroll.size_flags_horizontal = Control.SIZE_EXPAND | Control.SIZE_SHRINK_CENTER
	_warning_scroll.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	_warnings = VBoxContainer.new()
	_warnings.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_warnings.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_warning_scroll.add_child(_warnings)
	_right_scroll = make_scroll(_middle)
	_right_scroll.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	_bottom = HBoxContainer.new()
	_bottom.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_bottom.add_theme_constant_override("separation", 16)
	main.add_child(_bottom)


## Buttons come first and texts that change last, so that nothing moves under the mouse.
func _build_top_bar() -> void:
	var row := HFlowContainer.new()
	row.add_theme_constant_override("h_separation", 12)
	_top = make_panel(row, _panels)
	_panels.move_child(_top, 0)
	_clock = add_label(row, 20)
	_clock.accessibility_name = "Battle time"
	_pause = make_button("Pause", func() -> void: battle.toggle_pause())
	add_tip(_pause, "pause", "You can give orders while paused.")
	row.add_child(_pause)
	for value in BattleView.SPEEDS:
		var button := make_button("%sx" % str(value).trim_suffix(".0"), func() -> void: battle.speed = value)
		button.accessibility_name = "Speed %s times" % str(value).trim_suffix(".0")
		button.toggle_mode = true
		_speeds.append(button)
		row.add_child(button)
	var report := make_button("Report", show_report)
	add_tip(report, "report", "Pause and read a full report of the battle.")
	row.add_child(report)
	var help := make_button("Help", show_help)
	add_tip(help, "help", "Pause and see the briefing and controls.")
	row.add_child(help)
	var settings := make_button("Settings", func() -> void: show_settings(),
			"Escape: display, accessibility and controls.")
	row.add_child(settings)
	_hide = make_button("Hide panels", toggle_panels)
	add_tip(_hide, "hide_panels", "Show or hide the side panels.")
	row.add_child(_hide)
	_objective = add_label(row, 15)
	_score = add_label(row, 15)
	_reinforcements = add_label(row, 15)


## Lessons span the window, so that they stay short even with large text.
func _build_lesson() -> void:
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 16)
	_lesson = make_panel(row, _panels)
	_panels.move_child(_lesson, 1)
	var words := VBoxContainer.new()
	words.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	row.add_child(words)
	_lesson_title = add_label(words, 18)
	_lesson_text = add_label(words, 16)
	for label: Label in [_lesson_title, _lesson_text]:
		label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		label.set(&"accessibility_live", LIVE_POLITE)
	_lesson_button = make_button("Skip", func() -> void:
		if battle.survival.fighting:
			battle.end_visit()
		elif battle.tutorial.is_stuck():
			battle.start_tutorial()
		else:
			battle.tutorial.advance())
	_lesson_button.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	row.add_child(_lesson_button)
	_lesson.hide()


func _build_fleet_and_log() -> void:
	_fleet = VBoxContainer.new()
	_fleet.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_fleet.add_theme_constant_override("separation", 8)
	_left_scroll.add_child(_fleet)
	_log_box = VBoxContainer.new()
	_log_box.size_flags_vertical = Control.SIZE_SHRINK_END
	_log_box.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_bottom.add_child(_log_box)
	_log = add_label(_log_box, 15)
	_latest = add_label(_log_box, 15)
	for label: Label in [_log, _latest]:
		label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		label.add_theme_constant_override("outline_size", 5)
	# Screen readers speak this once they finish what they are saying.
	_latest.set(&"accessibility_live", LIVE_POLITE)


func _rebuild_fleet() -> void:
	for child in _fleet.get_children():
		child.queue_free()
	_cards.clear()
	for i: int in battle.own_ships():
		var ship: Dictionary = battle.ships[i]
		var box := VBoxContainer.new()
		var title := "%d  %s" % [_cards.size() + 1, ship.name]
		var button := make_button(title, func() -> void:
			battle.select([i], battle.settings.click_adds or Input.is_key_pressed(KEY_SHIFT)))
		button.toggle_mode = true
		button.alignment = HORIZONTAL_ALIGNMENT_LEFT
		button.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		box.add_child(button)
		var hull := _meter(box, "Hull", &"player")
		var power := _meter(box, "Power", &"text")
		var fighters := _meter(box, "Fighters", &"warning")
		# Every meter would crowd the panel, so the card names the worst problems and opens on request.
		var details := VBoxContainer.new()
		details.visible = false
		var condition := make_button("No damage", func() -> void: details.visible = not details.visible)
		condition.toggle_mode = true
		condition.alignment = HORIZONTAL_ALIGNMENT_LEFT
		# Always one line. Wrapping would push the cards below it around during a battle.
		condition.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
		box.add_child(condition)
		box.add_child(details)
		var gauges: Dictionary = {}
		for gauge: String in ship.gauges:
			gauges[gauge] = _meter(details, gauge.capitalize(), &"player", 118)
		var details_text := add_label(details, 14)
		details_text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		var status := add_label(box, 14)
		status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		status.add_theme_color_override("font_color", battle.settings.color(&"dim"))
		make_panel(box, _fleet)
		_cards[i] = {title = title, button = button, hull = hull, power = power, fighters = fighters,
				condition = condition, details = details, gauges = gauges,
				details_text = details_text, status = status}


func _build_orders() -> void:
	_orders_scroll = make_scroll(_bottom)
	_orders_scroll.size_flags_vertical = Control.SIZE_SHRINK_END
	var box := VBoxContainer.new()
	_orders = make_panel(box, _orders_scroll)
	_orders.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	var top: Container = HBoxContainer.new()
	box.add_child(top)
	_orders_title = add_label(top, 16)
	_orders_title.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_quell = make_button("Quell mutiny", func() -> void: battle.quell_mutiny())
	add_tip(_quell, "quell_mutiny", "send the defenders against the mutineers. If it fails, or you do "
			+ "nothing, you lose the ship, perhaps for good.")
	top.add_child(_quell)
	_more_button = make_button("More orders", func() -> void:
		battle.settings.change(&"more_orders", not battle.settings.more_orders),
			"Shields, fighters, repairs, facing and other advanced orders.")
	top.add_child(_more_button)
	_build_main_orders(box)
	_more = VBoxContainer.new()
	box.add_child(_more)
	top = HFlowContainer.new()
	_more.add_child(top)
	_quarter = make_button("Quarter: given", func() -> void: battle.toggle_quarter())
	_quarter.toggle_mode = true
	add_tip(_quarter, "quarter", "spare enemies that surrender, or refuse and keep firing. Refusing costs "
			+ "you the enemy's good opinion.")
	top.add_child(_quarter)
	_arm = make_button("Arm crew", func() -> void: battle.arm_crew())
	add_tip(_arm, "arm_crew", "turn part of the crew into defenders against boarders. They fight less well "
			+ "than trained ones, and guns and repairs miss them.")
	top.add_child(_arm)
	# A list, because a button for each would take a whole row away from the map.
	_repairs = OptionButton.new()
	_repairs.add_item("Crew picks repairs")
	for gauge in MACHINES:
		_repairs.add_item("Repair %s first" % gauge)
	_repairs.item_selected.connect(func(index: int) -> void:
		_repairs.release_focus()
		battle.order_repairs("" if index == 0 else MACHINES[index - 1]))
	add_tip(_repairs, "repairs", "choose what the crew repairs first. Repairs are much faster out of enemy fire.")
	top.add_child(_repairs)

	var moves := HFlowContainer.new()
	_more.add_child(moves)
	_add_click_mode(moves, "face", "Turn...", "face",
			"then click the map. The ships keep that side toward the point.")
	_moves.append(_click_modes.face)
	_add_click_mode(moves, "waypoint", "Waypoints...", "add_waypoint",
			"then click each point in turn, and choose Follow.")
	_moves.append(_click_modes.waypoint)
	for entry: Array in [
			["Hold orbit", "orbit", func() -> void: battle.order_orbit(),
				"circle at the current height. Needs almost no thrust, so guns stay accurate."],
			["Turn freely", "free_guns", func() -> void:
				battle.order(func(ship: int) -> String: return battle.sim.set_facing(ship, null)),
				"let the crew turn to bring guns to bear."],
			["Cancel orders", "clear", func() -> void:
				battle.order(func(ship: int) -> String: return battle.sim.clear_order(ship)),
				"forget the last order. The crew then acts as set below: Cautious, Standard or Aggressive."]]:
		var button := make_button(entry[0], entry[2])
		add_tip(button, entry[1], entry[3])
		_moves.append(button)
		moves.add_child(button)
	var crash := make_button("Crash...", _ask_crash, "Fly into the nearest planet or moon.")
	_moves.append(crash)
	moves.add_child(crash)
	var give_up := make_button("Surrender...", ask_surrender)
	add_tip(give_up, "surrender", "stop fighting for good, to save the crew.")
	moves.add_child(give_up)

	var settings := HFlowContainer.new()
	settings.add_theme_constant_override("h_separation", 10)
	_more.add_child(settings)
	_shield = _slider(settings, "Share of power for shields", 0.0, 1.0, 0.05)
	_shield.value_changed.connect(func(value: float) -> void:
		battle.order(func(ship: int) -> String: return battle.sim.set_shield_share(ship, value)))
	_shield_label = add_label(settings, 14)
	for i in STANCES.size():
		var button := make_button(STANCES[i], func() -> void:
			battle.order(func(ship: int) -> String: return battle.sim.set_stance(ship, i)),
				STANCE_HELP[i])
		button.toggle_mode = true
		_stances.append(button)
		settings.add_child(button)

	var hangar := HFlowContainer.new()
	hangar.add_theme_constant_override("h_separation", 10)
	_more.add_child(hangar)
	var share := _slider(hangar, "Share of fighters to launch", 0.25, 1.0, 0.25)
	share.value = 0.5
	share.value_changed.connect(func(value: float) -> void: battle.launch_share = value)
	_fighters_label = add_label(hangar, 14)
	_launch = make_button("", func() -> void: battle.launch(battle.focus))
	add_tip(_launch, "launch", "attack the enemy shown at the top right, or guard if there is none.")
	hangar.add_child(_launch)
	var recall := make_button("Recall", func() -> void:
		battle.order(func(ship: int) -> String: return battle.sim.recall_fighters(ship)))
	add_tip(recall, "recall", "bring fighters home. They must rearm before launching again.")
	hangar.add_child(recall)


## The few orders that win battles. Everything else is under More orders.
func _build_main_orders(parent: Control) -> void:
	var row := HFlowContainer.new()
	row.add_theme_constant_override("h_separation", 10)
	parent.add_child(row)
	_add_click_mode(row, "move", "Move...", "map_order", "on empty space does the same.")
	_move = _click_modes.move
	_attack = make_button("Attack...", func() -> void: battle.attack())
	_attack.toggle_mode = true
	_click_modes.attack = _attack
	add_tip(_attack, "map_order", "on an enemy does the same. Without an enemy chosen, this asks for one.")
	row.add_child(_attack)
	_board_order = make_button("Board", func() -> void: battle.board())
	add_tip(_board_order, "close_in", "come alongside the enemy you chose, or send the party once there.")
	row.add_child(_board_order)
	_pull_back = make_button("Pull back", func() -> void: battle.pull_back())
	add_tip(_pull_back, "pull_back",
			"get out of reach of every enemy, and rest there until the power is back.")
	row.add_child(_pull_back)
	_leave = make_button("Withdraw", func() -> void: battle.leave())
	add_tip(_leave, "leave", "fly out of the battle across the boundary. Once the objective is decided, "
			+ "many battles end right here instead.")
	row.add_child(_leave)
	_moves.append_array([_move, _board_order, _pull_back, _leave])
	_follow = make_button("", func() -> void: battle.follow_waypoints(),
			"Send the selected ships along the waypoints.")
	row.add_child(_follow)
	_prompt = add_label(row, 15)
	_prompt.set(&"accessibility_live", LIVE_POLITE)


## A button that stays down until the player clicks the map.
func _add_click_mode(parent: Control, mode: String, text: String, action: String, help: String) -> void:
	var button := make_button(text, func() -> void: battle.ask_for_click(mode))
	button.toggle_mode = true
	add_tip(button, action, help)
	parent.add_child(button)
	_click_modes[mode] = button


## Everything the map needs, for players who use only one mouse button and no keyboard.
func _build_map_panel(parent: Control) -> void:
	var box := VBoxContainer.new()
	make_panel(box, parent)
	var view := HFlowContainer.new()
	box.add_child(view)
	_view_more = HFlowContainer.new()
	box.add_child(_view_more)
	var middle := func() -> Vector2: return get_viewport_rect().size / 2.0
	for entry: Array in [
			["Left", "pan_left", func() -> void: battle.map.pan(Vector2(PAN_STEP, 0))],
			["Right", "pan_right", func() -> void: battle.map.pan(Vector2(-PAN_STEP, 0))],
			["Up", "pan_up", func() -> void: battle.map.pan(Vector2(0, PAN_STEP))],
			["Down", "pan_down", func() -> void: battle.map.pan(Vector2(0, -PAN_STEP))],
			["Zoom in", "zoom_in", func() -> void:
				battle.map.zoom_at(middle.call(), BUTTON_ZOOM)],
			["Zoom out", "zoom_out", func() -> void:
				battle.map.zoom_at(middle.call(), 1.0 / BUTTON_ZOOM)],
			["Show all", "reset_view", func() -> void: battle.map.reset()],
			["Next enemy", "next_target", func() -> void: battle.cycle_target(1)],
			["All ships", "fleet", func() -> void: battle.select_all()]]:
		var button := make_button(entry[0], entry[2])
		add_tip(button, entry[1], Settings.ACTIONS[entry[1]][0].to_lower() + ".")
		(view if entry[1] in ["reset_view", "next_target", "fleet"] else _view_more).add_child(button)
		if entry[1] == "fleet":
			_all_ships = button
	_view_button = make_button("Move view", func() -> void:
		battle.settings.change(&"more_view", not battle.settings.more_view),
			"Buttons to move and zoom the map.")
	view.add_child(_view_button)


func _build_target() -> void:
	var column := VBoxContainer.new()
	column.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	column.add_theme_constant_override("separation", 8)
	_right_scroll.add_child(column)
	_build_map_panel(column)
	var box := VBoxContainer.new()
	_target = make_panel(box, column)
	_target.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_target_title = add_label(box, 16)
	_range_label = add_label(box, 14)
	_range = _slider(box, "Range to hold", 5.0, 110.0, 1.0)
	_range.value = 50
	_range.value_changed.connect(func(value: float) -> void: battle.engage_range = value)
	_engage = make_button("Attack at this range", func() -> void: battle.engage(battle.focus))
	add_tip(_engage, "engage", "hold this distance and fire on this ship until it is disabled.")
	var close := make_button("Close in to board", func() -> void: battle.close_in())
	add_tip(close, "close_in",
			"come alongside and match speed, without firing on this ship.")
	_board = make_button("", send_party)
	add_tip(_board, "board", "send boarders to the ship shown here.")
	_finish = make_button("Finish off", ask_finish_off)
	add_tip(_finish, "finish_off", "destroy a disabled ship. Nobody can take it after that.")
	for button: Button in [_engage, close, _board, _finish]:
		button.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		box.add_child(button)
	# Below the buttons, because this text grows and shrinks during a battle and would move them.
	_target_info = add_label(box, 14)
	for label: Label in [_target_title, _range_label, _target_info]:
		label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART


func send_party() -> void:
	var boarder := _best_boarder()
	if boarder < 0 or battle.focus < 0:
		return
	var refusal: String = battle.sim.send_boarding_party(boarder, battle.focus)
	if refusal != "":
		log_line(refusal)


func _build_overlay() -> void:
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 14)
	_overlay = make_panel(box)
	_overlay.theme_type_variation = &"WindowPanel"
	_overlay.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	_overlay.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_overlay.grow_vertical = Control.GROW_DIRECTION_BOTH
	_overlay_title = add_label(box, 26)
	_overlay_title.set(&"accessibility_live", LIVE_POLITE)
	_overlay_scroll = make_scroll(box)
	var inside := VBoxContainer.new()
	# Leaves room for the keyboard frame, which the scrolling area would cut off.
	var edge := MarginContainer.new()
	edge.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	for side: String in ["left", "right", "top", "bottom"]:
		edge.add_theme_constant_override("margin_" + side, 3)
	edge.add_child(inside)
	_overlay_scroll.add_child(edge)
	_overlay_text = add_label(inside, 16)
	_overlay_text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_overlay_text.set(&"accessibility_live", LIVE_POLITE)
	window_content = VBoxContainer.new()
	inside.add_child(window_content)
	_overlay_buttons = HFlowContainer.new()
	box.add_child(_overlay_buttons)
	_overlay.visibility_changed.connect(func() -> void:
		# Tab must not wander behind an open window.
		_panels.focus_behavior_recursive = Control.FOCUS_BEHAVIOR_DISABLED if _overlay.visible \
				else Control.FOCUS_BEHAVIOR_INHERITED
		battle.campaign.panels.set_blocked(_overlay.visible)
		battle.creator.panels.set_blocked(_overlay.visible))
	_overlay.hide()


func show_window(title: String, text: String, buttons: Array) -> void:
	_capturing = ""
	_grids.clear()
	_overlay_title.text = title
	_overlay_text.text = text
	_overlay_text.visible = text != ""
	for parent: Control in [_overlay_buttons, window_content]:
		for child in parent.get_children():
			parent.remove_child(child)
			child.queue_free()
	for entry: Array in buttons:
		var action: Callable = entry[1]
		_overlay_buttons.add_child(make_button(entry[0], func() -> void:
			_overlay.hide()
			action.call()))
	_overlay_scroll.scroll_vertical = 0
	_overlay.show()
	if not buttons.is_empty():
		_overlay_buttons.get_child(0).grab_focus()


## The choices inside the window, without the buttons below.
func window_buttons() -> Array:
	return window_content.find_children("*", "Button", true, false)


## Lets the keyboard start at the first choice inside the window instead of at the buttons below.
func focus_window() -> void:
	if not window_buttons().is_empty():
		window_buttons()[0].grab_focus()


func window_scroll() -> int:
	return _overlay_scroll.scroll_vertical


## Goes back to a place in a window that was built again, for the eyes and for the keyboard.
func return_to(choice: int, scrolled: int) -> void:
	await get_tree().process_frame  # Before that, nothing has a position to scroll to.
	if not _overlay.visible or window_buttons().is_empty():
		return
	_overlay_scroll.scroll_vertical = scrolled
	window_buttons()[mini(choice, window_buttons().size() - 1)].grab_focus()


func close_window() -> void:
	_overlay.hide()


func set_window_text(text: String) -> void:
	_overlay_text.text = text
	_overlay_text.visible = text != ""


## Gives a button of the window an action that may leave the window open.
func replace_button(text: String, action: Callable) -> void:
	for button: Button in _overlay_buttons.get_children():
		if button.text == text:
			var changed := make_button(text, action)
			button.add_sibling(changed)
			_overlay_buttons.remove_child(button)
			button.queue_free()
			return


## A line with a name and something to fill in, inside the window.
func add_field(title: String, field: Control) -> void:
	var row := HFlowContainer.new()
	row.add_theme_constant_override("h_separation", 12)
	window_content.add_child(row)
	var label := add_label(row, 15)
	label.text = title
	label.custom_minimum_size.x = scaled(190)
	field.set(&"accessibility_name", title)
	field.custom_minimum_size.x = scaled(280)
	row.add_child(field)


func add_input(title: String, text: String) -> LineEdit:
	var field := LineEdit.new()
	field.text = text
	add_field(title, field)
	return field


## A field for a paragraph. Tab leaves it like any other field, so that the keyboard is not caught.
func add_text(title: String, text: String) -> TextEdit:
	var field := TextEdit.new()
	field.text = text
	field.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	field.tab_input_mode = false
	add_field(title, field)
	field.custom_minimum_size = Vector2(scaled(420), scaled(120))
	return field


func add_options(title: String, options: Array) -> OptionButton:
	var field := OptionButton.new()
	for option: String in options:
		field.add_item(option)
	add_field(title, field)
	return field


func _ask_crash() -> void:
	battle.paused = true
	_crash_dialog.dialog_text = "%s will be destroyed with everyone aboard." % _selected_names()
	_crash_dialog.popup_centered()


## Destroying a helpless ship has a button of its own, and a question if the battle is about taking it.
func ask_finish_off() -> void:
	var ship: Dictionary = battle.ships[battle.focus]
	if ship.status != "disabled":
		announce("%s cannot be finished off, because it is not disabled" % ship.name)
	elif battle.is_needed_whole(battle.focus):
		battle.paused = true
		_finish_dialog.dialog_text = ("This battle is about taking %s.\n"
				+ "If you destroy it, the objective is lost.") % ship.name
		_finish_dialog.popup_centered()
	else:
		battle.finish_off(battle.focus)


func ask_surrender() -> void:
	battle.paused = true
	_surrender_dialog.dialog_text = "%s will stop fighting for the rest of the battle.\n%s" % [
			_selected_names(), "The enemy spares ships that surrender."
			if battle.state.standing.enemy_gives_quarter
			else "This enemy gives no quarter and will keep firing."]
	_surrender_dialog.popup_centered()


func _selected_names() -> String:
	var names: Array[String] = []
	for ship in battle.selected:
		names.append(battle.ships[ship].name)
	return " and ".join(names)


## A question that has to be answered before `action` happens.
func _dialog(title: String, yes: String, action: Callable) -> ConfirmationDialog:
	var dialog := ConfirmationDialog.new()
	dialog.title = title
	dialog.ok_button_text = yes
	dialog.confirmed.connect(action)
	add_child(dialog)
	return dialog


func make_panel(content: Control, parent: Control = self) -> PanelContainer:
	var panel := PanelContainer.new()
	panel.add_child(content)
	parent.add_child(panel)
	return panel


## A scrolling area that follows the keyboard.
func make_scroll(parent: Control) -> ScrollContainer:
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.follow_focus = true
	parent.add_child(scroll)
	return scroll


func add_label(parent: Control, size: int) -> Label:
	var label := Label.new()
	label.add_theme_font_size_override("font_size", scaled(size))
	if _labels.size() > 400:  # Most of these belong to windows and panels that are gone.
		_labels = _labels.filter(func(entry: Array) -> bool: return is_instance_valid(entry[0]))
	_labels.append([label, size])
	parent.add_child(label)
	return label


func _slider(parent: Control, title: String, least: float, most: float, step: float) -> HSlider:
	var slider := HSlider.new()
	slider.accessibility_name = title
	slider.min_value = least
	slider.max_value = most
	slider.step = step
	# The wheel scrolls the panel. Passing over a slider must not change an order.
	slider.scrollable = false
	slider.custom_minimum_size = Vector2(150, 28)
	slider.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	slider.drag_ended.connect(func(_changed: bool) -> void: slider.release_focus())
	parent.add_child(slider)
	return slider


func make_button(text: String, action: Callable, help := "") -> Button:
	var button := Button.new()
	button.text = text
	button.tooltip_text = help
	button.accessibility_description = help
	button.pressed.connect(func() -> void:
		# A click must not leave the arrow keys stuck on the button instead of the map.
		if _used_mouse:
			button.release_focus())
	button.pressed.connect(action)
	return button


## Explains a button together with whatever key its action has now.
func add_tip(button: Button, action: String, help: String) -> void:
	_tips.append([button, action, help])


## `label_width` lines up the bars of meters that belong together. It has to fit their longest text.
func _meter(parent: Control, title: String, color: StringName, label_width := 92) -> ProgressBar:
	var row := HBoxContainer.new()
	parent.add_child(row)
	var label := add_label(row, 14)
	label.text = title
	label.custom_minimum_size.x = scaled(label_width)
	var bar := ProgressBar.new()
	bar.accessibility_name = title
	bar.max_value = 1.0
	bar.step = 0.001
	bar.show_percentage = false
	bar.custom_minimum_size = Vector2(0, scaled(8))
	bar.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	bar.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	bar.add_theme_stylebox_override("fill", _box(battle.settings.color(color), 0))
	bar.add_theme_stylebox_override("background", _box(battle.settings.color(&"track"), 0,
			battle.settings.color(&"edge")))
	bar.set_meta("label", label)
	row.add_child(bar)
	return bar


func _set_meter(bar: ProgressBar, share: float, text: String) -> void:
	bar.value = share
	bar.get_meta("label").text = text


func _box(color: Color, margin: int, border := Color.TRANSPARENT, width := 1) -> StyleBoxFlat:
	var box := StyleBoxFlat.new()
	box.bg_color = color
	box.set_content_margin_all(margin)
	if border.a > 0.0:
		box.border_color = border
		box.set_border_width_all(width)
	return box


func _make_theme() -> Theme:
	var settings := battle.settings
	var text := settings.color(&"text")
	var dim := settings.color(&"dim")
	var edge := settings.color(&"edge")
	var result := Theme.new()
	result.default_font_size = scaled(15)
	var panel := Color(settings.color(&"panel"), 1.0 if settings.high_contrast else 0.94)
	result.set_stylebox("panel", "PanelContainer", _box(panel, 10, edge))
	# Windows hide what is behind them, because the map would show through their text.
	result.set_type_variation("WindowPanel", "PanelContainer")
	result.set_stylebox("panel", "WindowPanel", _box(settings.color(&"panel"), 10, edge))
	result.set_type_variation("WarningPanel", "PanelContainer")
	result.set_stylebox("panel", "WarningPanel",
			_box(settings.color(&"panel"), 10, settings.color(&"warning"), 3))
	result.set_color("font_color", "Label", text)
	result.set_color("font_outline_color", "Label", settings.color(&"space"))
	# A thick bright frame shows where the keyboard is, and a double edge what is switched on.
	var focus := _box(Color.TRANSPARENT, 0, settings.color(&"warning"), 3)
	focus.set_expand_margin_all(2)
	result.set_stylebox("normal", "Button", _box(settings.color(&"button"), 7, edge))
	result.set_stylebox("hover", "Button", _box(settings.color(&"hover"), 7, edge))
	result.set_stylebox("pressed", "Button", _box(settings.color(&"pressed"), 7, text, 3))
	result.set_stylebox("hover_pressed", "Button", _box(settings.color(&"pressed"), 7, text, 3))
	result.set_stylebox("disabled", "Button", _box(settings.color(&"panel"), 7))
	result.set_stylebox("focus", "Button", focus)
	for state: String in ["font_color", "font_hover_color", "font_pressed_color",
			"font_hover_pressed_color", "font_focus_color"]:
		result.set_color(state, "Button", text)
	result.set_color("font_disabled_color", "Button", dim)
	result.set_stylebox("panel", "PopupMenu", _box(settings.color(&"panel"), 10, edge))
	result.set_stylebox("hover", "PopupMenu", _box(settings.color(&"pressed"), 0, text, 3))
	for state: String in ["font_color", "font_hover_color"]:
		result.set_color(state, "PopupMenu", text)
	result.set_color("font_disabled_color", "PopupMenu", dim)
	result.set_stylebox("focus", "HSlider", focus)
	for field: String in ["LineEdit", "TextEdit"]:
		result.set_stylebox("normal", field, _box(settings.color(&"track"), 7, edge))
		result.set_stylebox("focus", field, focus)
		result.set_color("font_color", field, text)
		result.set_color("caret_color", field, text)
		result.set_color("selection_color", field, settings.color(&"pressed"))
	result.set_stylebox("panel", "TooltipPanel", _box(settings.color(&"panel"), 8, edge))
	result.set_color("font_color", "TooltipLabel", text)
	return result
