class_name Hud
extends Control
## Panels, orders and messages. Shows what the simulation reports and asks BattleView for orders.

const STANCES: Array[String] = ["Cautious", "Standard", "Aggressive"]
const STANCE_HELP: Array[String] = [
	"Without orders: keep away from enemies and pull back when power runs low.",
	"Without orders: hold position.",
	"Without orders: close in on the nearest enemy and keep fighting.",
]
const ORDER_NAMES: Dictionary = {none = "On its stance", course = "Following course",
		range = "Holding range", orbit = "Holding orbit", crash = "Crashing on purpose"}
const LOG_LINES := 7

var battle: BattleView

var _clock: Label
var _objective: Label
var _pause: Button
var _speeds: Array[Button] = []
var _fleet: VBoxContainer
var _cards: Dictionary = {}
var _orders: PanelContainer
var _orders_title: Label
var _shield: HSlider
var _shield_label: Label
var _stances: Array[Button] = []
var _launch: Button
var _fighters_label: Label
var _target: PanelContainer
var _target_title: Label
var _target_info: Label
var _range: HSlider
var _range_label: Label
var _board: Button
var _log: Label
var _log_lines: Array[String] = []
var _overlay: PanelContainer
var _overlay_title: Label
var _overlay_text: Label
var _overlay_buttons: HBoxContainer
var _crash_dialog: ConfirmationDialog


func _ready() -> void:
	theme = _make_theme()
	_build_top_bar()
	_build_fleet_and_log()
	_build_orders()
	_build_target()
	_build_overlay()
	_crash_dialog = ConfirmationDialog.new()
	_crash_dialog.title = "Crash on purpose?"
	_crash_dialog.ok_button_text = "Crash"
	_crash_dialog.confirmed.connect(func() -> void:
		battle.order(func(ship: int) -> String: return battle.sim.crash_into_planet(ship)))
	add_child(_crash_dialog)


## True while a window covers the battle, so the map ignores input.
func is_blocking() -> bool:
	return _overlay.visible or _crash_dialog.visible


# --- Messages ---

func show_briefing() -> void:
	_log_lines.clear()
	_log.text = ""
	_rebuild_fleet()
	_show_overlay(battle.setup.title, "%s\n\n%s" % [battle.setup.briefing,
			"Left-click selects ships. Right-click or right-drag sets a course; the end of the "
			+ "stroke sets the final facing. Right-click an enemy to engage it.\n"
			+ "Space pauses, and orders work while paused. Mouse wheel zooms, WASD or middle-drag "
			+ "pans.\n\nMost guns fire to the sides. Shields hold until the ship runs out of power, "
			+ "then collapse. Pull a worn ship back before that, and let another take the fire: "
			+ "after 20 seconds without being shot at, its power returns quickly.\n\nFighters aboard protect their own ship from swarms and boarders, "
			+ "so every one you launch leaves it weaker. L launches, R recalls."],
			[["Begin", func() -> void: battle.paused = false]])


func show_result() -> void:
	var score: float = battle.state.score
	var title := "Stalemate"
	if roundi(score) > 0:
		title = "Victory"
	elif roundi(score) < 0:
		title = "Defeat"
	var station := "still working"
	if battle.state.objective_taken:
		station = "taken"
		if battle.state.fleet_lost:
			station = "taken, but no ship is left to hold it\nEnemy fleet weakened by %d%%" \
					% roundi(100.0 * battle.state.enemy_weakness)
	var lines: Array[String] = ["Station: " + station, ""]
	for ship: Dictionary in battle.ships:
		if ship.status != "not_arrived":
			lines.append("%s%s: %s" % ["◆ " if ship.enemy else "", ship.name, ship.status])
	_show_overlay("%s: %+d" % [title, roundi(score)], "\n".join(lines), [
		["New battle", func() -> void: battle.new_battle(int(Time.get_unix_time_from_system()))],
		["Replay this one", func() -> void: battle.replay()],
	])


func show_error(message: String) -> void:
	_show_overlay("Cannot start the battle", message, [])


func log_line(line: String) -> void:
	_log_lines.append(line)
	if _log_lines.size() > LOG_LINES:
		_log_lines.pop_front()
	_log.text = "\n".join(_log_lines)


func log_event(event: Dictionary) -> void:
	var ship: String = battle.ships[event.ship].name
	var target: String = battle.ships[event.target].name
	var text := ""
	match event.kind:
		"arrived": text = "%s has arrived" % ship
		"disabled": text = "%s is disabled" % ship
		"destroyed": text = "%s is destroyed" % ship
		"departed": text = "%s has left" % ship
		"party_started": text = "%s sends its regards to %s" % [ship, target]
		"party_won": text = "%s has seized %s" % [ship, target]
		"party_lost": text = "%s lost its party on %s" % [ship, target]
		"fighters_launched":
			text = "%s launches fighters %s" % [ship, "to stand guard" if ship == target
					else "toward %s" % target]
		"engines_lost": text = "%s has ruined engines, beyond saving if its crew stops" % ship
		"shields_down": text = "%s has lost its shields" % ship
		"shields_restored": text = "%s has its shields back" % ship
		"fighters_lost": text = "A swarm from %s is gone" % ship
		_: return
	log_line("%s  %s" % [_time(battle.state.seconds), text])


# --- Every frame ---

func refresh() -> void:
	if battle.state.is_empty():
		return
	_clock.text = _time(battle.state.seconds)
	_pause.text = "Resume" if battle.paused else "Pause"
	for i in _speeds.size():
		_speeds[i].set_pressed_no_signal(battle.speed == BattleView.SPEEDS[i])
	_objective.text = "%s     Score if it ended now: %+d%s" % [
			"Station taken. Cross the boundary to leave" if battle.state.objective_taken
			else "Disable or seize the station",
			roundi(battle.state.score), _reinforcement_text()]
	for i: int in _cards:
		_refresh_card(i)
	_refresh_orders()
	_refresh_target()


func _reinforcement_text() -> String:
	for ship: Dictionary in battle.ships:
		if ship.status == "not_arrived":
			return "     Enemy reinforcements in %s" % _time(ship.arrives_at - battle.state.seconds)
	return ""


func _refresh_card(index: int) -> void:
	var ship: Dictionary = battle.ships[index]
	var card: Dictionary = _cards[index]
	card.button.set_pressed_no_signal(index in battle.selected)
	card.button.disabled = ship.status != "active"
	card.hull.value = ship.hull
	card.power.value = ship.power
	card.fighters.value = ship.fighters / maxf(1.0, ship.max_fighters)
	var status: String = ship.status.capitalize()
	if ship.status == "active":
		status = ORDER_NAMES[ship.order]
		if ship.shields_down:
			status += ", SHIELDS DOWN"
		elif ship.under_fire:
			status += ", under fire"
		elif ship.power < 0.99:
			status += ", recharging fast"
	card.status.text = status


func _refresh_orders() -> void:
	_orders.visible = not battle.selected.is_empty()
	if not _orders.visible:
		return
	var ship: Dictionary = battle.ships[battle.selected[0]]
	_orders_title.text = ship.name if battle.selected.size() == 1 \
			else "%d ships" % battle.selected.size()
	_shield.set_value_no_signal(ship.shield_share)
	_shield_label.text = "Guns %d%%  /  Shields %d%%" % [
			roundi(100.0 - 100.0 * ship.shield_share), roundi(100.0 * ship.shield_share)]
	for i in _stances.size():
		_stances[i].set_pressed_no_signal(ship.stance == i)
	_refresh_fighters()


func _refresh_fighters() -> void:
	var aboard := 0.0
	var rearming := 0.0
	for ship in battle.selected:
		aboard += battle.ships[ship].fighters
		rearming = maxf(rearming, battle.ships[ship].rearm_seconds)
	_fighters_label.text = "Send %d%% of %d aboard%s" % [roundi(100.0 * battle.launch_share),
			roundi(aboard), "" if rearming <= 0.0 else ", rearming %ds" % ceili(rearming)]
	_launch.text = "Launch to stand guard" if battle.focus < 0 \
			else "Launch at %s" % battle.ships[battle.focus].name


func _refresh_target() -> void:
	_target.visible = battle.focus >= 0
	if not _target.visible:
		return
	var ship: Dictionary = battle.ships[battle.focus]
	_target_title.text = "◆ " + ship.name
	_target_info.text = "%s\n%s    Hull %d%%    Power %d%%\nFighters aboard %d" % [ship["class"].capitalize(),
			ship.status.capitalize() + (", engines ruined" if ship.engines_lost else "")
			+ (", shields down" if ship.shields_down and ship.status == "active" else ""),
			roundi(100.0 * ship.hull), roundi(100.0 * ship.power),
			roundi(ship.fighters)]
	_range_label.text = "Range %d" % roundi(battle.engage_range)
	var boarder := _best_boarder()
	if boarder < 0:
		_board.disabled = true
		_board.text = "Select a ship to board with"
		return
	var refusal := battle.sim.check_boarding(boarder, battle.focus)
	_board.disabled = refusal != ""
	_board.text = refusal if refusal != "" else "Send boarding party (%d%% odds)" % roundi(
			100.0 * battle.sim.boarding_odds(battle.focus))


## The selected ship that can board now, or else any selected ship, to explain why not.
func _best_boarder() -> int:
	for ship in battle.selected:
		if battle.sim.check_boarding(ship, battle.focus) == "":
			return ship
	return -1 if battle.selected.is_empty() else battle.selected[0]


func _time(seconds: float) -> String:
	return "%d:%02d" % [int(seconds) / 60, int(seconds) % 60]


# --- Building the panels ---

func _build_top_bar() -> void:
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 10)
	var panel := _panel(row)
	panel.set_anchors_and_offsets_preset(Control.PRESET_CENTER_TOP, Control.PRESET_MODE_MINSIZE, 12)
	panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_clock = _add_label(row, 20)
	_clock.custom_minimum_size.x = 64
	_pause = _button("Pause", func() -> void: battle.toggle_pause(), "Space")
	_pause.custom_minimum_size.x = 84
	row.add_child(_pause)
	for value in BattleView.SPEEDS:
		var button := _button("%dx" % int(value), func() -> void: battle.speed = value)
		button.toggle_mode = true
		_speeds.append(button)
		row.add_child(button)
	_objective = _add_label(row, 14)


func _build_fleet_and_log() -> void:
	_fleet = VBoxContainer.new()
	_fleet.set_anchors_and_offsets_preset(Control.PRESET_TOP_LEFT, Control.PRESET_MODE_MINSIZE, 12)
	_fleet.add_theme_constant_override("separation", 8)
	add_child(_fleet)
	_log = Label.new()
	_log.add_theme_font_size_override("font_size", 14)
	# Wraps before reaching the order panel in the middle.
	_log.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_log.custom_minimum_size.x = 440
	_log.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_LEFT, Control.PRESET_MODE_MINSIZE, 14)
	_log.grow_vertical = Control.GROW_DIRECTION_BEGIN
	add_child(_log)


func _rebuild_fleet() -> void:
	for child in _fleet.get_children():
		child.queue_free()
	_cards.clear()
	for i: int in battle.ships.size():
		var ship: Dictionary = battle.ships[i]
		if ship.enemy:
			continue
		var box := VBoxContainer.new()
		var button := _button("%d  %s" % [_cards.size() + 1, ship.name], func() -> void:
			battle.select([i], Input.is_key_pressed(KEY_SHIFT)))
		button.toggle_mode = true
		button.alignment = HORIZONTAL_ALIGNMENT_LEFT
		box.add_child(button)
		var hull := _meter(box, "Hull", BattleMap.PLAYER)
		var power := _meter(box, "Power", BattleMap.TEXT)
		var fighters := _meter(box, "Fighters", BattleMap.WARNING)
		var status := _add_label(box, 12)
		status.add_theme_color_override("font_color", BattleMap.DIM)
		var panel := _panel(box, _fleet)
		panel.custom_minimum_size.x = 250
		_cards[i] = {button = button, hull = hull, power = power, fighters = fighters, status = status}


func _build_orders() -> void:
	var box := VBoxContainer.new()
	_orders = _panel(box)
	_orders.set_anchors_and_offsets_preset(Control.PRESET_CENTER_BOTTOM, Control.PRESET_MODE_MINSIZE, 12)
	_orders.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_orders.grow_vertical = Control.GROW_DIRECTION_BEGIN
	_orders_title = _add_label(box, 16)

	var moves := HBoxContainer.new()
	box.add_child(moves)
	moves.add_child(_button("Hold orbit", func() -> void: battle.order_orbit(),
			"O: circle at the current height. Needs almost no thrust, so guns stay accurate."))
	moves.add_child(_button("Face guns", func() -> void:
		battle.order(func(ship: int) -> String: return battle.sim.set_facing(ship, null)),
			"G: let the crew turn to bring guns to bear. F faces the cursor instead."))
	moves.add_child(_button("Clear orders", func() -> void:
		battle.order(func(ship: int) -> String: return battle.sim.clear_order(ship)),
			"X: act on stance."))
	moves.add_child(_button("Leave battle", func() -> void: battle.leave(),
			"Head straight out across the boundary."))
	moves.add_child(_button("Crash...", _ask_crash, "Fly into the nearest planet or moon."))

	var settings := HBoxContainer.new()
	settings.add_theme_constant_override("separation", 10)
	box.add_child(settings)
	_shield = HSlider.new()
	_shield.max_value = 1.0
	_shield.step = 0.05
	_shield.custom_minimum_size = Vector2(150, 24)
	_shield.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	_shield.focus_mode = Control.FOCUS_NONE
	_shield.value_changed.connect(func(value: float) -> void:
		battle.order(func(ship: int) -> String: return battle.sim.set_shield_share(ship, value)))
	settings.add_child(_shield)
	_shield_label = _add_label(settings, 13)
	_shield_label.custom_minimum_size.x = 170
	for i in STANCES.size():
		var button := _button(STANCES[i], func() -> void:
			battle.order(func(ship: int) -> String: return battle.sim.set_stance(ship, i)),
				STANCE_HELP[i])
		button.toggle_mode = true
		_stances.append(button)
		settings.add_child(button)


	var hangar := HBoxContainer.new()
	hangar.add_theme_constant_override("separation", 10)
	box.add_child(hangar)
	var share := HSlider.new()
	share.min_value = 0.25
	share.max_value = 1.0
	share.step = 0.25
	share.value = 0.5
	share.custom_minimum_size = Vector2(150, 24)
	share.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	share.focus_mode = Control.FOCUS_NONE
	share.value_changed.connect(func(value: float) -> void: battle.launch_share = value)
	hangar.add_child(share)
	_fighters_label = _add_label(hangar, 13)
	_fighters_label.custom_minimum_size.x = 170
	_launch = _button("", func() -> void: battle.launch(battle.focus),
			"L: attack the enemy shown at the top right, or guard this ship if there is none.")
	hangar.add_child(_launch)
	hangar.add_child(_button("Recall", func() -> void:
		battle.order(func(ship: int) -> String: return battle.sim.recall_fighters(ship)),
			"R: bring fighters home. They must rearm before launching again."))


func _build_target() -> void:
	var box := VBoxContainer.new()
	_target = _panel(box)
	_target.custom_minimum_size.x = 270
	_target.set_anchors_and_offsets_preset(Control.PRESET_TOP_RIGHT, Control.PRESET_MODE_MINSIZE, 12)
	_target.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	_target_title = _add_label(box, 16)
	_target_info = _add_label(box, 13)
	var row := HBoxContainer.new()
	box.add_child(row)
	_range = HSlider.new()
	_range.min_value = 5
	_range.max_value = 110
	_range.value = 50
	_range.custom_minimum_size = Vector2(150, 24)
	_range.focus_mode = Control.FOCUS_NONE
	_range.value_changed.connect(func(value: float) -> void: battle.engage_range = value)
	row.add_child(_range)
	_range_label = _add_label(row, 13)
	box.add_child(_button("Engage at this range", func() -> void: battle.engage(battle.focus),
			"Hold this distance and fire on this ship. Also finishes off a disabled ship."))
	box.add_child(_button("Close in to board", func() -> void:
		var target := battle.focus
		battle.order(func(ship: int) -> String:
			battle.sim.set_target(ship, -1)
			return battle.sim.hold_range(ship, target, battle.setup.boarding_range / 2.0)),
			"Come alongside and match speed, without finishing off a disabled ship."))
	_board = _button("", func() -> void:
		var boarder := _best_boarder()
		var refusal := battle.sim.send_boarding_party(boarder, battle.focus)
		if refusal != "":
			log_line(refusal))
	box.add_child(_board)


func _build_overlay() -> void:
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 14)
	_overlay = _panel(box)
	_overlay.custom_minimum_size.x = 620
	_overlay.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	_overlay.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_overlay.grow_vertical = Control.GROW_DIRECTION_BOTH
	_overlay_title = _add_label(box, 26)
	_overlay_text = _add_label(box, 15)
	_overlay_text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_overlay_text.custom_minimum_size.x = 590
	_overlay_buttons = HBoxContainer.new()
	box.add_child(_overlay_buttons)
	_overlay.hide()


func _show_overlay(title: String, text: String, buttons: Array) -> void:
	_overlay_title.text = title
	_overlay_text.text = text
	for child in _overlay_buttons.get_children():
		child.queue_free()
	for entry: Array in buttons:
		var action: Callable = entry[1]
		_overlay_buttons.add_child(_button(entry[0], func() -> void:
			_overlay.hide()
			action.call()))
	_overlay.show()


func _ask_crash() -> void:
	battle.paused = true
	var names: Array[String] = []
	for ship in battle.selected:
		names.append(battle.ships[ship].name)
	_crash_dialog.dialog_text = "%s will be destroyed with everyone aboard." % " and ".join(names)
	_crash_dialog.popup_centered()


func _panel(content: Control, parent: Control = self) -> PanelContainer:
	var panel := PanelContainer.new()
	panel.add_child(content)
	parent.add_child(panel)
	return panel


func _add_label(parent: Control, size: int) -> Label:
	var label := Label.new()
	label.add_theme_font_size_override("font_size", size)
	parent.add_child(label)
	return label


func _button(text: String, action: Callable, help := "") -> Button:
	var button := Button.new()
	button.text = text
	button.tooltip_text = help
	# Otherwise the space bar would press the last button used instead of pausing.
	button.focus_mode = Control.FOCUS_NONE
	button.pressed.connect(action)
	return button


func _meter(parent: Control, title: String, color: Color) -> ProgressBar:
	var row := HBoxContainer.new()
	parent.add_child(row)
	var label := _add_label(row, 12)
	label.text = title
	label.custom_minimum_size.x = 56
	var bar := ProgressBar.new()
	bar.max_value = 1.0
	bar.step = 0.001
	bar.show_percentage = false
	bar.custom_minimum_size = Vector2(0, 8)
	bar.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	bar.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	bar.add_theme_stylebox_override("fill", _box(color, 0))
	bar.add_theme_stylebox_override("background", _box(BattleMap.METAL, 0))
	row.add_child(bar)
	return bar


func _box(color: Color, margin: int, border := Color.TRANSPARENT) -> StyleBoxFlat:
	var box := StyleBoxFlat.new()
	box.bg_color = color
	box.set_content_margin_all(margin)
	if border.a > 0.0:
		box.border_color = border
		box.set_border_width_all(1)
	return box


func _make_theme() -> Theme:
	var result := Theme.new()
	result.set_stylebox("panel", "PanelContainer", _box(Color("1e2427", 0.94), 10, Color("3a4246")))
	result.set_color("font_color", "Label", BattleMap.TEXT)
	result.set_stylebox("normal", "Button", _box(Color("2b3236"), 7))
	result.set_stylebox("hover", "Button", _box(Color("39424a"), 7))
	result.set_stylebox("pressed", "Button", _box(Color("6d4542"), 7))
	result.set_stylebox("hover_pressed", "Button", _box(Color("7d504c"), 7))
	result.set_stylebox("disabled", "Button", _box(Color("22282b"), 7))
	result.set_color("font_color", "Button", BattleMap.TEXT)
	result.set_color("font_disabled_color", "Button", BattleMap.DIM)
	return result
