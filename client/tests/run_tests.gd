extends SceneTree
## Tests the interface by playing it with simulated mouse and keyboard input. Runs without a window:
## godot --headless --path client --script res://tests/run_tests.gd
## CTest runs this too. The exit code is 1 if anything failed.

const WATCHDOG_SECONDS := 45.0
const CRUISER := 0
const FRIGATE := 1
const STATION := 3
const ENEMY_FRIGATE := 5

var battle: BattleView
var failures := 0
var checks := 0


func _initialize() -> void:
	create_timer(WATCHDOG_SECONDS).timeout.connect(func() -> void:
		print("FAIL: tests did not finish in time")
		quit(1))
	root.size = Vector2i(1600, 900)
	battle = (load("res://battle.tscn") as PackedScene).instantiate()
	root.add_child(battle)
	await process_frame

	for test: Callable in [test_briefing_and_pause, test_selection, test_drawn_course,
			test_course_near_boundary, test_drawing_is_cancelled, test_engage, test_fighters,
			test_ship_settings, test_boarding, test_crash_needs_confirmation, test_predictions,
			test_leave_and_result, test_costly_result, test_replay_repeats_exactly, test_invalid_ships,
			test_missing_data]:
		print(test.get_method())
		start_battle()
		await test.call()
	print("%d checks, %d failed" % [checks, failures])
	quit(1 if failures > 0 else 0)


# --- Helpers ---

func check(passed: bool, what: String) -> void:
	checks += 1
	if not passed:
		failures += 1
		print("  FAIL: ", what)


## A paused battle with the briefing dismissed.
func start_battle(battle_seed := 5) -> void:
	battle.new_battle(battle_seed)
	press_overlay_button("Begin")
	battle.paused = true


func press_overlay_button(text: String) -> void:
	for button: Button in battle.hud._overlay_buttons.get_children():
		if button.text == text and not button.is_queued_for_deletion():
			button.pressed.emit()
			return
	check(false, "overlay has a button called " + text)


## Runs the battle through the same code as normal play, without waiting for real time.
func run_battle(seconds: float) -> void:
	var end: float = battle.state.seconds + seconds
	battle.paused = false
	while battle.state.seconds < end and not battle.state.finished:
		battle._process(1.0)
	battle.paused = true


func mouse(button: MouseButton, at: Vector2, pressed: bool, shift := false) -> void:
	var event := InputEventMouseButton.new()
	event.button_index = button
	event.position = at
	event.global_position = at
	event.pressed = pressed
	event.shift_pressed = shift
	root.push_input(event, true)


func click(button: MouseButton, at: Vector2, shift := false) -> void:
	mouse(button, at, true, shift)
	mouse(button, at, false, shift)


func drag(from: Vector2, to: Vector2, release := true) -> void:
	mouse(MOUSE_BUTTON_RIGHT, from, true)
	for i in range(1, 11):
		var event := InputEventMouseMotion.new()
		event.position = from.lerp(to, i / 10.0)
		event.global_position = event.position
		event.button_mask = MOUSE_BUTTON_MASK_RIGHT
		root.push_input(event, true)
	if release:
		mouse(MOUSE_BUTTON_RIGHT, to, false)


func press_key(key: Key) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = key
	event.keycode = key
	event.pressed = true
	root.push_input(event, true)


func on_screen(ship: int) -> Vector2:
	return battle.map.to_screen(battle.ships[ship].position)


## Copies the data folder and changes some values, given as {file: {old text: new text}}.
func changed_data(changes: Dictionary) -> String:
	var target := OS.get_user_data_dir().path_join("test_data")
	DirAccess.make_dir_recursive_absolute(target.path_join("scenarios"))
	for file: String in ["rules.json", "weapons.json", "ship_classes.json",
			"scenarios/supply_station.json"]:
		var text := FileAccess.get_file_as_string(battle.data_dir.path_join(file))
		for old: String in changes.get(file, {}):
			check(old in text, "%s contains %s" % [file, old])
			text = text.replace(old, changes[file][old])
		FileAccess.open(target.path_join(file), FileAccess.WRITE).store_string(text)
	return target


# --- Tests ---

func test_briefing_and_pause() -> void:
	battle.new_battle(1)
	check(battle.hud.is_blocking(), "the briefing covers a new battle")
	press_key(KEY_SPACE)
	check(battle.paused, "space does not start the battle behind the briefing")
	press_overlay_button("Begin")
	check(not battle.paused, "Begin starts the battle")
	press_key(KEY_SPACE)
	check(battle.paused, "space pauses")
	battle._process(1.0)
	check(battle.state.seconds == 0.0, "time stands still while paused")
	press_key(KEY_SPACE)
	check(not battle.paused, "space resumes")


func test_selection() -> void:
	click(MOUSE_BUTTON_LEFT, on_screen(FRIGATE))
	check(battle.selected == [FRIGATE], "clicking selects one ship")
	click(MOUSE_BUTTON_LEFT, on_screen(CRUISER), true)
	check(battle.selected == [FRIGATE, CRUISER], "shift-clicking adds a ship")
	press_key(KEY_1)
	check(battle.selected == [CRUISER], "number keys select")
	press_key(KEY_QUOTELEFT)
	check(battle.selected.size() == 3, "the key left of 1 selects the fleet")
	click(MOUSE_BUTTON_LEFT, on_screen(ENEMY_FRIGATE))
	check(battle.focus == ENEMY_FRIGATE and battle.selected.size() == 3,
			"clicking an enemy shows it and keeps the selection")
	battle.hud.refresh()
	check(battle.hud._target.visible, "the target panel appears")


func test_drawn_course() -> void:
	battle.select([CRUISER])
	drag(battle.map.to_screen(Vector2(-150, 0)), battle.map.to_screen(Vector2(-100, 50)))
	check(battle.ships[CRUISER].order == "course", "dragging gives a course while paused")
	check(battle.drawn_path.is_empty(), "the drawn line disappears")
	run_battle(400)
	check(battle.ships[CRUISER].position.distance_to(Vector2(-100, 50)) < 8.0,
			"the ship reaches the end of the line")
	check(battle.ships[CRUISER].fixed_facing, "the stroke sets the final facing")


func test_course_near_boundary() -> void:
	battle.select(battle._player_ships())
	var edge: Vector2 = battle.setup.outline[90]  # Straight left of the planet.
	var goal := edge * 0.9
	check(battle.sim.is_inside(goal), "the goal is inside the boundary")
	click(MOUSE_BUTTON_RIGHT, battle.map.to_screen(goal))
	run_battle(120)
	for ship in battle._player_ships():
		check(battle.ships[ship].status == "active", "%s stays" % battle.ships[ship].name)


func test_drawing_is_cancelled() -> void:
	battle.select([CRUISER])
	drag(battle.map.to_screen(Vector2(-150, 0)), battle.map.to_screen(Vector2(-100, 50)), false)
	check(battle.drawn_path.size() > 1, "a line is being drawn")
	start_battle()
	check(battle.drawn_path.is_empty(), "a new battle clears the line")
	mouse(MOUSE_BUTTON_RIGHT, Vector2(800, 400), false)
	check(battle.ships[CRUISER].order == "none", "a late release gives no order")


func test_engage() -> void:
	battle.select([CRUISER, FRIGATE])
	click(MOUSE_BUTTON_RIGHT, on_screen(ENEMY_FRIGATE))
	for ship: int in [CRUISER, FRIGATE]:
		check(battle.ships[ship].order == "range", "right-clicking an enemy engages it")
		check(battle.ships[ship].target == ENEMY_FRIGATE, "guns get the target")
	press_key(KEY_O)
	check(battle.ships[CRUISER].order == "orbit", "O holds an orbit")
	press_key(KEY_X)
	check(battle.ships[CRUISER].order == "none", "X clears orders")


func test_fighters() -> void:
	battle.select([CRUISER])
	battle.focus = -1
	battle.launch_share = 0.25
	press_key(KEY_L)
	check(battle.state.swarms.size() == 1, "L launches a swarm")
	check(battle.ships[CRUISER].fighters == 36.0, "a quarter of the fighters left")
	run_battle(5)
	check("launches fighters to stand guard" in battle.hud._log.text, "the launch is reported")
	press_key(KEY_R)
	check(battle.state.swarms[0].returning, "R recalls the swarm")
	run_battle(30)
	check(battle.state.swarms.is_empty() and battle.ships[CRUISER].fighters == 48.0,
			"the fighters land again")
	press_key(KEY_L)
	check("rearming" in battle.hud._log.text, "refused orders are explained")


func test_ship_settings() -> void:
	battle.select([CRUISER])
	battle.hud._shield.value = 0.8
	check(is_equal_approx(battle.ships[CRUISER].shield_share, 0.8), "the slider splits power")
	battle.hud._stances[2].pressed.emit()
	check(battle.ships[CRUISER].stance == 2, "stance buttons work")
	battle.select([FRIGATE])
	battle.hud.refresh()
	check(battle.hud._shield.value == 0.5, "panels show the newly selected ship")
	check(is_equal_approx(battle.ships[CRUISER].shield_share, 0.8),
			"selecting another ship changes nothing")


func test_boarding() -> void:
	var original := battle.data_dir
	battle.data_dir = changed_data({"rules.json": {
			'"range": 10,': '"range": 900,', '"leash": 18': '"leash": 900',
			'"max_relative_speed": 0.25': '"max_relative_speed": 9',
			'"max_target_power": 0.25': '"max_target_power": 1', '"base_odds": 0.4': '"base_odds": 1',
			'"max_odds": 0.95': '"max_odds": 1', '"boarding_defense": 0.15': '"boarding_defense": 0'}})
	start_battle()
	battle.data_dir = original
	battle.select([CRUISER])
	battle.focus = ENEMY_FRIGATE
	battle.hud.refresh()
	check("100% odds" in battle.hud._board.text, "the odds are shown before sending")
	battle.hud._board.pressed.emit()
	run_battle(3)
	# The enemy may board too, so look for this ship's own party.
	check(battle.state.parties.any(func(party: Dictionary) -> bool: return party.ship == CRUISER),
			"a party is aboard")
	check("sends its regards" in battle.hud._log.text, "the boarding is reported")
	run_battle(62)
	check(battle.ships[ENEMY_FRIGATE].status == "seized", "the ship is seized")


func test_crash_needs_confirmation() -> void:
	battle.select([CRUISER])
	battle.hud._ask_crash()
	check(battle.ships[CRUISER].order != "crash", "asking changes nothing")
	check(battle.hud.is_blocking(), "the question blocks other input")
	battle.hud._crash_dialog.hide()
	battle.hud._crash_dialog.confirmed.emit()
	check(battle.ships[CRUISER].order == "crash", "confirming gives the order")


func test_predictions() -> void:
	battle.select([CRUISER])
	drag(battle.map.to_screen(Vector2(-150, 0)), battle.map.to_screen(Vector2(-60, 60)))
	var predicted: Vector2 = battle.paths[CRUISER][24]  # Two minutes ahead.
	run_battle(120)
	check(battle.ships[CRUISER].position.distance_to(predicted) < 3.0,
			"the ship follows the path that was shown")


func test_leave_and_result() -> void:
	battle.select(battle._player_ships())
	battle.launch_share = 1.0
	battle.launch(-1)
	run_battle(2)
	battle.leave()
	for swarm: Dictionary in battle.state.swarms:
		check(swarm.enemy or swarm.returning, "leaving recalls fighters")
	run_battle(600)
	check(battle.state.finished, "the battle ends once every ship has left")
	check(battle.state.score == -50.0, "leaving at once scores -50")
	check(battle.hud._overlay_title.text == "Defeat: -50", "the result is shown")
	check(battle.hud.is_blocking(), "the result blocks orders")


func test_costly_result() -> void:
	battle.state.objective_taken = true
	battle.state.fleet_lost = true
	battle.state.enemy_weakness = 0.4
	battle.hud.show_result()
	check("no ship is left to hold it" in battle.hud._overlay_text.text
			and "weakened by 40%" in battle.hud._overlay_text.text, "the result explains a costly station")
	battle.focus = ENEMY_FRIGATE
	battle.ships[ENEMY_FRIGATE].engines_lost = true
	battle.hud.refresh()
	battle.ships[ENEMY_FRIGATE].shields_down = true
	battle.ships[CRUISER].shields_down = true
	battle.hud.refresh()
	check("shields down" in battle.hud._target_info.text
			and "SHIELDS DOWN" in battle.hud._cards[CRUISER].status.text, "collapsed shields are shown")
	check("engines ruined" in battle.hud._target_info.text, "the target panel shows ruined engines")


func test_replay_repeats_exactly() -> void:
	var results: Array = []
	for i in 2:
		start_battle(77)
		battle.select(battle._player_ships())
		battle.engage(ENEMY_FRIGATE)
		run_battle(400)
		results.append([battle.ships, battle.state])
	check(results[0] == results[1], "the same seed and orders give the same battle")
	battle.hud.show_result()
	press_overlay_button("Replay this one")
	check(battle.state.seconds == 0.0 and battle._seed == 77, "replay restarts the same battle")


func test_invalid_ships() -> void:
	for ship: int in [-1, 99]:
		for refusal: String in [battle.sim.clear_order(ship), battle.sim.hold_orbit(ship),
				battle.sim.leave(ship), battle.sim.launch_fighters(ship, 0, 0.5),
				battle.sim.launch_fighters(0, ship, 0.5), battle.sim.hold_range(0, ship, 5.0),
				battle.sim.check_boarding(0, ship)]:
			check(refusal != "", "ship %d is refused" % ship)
	check(battle.sim.set_stance(CRUISER, 7) != "", "unknown stances are refused")


func test_missing_data() -> void:
	var sim := BattleSim.new()
	check("cannot open" in sim.start("/nowhere", "supply_station", 1), "missing data is explained")
	check("cannot open" in sim.start(battle.data_dir, "nothing", 1), "so is a missing scenario")
