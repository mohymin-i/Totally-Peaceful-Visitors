extends SceneTree
## Tests the interface by playing it with simulated mouse and keyboard input. Runs without a window:
## godot --headless --path client --script res://tests/run_tests.gd
## Add `-- 1/3` for the first of three parts, or `-- menu` for tests with that in their name.
## CTest runs this too. The exit code is 1 if anything failed.

const WATCHDOG_SECONDS := 45.0
const CRUISER := 0
const FRIGATE := 1
const STATION := 3
const ENEMY_FRIGATE := 5

## Parts may run at the same time, so each has files of its own.
var settings_path := "user://test_settings_%d.cfg" % OS.get_process_id()
var battle: BattleView
var failures := 0
var checks := 0


func _initialize() -> void:
	create_timer(WATCHDOG_SECONDS).timeout.connect(func() -> void:
		print("FAIL: tests did not finish in time")
		quit(1))
	battle = (load("res://battle.tscn") as PackedScene).instantiate()
	battle.settings.path = settings_path
	DirAccess.remove_absolute(ProjectSettings.globalize_path(settings_path))
	root.add_child(battle)
	await process_frame
	battle.campaign.save_dir = "user://test_campaign_%d" % OS.get_process_id()
	battle.survival.save_dir = "user://test_survival_%d" % OS.get_process_id()
	battle.creator.save_dir = "user://test_levels_%d" % OS.get_process_id()
	# Without a window, Godot starts with a tiny square one and undoes any earlier change.
	root.size = Vector2i(1600, 900)
	await process_frame
	check(battle.hud.get_viewport_rect().size == Vector2(1600, 900), "tests use a normal window")
	check(battle.setup.is_empty() and battle.hud._overlay_title.text == "Totally Peaceful Visitors",
			"the game opens on the menu")

	var tests: Array[Callable] = [test_briefing_and_pause, test_selection, test_drawn_course,
			test_strokes_begin_at_the_ship, test_course_near_boundary, test_drawing_is_cancelled, test_engage, test_fighters,
			test_ship_settings, test_boarding, test_attacks_spare_the_disabled,
			test_finishing_off, test_demolition, test_crash_needs_confirmation, test_predictions,
			test_leave_and_result, test_costly_result, test_pull_back, test_warnings, test_warnings_fit,
			test_losses_are_explained, test_lost_battle_teaches, test_replay_repeats_exactly,
			test_invalid_ships,
			test_missing_data, test_every_battle, test_hold_progress,
			test_colors_are_distinct, test_contrast, test_text_sizes_fit, test_bindings_are_complete,
			test_rebinding, test_settings_survive, test_damaged_settings, test_playing_by_keyboard,
			test_keyboard_focus, test_controls_have_names, test_report, test_calm_effects,
			test_slow_speed_and_event_pause, test_click_adds, test_difficulties,
			test_steady_fire, test_numbers_and_hints, test_map_shapes, test_labels, test_card_numbers, test_messages,
			test_mouse_only, test_help, test_new_actions_keep_bindings,
			test_large_text_leaves_room, test_menu, test_short_briefing, test_challenge_list, test_tutorial, test_tutorial_can_be_skipped,
			test_tutorial_recovers, test_tutorial_fits, test_tutorial_frames_go_away,
			test_wheel_changes_no_orders, test_station_orders, test_empty_orders_are_explained,
			test_waypoints_survive_help, test_messages_lead_back, test_view_stays_near,
			test_broken_battle, test_smaller_battle_next, test_status_texts, test_objective_is_announced,
			test_ending_a_decided_battle, test_ship_designs,
			test_target_panel_fits, test_target_buttons_stay, test_target_buttons_with_large_text,
			test_steady_layout, test_labels_avoid_panels,
			test_small_words, test_condition, test_people, test_arm_crew, test_condition_keeps_cards_in_place, test_repairs, test_failures_are_reported,
			test_surrender, test_quarter, test_mutiny, test_surrender_while_paused_ends_battle,
			test_campaign_by_keyboard, test_campaign_opening, test_campaign_battle, test_campaign_far_battle, test_campaign_defeat,
			test_campaign_hopeless, test_campaign_go_back, test_campaign_legend,
			test_campaign_saves, test_campaign_relaxed_saves, test_campaign_damaged_save,
			test_campaign_orders, test_campaign_text_fits, test_campaign_controls_have_names,
			test_campaign_one_button, test_campaign_shows_only_what_is_known, test_campaign_news_text,
			test_survival_by_keyboard, test_survival_wave, test_survival_can_restart_a_wave,
			test_survival_orders, test_survival_ends, test_survival_saves, test_survival_words,
			test_survival_text_fits, test_endless_from_the_menu, test_endless_groups,
			test_endless_ends, test_endless_keeps_the_run, test_endless_text_fits,
			test_creator_first_level, test_creator_by_mouse,
			test_creator_by_keyboard, test_creator_one_button, test_creator_fields,
			test_creator_typing_stays_with_its_ship, test_creator_objectives, test_creator_undo,
			test_creator_explains_problems, test_creator_copies_challenges, test_creator_list,
			test_creator_damaged_files, test_creator_trials, test_creator_orbits,
			test_creator_text_fits]
	var wanted := "" if OS.get_cmdline_user_args().is_empty() else OS.get_cmdline_user_args()[0]
	for i in tests.size():
		var test := tests[i]
		if "/" in wanted:
			if i % int(wanted.get_slice("/", 1)) != int(wanted.get_slice("/", 0)) - 1:
				continue
		elif wanted not in test.get_method():
			continue
		print(test.get_method())
		var started := Time.get_ticks_msec()
		battle.campaign.close()
		battle.survival.close()
		battle.creator.close()
		remove_saves()
		battle.settings.more_orders = false
		battle.settings.more_view = false
		start_battle()
		await settle()  # The test before may have left large text, whose panels cover more of the map.
		await test.call()
		print("  %d ms" % (Time.get_ticks_msec() - started))
	remove_files()
	check(checks > 10, "some tests were chosen")
	print("%d checks, %d failed" % [checks, failures])
	quit(1 if failures > 0 else 0)


# --- Helpers ---

func remove_saves() -> void:
	for place: String in [battle.campaign.save_dir, battle.survival.save_dir, battle.creator.save_dir]:
		var folder := ProjectSettings.globalize_path(place)
		if DirAccess.dir_exists_absolute(folder):
			for file in DirAccess.get_files_at(folder):
				DirAccess.remove_absolute(folder.path_join(file))
			DirAccess.remove_absolute(folder)


func remove_files() -> void:
	battle.campaign.close()
	remove_saves()
	DirAccess.remove_absolute(ProjectSettings.globalize_path(settings_path))
	var data := OS.get_user_data_dir().path_join("test_data_%d" % OS.get_process_id())
	for folder: String in [data.path_join("scenarios"), data]:
		if DirAccess.dir_exists_absolute(folder):
			for file in DirAccess.get_files_at(folder):
				DirAccess.remove_absolute(folder.path_join(file))
			DirAccess.remove_absolute(folder)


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
	var window := battle.hud.window_content.find_children("*", "Button", true, false)
	for button: Button in battle.hud._overlay_buttons.get_children() + window:
		if text in [button.text, button.accessibility_name] and not button.is_queued_for_deletion() \
				and not button.disabled:
			button.pressed.emit()
			return
	check(false, "overlay has a button called " + text)


## Runs the battle through the same code as normal play, without waiting for real time.
func run_battle(seconds: float) -> void:
	var end: float = battle.state.seconds + seconds
	while battle.state.seconds < end and not battle.state.finished:
		battle.paused = false  # Events may pause it again, and then time would stand still.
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


func drag(from: Vector2, to: Vector2, release := true, button := MOUSE_BUTTON_RIGHT) -> void:
	mouse(button, from, true)
	for i in range(1, 11):
		var event := InputEventMouseMotion.new()
		event.position = from.lerp(to, i / 10.0)
		event.global_position = event.position
		event.button_mask = 1 << (button - 1)
		root.push_input(event, true)
	if release:
		mouse(button, to, false)


## Types into whatever has the keyboard, in place of what was there.
func type_text(text: String) -> void:
	root.gui_get_focus_owner().select_all()
	for letter in text:
		var event := InputEventKey.new()
		event.unicode = letter.unicode_at(0)
		event.pressed = true
		root.push_input(event, true)


func press_key(key: Key) -> void:
	for pressed: bool in [true, false]:
		var event := InputEventKey.new()
		event.physical_keycode = key
		event.keycode = key
		event.pressed = pressed
		root.push_input(event, true)


func on_screen(ship: int) -> Vector2:
	return battle.map.to_screen(battle.ships[ship].position)


## Copies the data folder and changes some values, given as {file: {old text: new text}}.
func changed_data(changes: Dictionary) -> String:
	var target := OS.get_user_data_dir().path_join("test_data_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(target.path_join("scenarios"))
	for file: String in ["rules.json", "weapons.json", "ship_classes.json", "difficulties.json",
			"scenarios/supply_station.json"]:
		var text := FileAccess.get_file_as_string(battle.data_dir.path_join(file))
		for old: String in changes.get(file, {}):
			check(old in text, "%s contains %s" % [file, old])
			text = text.replace(old, changes[file][old])
		FileAccess.open(target.path_join(file), FileAccess.WRITE).store_string(text)
	return target


func messages() -> String:
	return "\n".join(battle.hud._log_lines)


func press_button(text: String) -> void:
	for button: Button in battle.hud._panels.find_children("*", "Button", true, false):
		if button.text == text and button.is_visible_in_tree() and not button.disabled:
			button.pressed.emit()
			return
	check(false, "there is a button called " + text)


## Opens the orders and view buttons that start out hidden. Every test starts without them.
func show_everything() -> void:
	battle.settings.more_orders = true
	battle.settings.more_view = true
	battle.hud.refresh()
	await process_frame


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


func test_strokes_begin_at_the_ship() -> void:
	var stroke := PackedVector2Array([Vector2(-10, 0), Vector2(5, 2), Vector2(30, 5), Vector2(60, 5)])
	check(BattleView.ahead_of(Vector2.ZERO, stroke) == stroke.slice(2),
			"points behind and beside the ship are left out")
	check(BattleView.ahead_of(Vector2(-100, 0), stroke) == stroke, "a stroke far away is flown whole")
	check(BattleView.ahead_of(Vector2(60, 5), PackedVector2Array([Vector2(60, 5)])).size() == 1,
			"something is always left")
	# The whole fleet, with a stroke that begins behind it and ends with a slip of the hand.
	battle.select(battle._player_ships())
	var center := Vector2.ZERO
	for ship in battle.selected:
		center += battle.ships[ship].position / battle.selected.size()
	var from := battle.map.to_screen(center) - Vector2(25, 0)
	var to := from + Vector2(200, 0)
	drag(from, to, false)
	mouse(MOUSE_BUTTON_RIGHT, to - Vector2(30, 0), false)
	for ship in battle.selected:
		var lowest: float = battle.ships[ship].position.x
		for point: Vector2 in battle.paths[ship]:
			lowest = minf(lowest, point.x)
		check(lowest > battle.ships[ship].position.x - 1.0, "nobody flies back to where it began")
	run_battle(300)
	check(absf(battle.ships[CRUISER].heading) < 0.1, "and the slip does not turn the ships around")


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
	check("launches fighters to stand guard" in messages(), "the launch is reported")
	press_key(KEY_R)
	check(battle.state.swarms[0].returning, "R recalls the swarm")
	run_battle(30)
	check(battle.state.swarms.is_empty() and battle.ships[CRUISER].fighters == 48.0,
			"the fighters land again")
	press_key(KEY_L)
	check("rearming" in messages(), "refused orders are explained")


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
	check("sends its regards" in messages(), "the boarding is reported")
	run_battle(62)
	check(battle.ships[ENEMY_FRIGATE].status == "seized", "the ship is seized")


## Played for real, because this is how newcomers used to lose the mission.
func test_attacks_spare_the_disabled() -> void:
	const TARGET := 2
	begin_tutorial()
	battle.select_all()
	battle.engage(TARGET)
	for i in 900:
		if battle.ships[TARGET].status != "active":
			break
		run_battle(1)
	check(battle.ships[TARGET].status == "disabled", "attacking disables the station")
	click(MOUSE_BUTTON_RIGHT, on_screen(TARGET))
	for ship: int in battle.selected:
		check(battle.ships[ship].order == "range" and battle.ships[ship].target == -1,
				"attacking it again only brings the ships closer")
	check("Coming alongside instead of firing" in messages() and "Finish off (Delete)" in messages(),
			"and says so")
	run_battle(20)  # Not long enough to meet the objective, after which it need not be whole.
	check(battle.ships[TARGET].status == "disabled", "the station is still whole")
	press_key(KEY_DELETE)
	check(battle.hud._finish_dialog.visible and battle.hud.is_blocking() and battle.paused,
			"destroying what must be taken needs an answer")
	check(battle.ships[TARGET].name in battle.hud._finish_dialog.dialog_text, "about the right ship")
	check(battle.ships[battle.selected[0]].target == -1, "asking changes nothing")
	battle.hud._finish_dialog.hide()
	battle.hud._finish_dialog.confirmed.emit()
	check(battle.ships[battle.selected[0]].target == TARGET, "confirming gives the order")
	for i in 600:
		if battle.ships[TARGET].status == "destroyed":
			break
		run_battle(1)
	check(battle.ships[TARGET].status == "destroyed", "and then the station is destroyed")
	check("taking it whole" in "".join(Aftermath.explain(battle)), "which the result explains")
	battle.scenario = "supply_station"


func test_finishing_off() -> void:
	battle.select([CRUISER])
	battle.focus = ENEMY_FRIGATE
	battle.hud.refresh()
	check(battle.hud._finish.disabled and not battle.hud._engage.disabled,
			"a ship that fights can be engaged, but not finished off")
	press_key(KEY_DELETE)
	check("because it is not disabled" in messages() and battle.ships[CRUISER].order == "none",
			"which the key explains")
	battle.ships[ENEMY_FRIGATE].status = "disabled"
	battle.hud.refresh()
	check(not battle.hud._finish.disabled and battle.hud._engage.disabled, "a disabled one is the reverse")
	press_button("Finish off")
	check(not battle.hud._finish_dialog.visible and battle.ships[CRUISER].target == ENEMY_FRIGATE,
			"the battle does not need this one whole, so nobody asks")
	battle.selected.clear()
	battle.ships[ENEMY_FRIGATE].status = "disabled"
	battle.engage(ENEMY_FRIGATE)
	check(messages().count("Coming alongside instead of firing") == 0
			and "Select one of your ships first" in messages(), "without ships, nothing is claimed")


## Here the target has to go, and disabling it is not enough.
func test_demolition() -> void:
	battle.choose_battle("demolition")
	press_overlay_button("Begin")
	battle.select_all()
	var target: int = battle.setup.objective.target
	battle.hud.refresh()
	check("Destroy or seize" in battle.hud._objective.text, "the goal is shown")
	battle.state.target_taken = true
	battle.ships[target].status = "disabled"
	battle.focus = target
	battle.hud.refresh()
	check("Finish off or seize" in battle.hud._objective.text, "and what is left to do")
	press_key(KEY_DELETE)
	check(not battle.hud._finish_dialog.visible and battle.ships[battle.selected[0]].target == target,
			"nobody asks before doing what the battle is about")
	battle.scenario = "supply_station"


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
	battle.state.held_without_survivors = true
	battle.state.enemy_weakness = 0.4
	battle.hud.show_result()
	check("no ship is left to hold it" in battle.hud._overlay_text.text
			and "weakened by 40%" in battle.hud._overlay_text.text, "the result explains a costly station")
	battle.focus = ENEMY_FRIGATE
	battle.ships[ENEMY_FRIGATE].failed = ["engines"]
	battle.hud.refresh()
	battle.ships[ENEMY_FRIGATE].shields_down = true
	battle.ships[CRUISER].shields_down = true
	battle.hud.refresh()
	check("shields down" in battle.hud._target_info.text
			and "SHIELDS DOWN" in battle.hud._cards[CRUISER].status.text, "collapsed shields are shown")
	for index in [ENEMY_FRIGATE, CRUISER]:
		battle.ships[index].shields_down = false
		battle.ships[index].in_crossfire = true
	battle.hud.refresh()
	check("in crossfire" in battle.hud._target_info.text
			and "IN CROSSFIRE" in battle.hud._cards[CRUISER].status.text, "crossfire is shown")
	check("engines out" in battle.hud._target_info.text, "the target panel shows failed engines")


func shown_warnings() -> Array:
	return battle.hud._warnings.get_children().filter(
			func(panel: Control) -> bool: return panel.visible and panel.modulate.a > 0.0)


func test_pull_back() -> void:
	battle.select([CRUISER, FRIGATE])
	press_button("Pull back")
	check(battle.ships[CRUISER].order == "retreat" and battle.ships[FRIGATE].order == "retreat",
			"every selected ship pulls back")
	battle.hud.refresh()
	check("Pulling back to rest" in battle.hud._cards[CRUISER].status.text, "the card says so")
	run_battle(2)
	check(battle.ships[CRUISER].order == "none", "nobody is near, so it rests at once")
	check("Kind Regards (1) has rested and can fight again" in messages(), "and says so")
	battle.select([FRIGATE])
	press_key(KEY_BACKSPACE)
	check(battle.ships[FRIGATE].order == "retreat" and battle.ships[CRUISER].order == "none",
			"it has a key of its own")


func test_warnings() -> void:
	battle.hud.refresh()
	check(shown_warnings().is_empty(), "nothing to warn about at first")
	battle.select_all()
	battle.engage(STATION)
	for i in 900:
		run_battle(1)
		battle.hud.refresh()
		if not shown_warnings().is_empty():
			break
	check(shown_warnings().size() >= 1, "a ship in trouble has a warning")
	var ship: int = battle.hud._warned[0].ship
	var panel: Control = battle.hud._warnings.get_child(0)
	check(battle.ships[ship].name in panel.get_meta("label").text
			and "under fire" in panel.get_meta("label").text, "it names the ship and the reason")
	check(battle.ships[ship].name in panel.get_meta("button").accessibility_name,
			"and its button says whom it pulls back")
	battle.select([])
	panel.get_meta("button").pressed.emit()
	battle.hud.refresh()
	check(battle.ships[ship].order == "retreat", "the button pulls it back, whatever is selected")
	check(panel not in shown_warnings(), "which ends the warning")
	for other: int in battle._player_ships():
		battle.ships[other].needs_rest = other != ship
	battle.hud.refresh()
	check(panel not in shown_warnings() and not shown_warnings().is_empty(),
			"another ship's warning does not appear under the mouse")
	await create_timer(Hud.EMPTY_MSEC / 1000.0 + 0.2).timeout
	battle.hud.refresh()
	battle.hud.refresh()
	check(battle.hud._warned[0].is_empty(), "but the place is free again soon after")

	# Made up, to see what happens to several at once.
	start_battle()
	for index: int in [CRUISER, FRIGATE]:
		battle.ships[index].needs_rest = true
		battle.ships[index].under_fire = true
	battle.ships[FRIGATE].shields_down = true
	battle.hud.refresh()
	check(shown_warnings().size() == 2, "each ship has its own warning")
	check("almost out of power" in shown_warnings()[0].get_meta("label").text
			and "shields are down" in shown_warnings()[1].get_meta("label").text, "with its own reason")
	battle.ships[CRUISER].needs_rest = false
	battle.hud.refresh()
	check(shown_warnings().size() == 2, "a warning does not flicker")
	battle.state.seconds += Hud.WARNING_SECONDS + 1.0
	battle.hud.refresh()
	check(shown_warnings() == [battle.hud._warnings.get_child(1)], "the other keeps its place")
	press_button("Hide panels")
	battle.hud.refresh()
	check(shown_warnings()[0].is_visible_in_tree(), "warnings show even without panels")
	press_button("Show panels")
	battle.ships[FRIGATE].unrest = "wavering"
	check("about to surrender" in battle.hud.warning_text(battle.ships[FRIGATE]),
			"a crew about to give up is worse than lost shields")


func test_warnings_fit() -> void:
	battle.focus = STATION
	for scale: float in [0.8, 1.0, 2.0]:
		battle.settings.change(&"text_scale", scale)
		for index: int in battle._player_ships():
			battle.ships[index].needs_rest = true
			battle.ships[index].shields_down = true
		await settle()
		var hud := battle.hud
		check(shown_warnings().size() == battle._player_ships().size(), "all of them show")
		check(find_clipped(hud).is_empty(), "warnings fit at %d%%: %s" % [100 * scale, find_clipped(hud)])
		# They scroll if there is no room for all, but at least one button must always show.
		var area := hud._warning_scroll.get_global_rect()
		check(area.encloses(shown_warnings()[0].get_global_rect()),
				"the first warning shows without scrolling at %d%%" % [100 * scale])
		for other: Control in [hud._top, hud._left_scroll, hud._right_scroll, hud._orders_scroll]:
			check(not area.intersects(other.get_global_rect()),
					"warnings cover no panel at %d%%" % [100 * scale])
	battle.settings.change(&"text_scale", 1.0)


func test_losses_are_explained() -> void:
	var ship: Dictionary = battle.ships[CRUISER]
	check(Aftermath.explain(battle) == ["Provisional Depot Nine was never disabled or seized."],
			"without losses, only the objective needs explaining")
	ship.status = "disabled"
	ship.hull = 0.0
	ship.loss = {at_seconds = 300.0, exposed_seconds = 80.0, attackers = 3}
	check(Aftermath.describe(ship) == "Kind Regards was disabled after fighting on for 1:20 without "
			+ "shields, with 3 enemies shooting at it.", "a loss is explained: " + Aftermath.describe(ship))
	check("pull it back with Backspace" in Aftermath.explain(battle)[-1], "and what to do about it")
	ship.loss = {at_seconds = 300.0, exposed_seconds = 5.0, attackers = 1}
	check(Aftermath.describe(ship) == "Kind Regards was disabled.", "nothing is made up")
	ship.loss.attackers = 2
	check("fewer of them at once" in Aftermath.explain(battle)[-1], "being outnumbered has its own advice")
	ship.status = "destroyed"
	ship.hull = 0.4
	ship.failed = ["engines"]
	check("drifted into a planet" in Aftermath.describe(ship), "gunfire is not blamed for a crash")
	ship.status = "departed"
	ship.air_lost = true
	check("lost its air" in Aftermath.describe(ship), "a ship without air is lost even at home")
	battle.ships[STATION].status = "destroyed"
	check("taking it whole" in Aftermath.explain(battle)[0], "destroying what must be taken is explained")
	battle.state.objective_status = "met"
	check("whole" not in Aftermath.explain(battle)[0], "a met objective needs no explanation")
	battle.ships[ENEMY_FRIGATE].status = "disabled"
	battle.ships[ENEMY_FRIGATE].loss = {at_seconds = 9.0, exposed_seconds = 99.0, attackers = 3}
	check(Aftermath.explain(battle).size() == 2, "nobody mourns the enemy")


## What a newcomer sees after sending everyone at the station.
func test_lost_battle_teaches() -> void:
	battle.select_all()
	battle.engage(STATION)
	run_battle(1500)
	check(battle.state.finished and battle.state.score < 0.0, "the obvious plan loses here")
	var text: String = battle.hud._overlay_text.text
	check("without shields" in text and "Next time: when a warning" in text,
			"the result says why, and what to do: " + text)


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
	press_overlay_button("Replay same battle")
	check(battle.state.seconds == 0.0 and battle._seed == 77, "replay restarts the same battle")


func test_invalid_ships() -> void:
	for ship: int in [-1, 99]:
		for refusal: String in [battle.sim.clear_order(ship), battle.sim.hold_orbit(ship),
				battle.sim.leave(ship), battle.sim.launch_fighters(ship, 0, 0.5),
				battle.sim.launch_fighters(0, ship, 0.5), battle.sim.hold_range(0, ship, 5.0),
				battle.sim.check_boarding(0, ship)]:
			check(refusal != "", "ship %d is refused" % ship)
	check(battle.sim.set_stance(CRUISER, 7) != "", "unknown stances are refused")


func test_every_battle() -> void:
	var battles := battle.list_battles()
	check(battles.size() == 18, "every battle with an objective is offered")
	var types: Array[String] = []
	for entry: Array in battles:
		battle.new_battle(5)
		press_overlay_button("Challenges")
		press_overlay_button(entry[1])
		check(battle.setup.title == entry[1], "%s can be chosen" % entry[1])
		press_overlay_button("Begin")
		types.append(battle.setup.objective.type)
		run_battle(30)
		battle.hud.refresh()
		check(battle.hud._objective.text != "" and "null" not in battle.hud._objective.text,
				"the objective of %s is shown" % entry[1])
		battle.hud.show_result()
	for type: String in ["defeat", "destroy", "protect", "take", "wound"]:
		check(types.count(type) >= 2, "there are several battles to %s" % type)
	battle.scenario = "supply_station"


func test_hold_progress() -> void:
	battle.focus = STATION
	battle.hud.refresh()
	check("then hold it" in battle.hud._objective.text, "the order of steps is explained")
	await process_frame
	check("Points" in battle.hud._target_info.text, "the target's points are shown")
	check("points" in battle.hud._cards[CRUISER].button.text, "so are the player's")
	battle.state.target_taken = true
	battle.state.held_seconds = 12.0
	battle.state.contested = true
	battle.hud.refresh()
	check("12 of 60s, enemy too close" in battle.hud._objective.text, "holding shows progress")


func test_missing_data() -> void:
	var sim := BattleSim.new()
	check("cannot open" in sim.start("/nowhere", "supply_station", 1, "normal"), "missing data is explained")
	check("cannot open" in sim.start(battle.data_dir, "nothing", 1, "normal"), "so is a missing scenario")
	check("unknown difficulty" in sim.start(battle.data_dir, "supply_station", 1, "nothing"),
			"and an unknown difficulty")
	check(sim.list_difficulties("/nowhere").is_empty(), "without data there are no difficulties")


# --- Accessibility ---

## Color as linear light, seen with one kind of color blindness (Machado et al. 2009).
func seen_as(color: Color, rows: Array) -> Vector3:
	var light := color.srgb_to_linear()
	var rgb := Vector3(light.r, light.g, light.b)
	return Vector3(rows[0].dot(rgb), rows[1].dot(rgb), rows[2].dot(rgb)).clampf(0.0, 1.0)


## Position in CIE Lab, where distance matches how different two colors look.
func lab(light: Vector3) -> Vector3:
	var curve := func(t: float) -> float:
		return pow(t, 1.0 / 3.0) if t > 216.0 / 24389.0 else (24389.0 / 27.0 * t + 16.0) / 116.0
	var x: float = curve.call(light.dot(Vector3(0.4124, 0.3576, 0.1805)) / 0.9505)
	var y: float = curve.call(light.dot(Vector3(0.2126, 0.7152, 0.0722)))
	var z: float = curve.call(light.dot(Vector3(0.0193, 0.1192, 0.9505)) / 1.089)
	return Vector3(116.0 * y - 16.0, 500.0 * (x - y), 200.0 * (y - z))


## Contrast ratio as defined by WCAG 2.2.
func contrast(a: Color, b: Color) -> float:
	var light: Array[float] = [a.get_luminance(), b.get_luminance()]
	for i in 2:
		light[i] = [a, b][i].srgb_to_linear().get_luminance()
	light.sort()
	return (light[1] + 0.05) / (light[0] + 0.05)


func test_colors_are_distinct() -> void:
	var kinds: Dictionary = {
		normal = [Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(0, 0, 1)],
		protan = [Vector3(0.152286, 1.052583, -0.204868), Vector3(0.114503, 0.786281, 0.099216),
				Vector3(-0.003882, -0.048116, 1.051998)],
		deutan = [Vector3(0.367322, 0.860646, -0.227968), Vector3(0.280085, 0.672501, 0.047413),
				Vector3(-0.01182, 0.04294, 0.968881)],
		tritan = [Vector3(1.255528, -0.076749, -0.178779), Vector3(-0.078411, 0.930809, 0.147602),
				Vector3(0.004733, 0.691367, 0.3039)],
	}
	var distance := func(a: Color, b: Color, rows: Array) -> float:
		return lab(seen_as(a, rows)).distance_to(lab(seen_as(b, rows)))
	# The red and green used before. If this passed, the check would prove nothing.
	check(distance.call(Color("b0605a"), Color("4f8a68"), kinds.protan) < 20.0, "the check can fail")
	for mode: String in Settings.COLORS:
		var colors: Dictionary = Settings.COLORS[mode]
		for kind: String in kinds:
			for pair: Array in [["player", "enemy"], ["player", "warning"], ["enemy", "warning"]]:
				check(distance.call(colors[pair[0]], colors[pair[1]], kinds[kind]) > 20.0,
						"%s: %s and %s differ with %s vision" % [mode, pair[0], pair[1], kind])


func test_contrast() -> void:
	for mode: String in Settings.COLORS:
		var colors: Dictionary = Settings.COLORS[mode]
		for text: String in ["text", "dim"]:
			for behind: String in ["panel", "space", "button", "hover"]:
				check(contrast(colors[text], colors[behind]) >= 4.5,
						"%s: %s is readable on %s" % [mode, text, behind])
		check(contrast(colors.text, colors.pressed) >= 4.5, "%s: selected buttons are readable" % mode)
		for shape: Array in [["player", "space"], ["enemy", "space"], ["warning", "space"],
				["player", "track"], ["warning", "track"], ["text", "track"], ["edge", "panel"],
				["warning", "panel"]]:
			check(contrast(colors[shape[0]], colors[shape[1]]) >= 3.0,
					"%s: %s stands out from %s" % [mode, shape[0], shape[1]])


func settle() -> void:
	for i in 4:
		battle.hud.refresh()
		await process_frame


## Visible buttons and labels that are cut off sideways or outside the window.
func find_clipped(from: Control) -> Array[String]:
	var found: Array[String] = []
	var view := Rect2(Vector2.ZERO, battle.hud.get_viewport_rect().size).grow(1.0)
	for node in from.find_children("*", "Control", true, false):
		if not node.is_visible_in_tree() or not (node is Button or node is Label):
			continue
		var area: Rect2 = node.get_global_rect()
		var limit := view
		var parent: Node = node.get_parent()
		while parent is Control:
			if parent is ScrollContainer:
				# Hidden parts can be scrolled to, but only up and down.
				limit = parent.get_global_rect().grow(1.0)
				area.position.y = limit.position.y
				area.size.y = 0.0
			parent = parent.get_parent()
		if not limit.encloses(area):
			found.append("%s %s" % [node.text, area])
	return found


func test_text_sizes_fit() -> void:
	for scale: float in [0.8, 1.0, 1.5, 2.0]:
		battle.settings.change(&"text_scale", scale)
		battle.choose_battle("house_guests")  # The most ships of its own.
		battle.focus = battle.ships.size() - 1
		press_overlay_button("Begin")
		battle.paused = true
		await settle()
		var hud := battle.hud
		check(find_clipped(hud).is_empty(), "panels fit at %d%%: %s" % [100 * scale, find_clipped(hud)])
		var panels: Array[Control] = [hud._top, hud._left_scroll, hud._right_scroll, hud._orders_scroll]
		for i in panels.size():
			for j in i:
				check(not panels[i].get_global_rect().intersects(panels[j].get_global_rect()),
						"panels %d and %d do not overlap at %d%%" % [i, j, 100 * scale])
		for open: Callable in [hud.show_briefing, hud.show_settings, hud.show_controls,
				hud.show_difficulties, hud.show_report, hud.show_result, hud.show_help,
				hud.show_messages, hud.show_abandon, hud.show_battles, hud.show_menu]:
			open.call()
			await settle()
			check(find_clipped(hud._overlay).is_empty(), "%s fits at %d%%: %s" % [open.get_method(),
					100 * scale, find_clipped(hud._overlay)])
	battle.settings.change(&"text_scale", 1.0)
	battle.scenario = "supply_station"


func test_bindings_are_complete() -> void:
	# Its own object, so that the interface is not rebuilt for every change.
	var settings := Settings.new()
	settings.path = settings_path
	var used: Dictionary = {}
	for action: String in Settings.ACTIONS:
		var code: String = settings.bindings[action]
		check(code not in used and code not in Settings.RESERVED, "%s has its own input" % action)
		check(settings.input_name(action) != "", "the input of %s has a name" % action)
		used[code] = true
	var random := RandomNumberGenerator.new()
	random.seed = 3
	for i in 200:
		var action: String = Settings.ACTIONS.keys()[random.randi_range(0, Settings.ACTIONS.size() - 1)]
		settings.rebind(action, "key:%d" % random.randi_range(KEY_A, KEY_Z))
	var inputs: Array = settings.bindings.values()
	check(inputs.all(func(code: String) -> bool: return inputs.count(code) == 1),
			"no amount of rebinding leaves a clash")


func test_rebinding() -> void:
	battle.hud.show_controls()
	for button: Control in battle.hud.window_content.get_children():
		if button.get_meta("action", "") == "pause":
			button.pressed.emit()
	await process_frame
	await process_frame
	root.push_input(InputEventMouseMotion.new(), true)
	check(battle.hud._capturing == "pause", "moving the mouse binds nothing")
	press_key(KEY_TAB)
	check(battle.hud._capturing == "pause", "reserved keys are refused")
	press_key(KEY_O)
	check(battle.hud._capturing == "" and "Hold orbit is now Space" in battle.hud._overlay_text.text,
			"a clash swaps, and says so")
	battle.hud._overlay.hide()
	battle.paused = true
	press_key(KEY_O)
	check(not battle.paused, "the new key pauses")
	battle.paused = true
	battle.select([CRUISER])
	press_key(KEY_SPACE)
	check(battle.paused and battle.ships[CRUISER].order == "orbit", "the old one does the other thing")
	battle.settings.rebind("map_select", "mouse:%d" % MOUSE_BUTTON_RIGHT)
	click(MOUSE_BUTTON_RIGHT, on_screen(FRIGATE))
	check(battle.selected == [FRIGATE], "mouse buttons can be swapped too")
	battle.settings.reset_bindings()


func test_settings_survive() -> void:
	battle.settings.change(&"text_scale", 1.4)
	battle.settings.change(&"high_contrast", true)
	battle.settings.rebind("pause", "key:%d" % KEY_P)
	var loaded := Settings.new()
	loaded.path = settings_path
	loaded.load_saved()
	check(is_equal_approx(loaded.text_scale, 1.4) and loaded.high_contrast
			and loaded.bindings.pause == "key:%d" % KEY_P, "settings are saved")
	battle.settings.change(&"text_scale", 1.0)
	battle.settings.change(&"high_contrast", false)
	battle.settings.reset_bindings()


func test_damaged_settings() -> void:
	for text: String in ["not a settings file", "[settings]\ntext_scale=900.0\nhigh_contrast=\"maybe\"",
			"[bindings]\npause=\"key:%d\"\norbit=\"key:%d\"" % [KEY_P, KEY_P],
			"[bindings]\npause=\"rm -rf\"", "[bindings]\npause=\"key:%d\"" % KEY_ESCAPE]:
		var loaded := Settings.new()
		loaded.path = "user://test_damaged.cfg"
		FileAccess.open(loaded.path, FileAccess.WRITE).store_string(text)
		loaded.load_saved()
		check(loaded.text_scale <= Settings.MAX_TEXT and loaded.high_contrast is bool
				and loaded.bindings == Settings.new().bindings, "bad settings are ignored: " + text)
	DirAccess.remove_absolute(ProjectSettings.globalize_path("user://test_damaged.cfg"))


## Selects, steers, fights and leaves without a mouse.
func test_playing_by_keyboard() -> void:
	press_key(KEY_1)
	battle.focus = -1
	press_key(KEY_E)
	check(battle.focus == STATION, "enemies can be stepped through")
	press_key(KEY_E)
	press_key(KEY_Q)
	check(battle.focus == STATION, "in both directions")
	check("Provisional Depot Nine" in messages(), "and are described")
	press_key(KEY_C)
	check(battle.ships[CRUISER].order == "range" and battle.ships[CRUISER].target == STATION,
			"the enemy shown can be engaged")
	battle.map.move_pointer(Vector2(-300, 80))
	press_key(KEY_N)
	battle.map.move_pointer(Vector2(60, -40))
	check(battle.drawn_path.size() == 1, "waypoints can be placed")
	press_key(KEY_M)
	check(battle.ships[CRUISER].order == "course" and battle.drawn_path.is_empty(), "and followed")
	battle.map.move_pointer(on_screen(FRIGATE) - battle.map.pointer())
	press_key(KEY_ENTER)
	check(battle.selected == [FRIGATE], "the pointer selects")
	press_key(KEY_N)
	press_key(KEY_ESCAPE)
	check(battle.drawn_path.is_empty() and not battle.hud.is_blocking(), "Escape cancels a course")
	press_key(KEY_K)
	check(battle.ships[FRIGATE].order == "course", "ships can leave")
	press_key(KEY_ESCAPE)
	check(battle.hud._overlay_title.text == "Settings", "Escape opens the settings")
	press_key(KEY_ESCAPE)
	check(not battle.hud.is_blocking(), "and closes them")
	battle.map.hide_pointer()


func test_keyboard_focus() -> void:
	battle.hud.show_briefing()
	await process_frame
	check(root.gui_get_focus_owner() is Button, "windows start with a button ready")
	for i in 12:
		press_key(KEY_TAB)
		check(battle.hud._overlay.is_ancestor_of(root.gui_get_focus_owner()), "Tab stays in the window")
	battle.hud._overlay_buttons.get_child(0).grab_focus()
	press_key(KEY_ENTER)
	check(not battle.hud.is_blocking() and not battle.paused, "Enter presses it")
	battle.paused = true
	await show_everything()
	press_key(KEY_TAB)
	check(root.gui_get_focus_owner() != null, "Tab reaches the panels")
	var steps := 0
	while root.gui_get_focus_owner() != battle.hud._shield and steps < 80:
		press_key(KEY_TAB)
		steps += 1
	check(steps < 80, "including the sliders")
	press_key(KEY_SPACE)
	check(not battle.paused, "Space still pauses")
	battle.paused = true
	press_key(KEY_ESCAPE)
	check(root.gui_get_focus_owner() == null, "Escape returns to the map")


func test_controls_have_names() -> void:
	battle.focus = STATION
	battle.hud.show_settings()
	battle.hud.refresh()
	for node in battle.hud.find_children("*", "Control", true, false):
		if node is Button:
			check(node.text != "" or node.accessibility_name != "", "every button has a name")
		elif node is Slider or node is ProgressBar:
			check(node.accessibility_name != "", "every slider and bar has a name")
	check(battle.hud._latest.get(&"accessibility_live") == battle.hud.LIVE_POLITE, "messages are spoken")


func test_report() -> void:
	battle.select([CRUISER])
	press_key(KEY_T)
	var text: String = battle.hud._overlay_text.text
	check(battle.paused and battle.hud.is_blocking(), "the report pauses")
	check("Mild Concern, light frigate: hull 100%" in text, "it lists the player's ships")
	check("east of Kind Regards" in text and "Rightful Owner" in text, "and where the enemy is")
	check("Final Notice" not in text, "but not ships that have yet to arrive")


func test_calm_effects() -> void:
	battle.settings.change(&"reduce_flashing", true)
	battle.settings.change(&"reduce_motion", true)
	for i in 20:
		battle.map.show_event({kind = "salvo", ship = CRUISER, target = STATION, powered = false, hits = i % 2})
	check(battle.map._tracers.size() == 1, "repeated fire is one steady line")
	battle.settings.change(&"reduce_flashing", false)
	battle.settings.change(&"reduce_motion", false)


func test_slow_speed_and_event_pause() -> void:
	for i in 5:
		press_key(KEY_MINUS)
	check(battle.speed == 0.25, "the battle can run at quarter speed")
	battle.paused = false
	battle._process(4.0)
	check(battle.state.seconds <= 1.1 * battle.setup.pace, "and really does")
	battle.settings.change(&"pause_on_events", true)
	battle.speed = 4.0
	battle.paused = false
	while battle.state.seconds < 1000.0 and not battle.paused:
		battle._process(0.5)
	check(battle.paused and battle.state.seconds < 1000.0, "important events pause if asked to")
	battle.settings.change(&"pause_on_events", false)


func test_click_adds() -> void:
	battle.select([CRUISER])
	battle.settings.change(&"click_adds", true)
	click(MOUSE_BUTTON_LEFT, on_screen(FRIGATE))
	check(battle.selected == [CRUISER, FRIGATE], "clicking adds without Shift")
	battle.settings.change(&"click_adds", false)


func test_difficulties() -> void:
	check(battle.difficulty.id == "normal", "battles start at normal difficulty")
	battle.new_battle(5)
	press_overlay_button("Difficulty: Normal")
	check(battle.difficulties.size() == 5, "there are five levels")
	for entry: Dictionary in battle.difficulties:
		check(entry.description in battle.hud._overlay_text.text, entry.name + " is explained")
	var outcomes: Array = []
	for entry: Dictionary in battle.difficulties:
		battle.hud.show_difficulties()
		press_overlay_button(entry.name)
		check(battle.difficulty.id == entry.id, entry.name + " can be chosen")
		press_overlay_button("Begin")
		if entry.id in ["easy", "almost_impossible"]:
			run_battle(700)  # Long enough for the fleets to meet.
			outcomes.append(battle.ships.map(func(ship: Dictionary) -> float: return ship.points))
	check(outcomes[0] != outcomes[1], "the enemy plays differently")
	var loaded := Settings.new()
	loaded.path = settings_path
	loaded.load_saved()
	check(loaded.difficulty == "almost_impossible", "the choice is saved")
	battle.settings.change(&"difficulty", "no such thing")
	battle.new_battle(5)
	check(battle.difficulty.id == "normal", "an unknown difficulty falls back to normal")
	battle.settings.change(&"difficulty", "normal")


func test_steady_fire() -> void:
	battle.settings.change(&"reduce_flashing", true)
	for speed: float in BattleView.SPEEDS:
		battle.speed = speed
		battle.paused = false
		battle.map._tracers.clear()
		battle.map.show_event({kind = "salvo", ship = CRUISER, target = STATION, powered = false, hits = 1})
		battle.map._process(3.0 / speed / battle.setup.pace)  # Autocannons reload in 3 seconds of battle time.
		check(battle.map._tracers.size() == 1, "fire stays steady at %sx" % speed)
		battle.map._process(3.0 / speed / battle.setup.pace)
		check(battle.map._tracers.is_empty(), "and stops soon after the guns at %sx" % speed)
	battle.settings.change(&"reduce_flashing", false)


func test_map_shapes() -> void:
	for mode: String in Settings.COLORS:
		var colors: Dictionary = Settings.COLORS[mode]
		for line: String in ["text", "warning"]:
			for opacity: float in [BattleMap.ARC_EDGE, BattleMap.STEADY_FIRE]:
				check(contrast(colors.space.lerp(colors[line], opacity), colors.space) >= 3.0,
						"%s: %s lines at %s stand out" % [mode, line, opacity])
		check(contrast(colors.edge, colors.space) >= 3.0, "%s: planets and bars stand out" % mode)
		check(contrast(colors.edge, colors.track) >= 3.0, "%s: empty bars have an outline" % mode)


## Numbers on the map, on the cards and in messages must be the same.
func test_numbers_and_hints() -> void:
	check(battle.tag(CRUISER) == "1" and battle.tag(FRIGATE) == "2", "own ships have plain numbers")
	check(battle.tag(STATION) == "◆1" and battle.tag(ENEMY_FRIGATE) == "◆3", "enemies are marked")
	for i: int in battle.hud._cards:
		check(battle.hud._cards[i].title.begins_with(battle.tag(i) + " "), "cards use the same numbers")
	battle.select([CRUISER, FRIGATE])
	check("attack with 1, 2" in battle.click_hint(on_screen(ENEMY_FRIGATE))[1], "enemies can be attacked")
	check("Second Notice, light frigate" in battle.click_hint(on_screen(ENEMY_FRIGATE))[0], "and have names")
	check(battle.click_hint(on_screen(CRUISER))[1] == "Selected", "a selected ship says so")
	check(battle.click_hint(battle.map.to_screen(Vector2(-100, 60))) == ["Right-click: move 1, 2 here"],
			"empty space is for moving")
	check("from the battle" in battle.click_hint(battle.map.to_screen(battle.setup.outline[90] * 1.2))[0],
			"crossing the boundary has a warning")
	battle.select([CRUISER])
	battle.ask_for_click("move")
	check(battle.click_hint(battle.map.to_screen(Vector2(-100, 60))) == ["Left-click: move 1 here"],
			"after Move, the other button does it")
	click(MOUSE_BUTTON_LEFT, battle.map.to_screen(Vector2(-100, 60)))
	check(battle.ships[CRUISER].destination.distance_to(Vector2(-100, 60)) < 1.0, "the map knows where")
	battle.selected.clear()
	check("Select one" in battle.click_hint(on_screen(ENEMY_FRIGATE))[1], "without a ship it says what to do")
	check(battle.click_hint(battle.map.to_screen(Vector2(-100, 60))).is_empty(), "or nothing")


func test_labels() -> void:
	var random := RandomNumberGenerator.new()
	random.seed = 4
	for round_number in 50:
		var wanted: Array[Rect2] = []
		for i in 14:
			wanted.append(Rect2(random.randf() * 200.0, random.randf() * 60.0, 90, 20))
		var placed := BattleMap.separate(wanted)
		check(placed[0] == wanted[0], "the first label stays put")
		for i in placed.size():
			for j in i:
				if placed[i].grow(-0.1).intersects(placed[j]):
					check(false, "labels %d and %d overlap" % [i, j])
	var apart: Array[Rect2] = [Rect2(0, 0, 9, 9), Rect2(20, 0, 9, 9)]
	check(BattleMap.separate(apart) == apart, "labels with room do not move")


func test_card_numbers() -> void:
	battle.hud.refresh()
	var card: Dictionary = battle.hud._cards[CRUISER]
	check(card.hull.get_meta("label").text == "Hull 100%", "hull is shown as a number")
	check(card.fighters.get_meta("label").text == "Fighters 48", "so are fighters")
	battle.ships[CRUISER].hull = 0.001
	battle.hud._refresh_card(CRUISER)
	check(card.hull.get_meta("label").text == "Hull 1%", "a working ship never shows an empty hull")


func test_messages() -> void:
	for i in 12:
		battle.hud.log_line("Message %d" % i)
		if i < 10:
			await process_frame
	check(battle.hud._latest.text == "Message 10\nMessage 11", "only new messages are spoken")
	check(battle.hud._log.text.begins_with("Message 5") and "Message 9" in battle.hud._log.text,
			"recent ones stay on screen")
	press_key(KEY_J)
	check(battle.paused and battle.hud._overlay_text.text.begins_with("Message 11")
			and "Message 0" in battle.hud._overlay_text.text, "all of them can be read again")


## Plays with nothing but the left mouse button.
func test_mouse_only() -> void:
	press_button("All ships")
	check(battle.selected.size() == 3, "every ship can be selected")
	battle.focus = -1
	press_button("Next enemy")
	check(battle.focus == STATION, "enemies can be stepped through")
	click(MOUSE_BUTTON_LEFT, on_screen(CRUISER))
	press_button("Move...")
	battle.hud.refresh()
	check("destination" in battle.hud._prompt.text, "Move says what it waits for")
	click(MOUSE_BUTTON_LEFT, on_screen(CRUISER) + Vector2(90, 70))
	check(battle.ships[CRUISER].order == "course", "clicks can set a course")
	check(battle.click_mode == "select", "then clicks select again")
	battle.focus = -1
	battle.hud.refresh()
	press_button("Attack...")
	click(MOUSE_BUTTON_LEFT, Vector2(800, 700))
	check(battle.click_mode == "attack" and "Nothing to attack" in messages(), "attacking nothing is explained")
	click(MOUSE_BUTTON_LEFT, on_screen(STATION))
	check(battle.ships[CRUISER].order == "range" and battle.focus == STATION, "or attack")
	battle.sim.clear_order(CRUISER)
	battle.hud.refresh()
	press_button("Attack ◆1")
	check(battle.ships[CRUISER].target == STATION, "an enemy that is already chosen needs no click")
	battle.hud.refresh()
	press_button("Board")
	check(battle.ships[CRUISER].order == "range" and battle.ships[CRUISER].target == -1,
			"Board comes closer first")
	press_button("Move...")
	click(MOUSE_BUTTON_LEFT, on_screen(FRIGATE))
	check(battle.selected == [FRIGATE] and battle.ships[FRIGATE].order == "none",
			"clicking a ship of your own still selects it")
	press_key(KEY_ESCAPE)
	check(battle.click_mode == "select" and not battle.hud.is_blocking(), "Escape takes the question back")
	check(not battle.hud._more.is_visible_in_tree(), "rare orders are out of the way")
	battle.hud._more_button.pressed.emit()
	battle.hud._view_button.pressed.emit()
	battle.hud.refresh()
	press_button("Waypoints...")
	for offset: Vector2 in [Vector2(80, 60), Vector2(140, 90)]:
		click(MOUSE_BUTTON_LEFT, on_screen(FRIGATE) + offset)
	battle.hud.refresh()
	press_button("Follow 2 waypoints")
	check(battle.ships[FRIGATE].order == "course" and battle.drawn_path.is_empty(),
			"waypoints can be placed and followed")
	press_button("Turn...")
	click(MOUSE_BUTTON_LEFT, on_screen(FRIGATE) + Vector2(0, 90))
	check(battle.ships[FRIGATE].order == "course", "turning keeps the course")
	click(MOUSE_BUTTON_LEFT, on_screen(CRUISER))
	check(battle.selected == [CRUISER], "and clicks select again")
	var before := battle.map.to_world(Vector2(800, 450))
	press_button("Right")
	check(battle.map.to_world(Vector2(800, 450)).x > before.x, "buttons move the view")
	press_button("Zoom in")
	press_button("Show all")
	check(battle.map.to_world(Vector2(800, 450)).is_equal_approx(before), "and bring it back")
	press_button("Hide panels")
	check(not battle.hud._left_scroll.visible, "panels can be hidden")
	press_button("Show panels")
	check(battle.hud._left_scroll.visible, "and shown again")


func test_help() -> void:
	battle.hud.log_line("Before")
	battle.paused = false
	press_key(KEY_F1)
	check(battle.paused and battle.setup.briefing in battle.hud._overlay_text.text,
			"the briefing can be read again")
	check("Before" in messages(), "without losing messages")
	battle.settings.change(&"text_scale", 2.0)
	await settle()
	press_key(KEY_PAGEDOWN)
	check(battle.hud._overlay_scroll.scroll_vertical > 0, "long text scrolls by keyboard")
	press_key(KEY_PAGEUP)
	check(battle.hud._overlay_scroll.scroll_vertical == 0, "both ways")
	battle.settings.change(&"text_scale", 1.0)
	press_overlay_button("Battle log")
	press_overlay_button("Help")
	press_key(KEY_ESCAPE)
	check(not battle.hud.is_blocking(), "Escape closes it")


func test_new_actions_keep_bindings() -> void:
	var file := ConfigFile.new()
	file.set_value("bindings", "pause", "key:%d" % KEY_F1)
	file.save(settings_path)
	var loaded := Settings.new()
	loaded.path = settings_path
	loaded.load_saved()
	check(loaded.bindings.pause == "key:%d" % KEY_F1, "a player's own key wins over a new default")
	var inputs: Array = loaded.bindings.values()
	check(inputs.size() == Settings.ACTIONS.size()
			and inputs.all(func(code: String) -> bool: return inputs.count(code) == 1),
			"and the new action still gets a key")


func test_large_text_leaves_room() -> void:
	for i in 9:
		battle.hud.log_line("5:34  Provisional Depot Nine launches fighters toward Kind Regards")
		await process_frame
	battle.settings.change(&"text_scale", 2.0)
	await settle()
	var right := battle.hud._right_scroll
	# The right one needs less than that until an enemy is chosen.
	check(battle.hud._left_scroll.size.y > 300
			and (right.size.y > 300 or right.get_child(0).size.y <= right.size.y + 1.0),
			"messages do not crowd out the panels: %s %s" % [battle.hud._left_scroll.size, right.size])
	battle.settings.change(&"text_scale", 1.0)


func test_menu() -> void:
	battle.hud.show_settings()
	press_overlay_button("Main menu")
	press_overlay_button("Back")
	check(not battle.setup.is_empty(), "leaving a battle can be cancelled")
	press_overlay_button("Main menu")
	press_overlay_button("Main menu")
	check(battle.setup.is_empty() and not battle.hud._panels.visible, "the menu replaces the battle")
	press_key(KEY_ESCAPE)
	press_key(KEY_SPACE)
	await settle()
	check(battle.hud.is_blocking() and battle.paused, "nothing gets past the menu")
	check(battle.hud.get_viewport().gui_get_focus_owner().accessibility_name == "Tutorial", "the keyboard starts on the tutorial")
	for button: Button in battle.hud.window_content.find_children("*", "Button", true, false):
		check(not button.disabled, "%s can be chosen" % button.accessibility_name)
		check(button.accessibility_description != "", "%s says what it is for" % button.accessibility_name)
	press_overlay_button("Settings")
	battle.settings.change(&"text_scale", 1.2)
	await settle()
	battle.settings.change(&"text_scale", 1.0)
	press_overlay_button("Controls")
	press_overlay_button("Back")
	press_overlay_button("Back")
	check(battle.hud._overlay_title.text == "Totally Peaceful Visitors", "settings lead back to the menu")
	press_overlay_button("Challenges")
	press_overlay_button("Difficulty: Normal")
	press_overlay_button("Easy")
	press_overlay_button("A Courtesy Call")
	check(battle.difficulty.id == "easy" and battle.hud._panels.visible, "challenges use the chosen level")
	check(battle.tutorial == null and not battle.hud._lesson.visible, "and have no lessons")
	battle.settings.change(&"difficulty", Settings.DEFAULT_DIFFICULTY)


func test_short_briefing() -> void:
	battle.new_battle(5)
	var text: String = battle.hud._overlay_text.text
	check(battle.setup.briefing in text and "Most guns" not in text and text.length() < 400,
			"the briefing covers the mission alone")
	press_overlay_button("How to play")
	check("to attack it" in battle.hud._overlay_text.text, "how to play is one step away")
	for topic: Array in battle.hud._topics():
		press_overlay_button(topic[0])
		check(battle.hud._overlay_text.text == topic[1] and "%" not in topic[1].replace("% ", ""),
				"%s has a page" % topic[0])
		press_overlay_button("Back")
	press_overlay_button("Controls")
	for i in 3:  # Through the settings and how to play.
		press_overlay_button("Back")
	check(battle.hud._overlay_title.text == battle.setup.title, "and leads back to the briefing")
	press_overlay_button("Begin")
	check(not battle.paused, "which still starts the battle")


func test_challenge_list() -> void:
	var settings := battle.settings
	settings.best_scores.clear()
	var battles := battle.list_battles()
	check(battles[0][0] == "lunch_break", "the easiest battle comes first")
	var groups: Array = battles.map(func(entry: Array) -> String: return entry[4])
	for i in range(1, groups.size()):
		check(groups[i] == groups[i - 1] or groups[i] not in groups.slice(0, i), "groups stay together")
	check("Other" not in groups, "every battle has a group")
	for entry: Array in battles:
		check(entry[2] != "" and battle.best_result(entry[0]) == "", "%s has a goal" % entry[1])
	settings.record_score("demolition", "easy", -20.0)
	check(battle.best_result("demolition") == "Best: -20 on Easy, not won yet", "losses are kept")
	settings.record_score("demolition", "easy", 30.0)
	settings.record_score("demolition", "easy", 10.0)
	settings.record_score("demolition", "hard", -40.0)
	check(battle.best_result("demolition") == "Best: +30 on Easy", "a win counts for more")
	settings.record_score("demolition", "normal", 5.0)
	check(battle.best_result("demolition") == "Best: +5 on Normal", "and a harder one for most")
	var loaded := Settings.new()
	loaded.path = settings_path
	loaded.load_saved()
	check(loaded.best_scores == settings.best_scores, "best scores are saved")
	battle.hud.show_battles()
	var labels: Array = battle.hud.window_content.find_children("*", "Label", true, false).map(
			func(label: Label) -> String: return label.text)
	check("Destroy a supply station." in labels and "Best: +5 on Normal" in labels, "cards show both")
	await settle()
	var grids := battle.hud._grids
	check(grids.size() == 3 and grids.all(func(grid: GridContainer) -> bool: return grid.columns == 3),
			"each group is a grid")
	var cards: Array = grids[1].get_children()
	check(cards[0].global_position.y == cards[1].global_position.y and cards[0].size.distance_to(cards[1].size) < 2.0,
			"with cards of one size side by side")
	press_key(KEY_RIGHT)
	check(grids[0].get_child(1).is_ancestor_of(root.gui_get_focus_owner()), "arrow keys move between them")
	battle.settings.change(&"text_scale", 2.0)
	await settle()
	check(grids[0].columns == 2, "large text gets fewer columns")
	battle.settings.change(&"text_scale", 1.0)
	await settle()
	click(MOUSE_BUTTON_LEFT, grids[0].get_child(1).get_global_rect().get_center())
	check(battle.setup.get("title", "") == "Opening Remarks", "a click anywhere on a card starts it")
	battle.scenario = "supply_station"
	settings.best_scores.clear()
	battle.new_battle(5)
	press_overlay_button("Begin")
	battle.select_all()
	battle.leave()
	run_battle(900)
	check(battle.state.finished and not is_nan(settings.best_score("supply_station", "normal")),
			"finishing a battle records it")


func begin_tutorial() -> void:
	battle.hud.show_menu()
	press_overlay_button("Tutorial")
	press_overlay_button("Begin")
	battle._process(0.0)


func lesson() -> String:
	battle._process(0.0)
	return "" if battle.tutorial.is_over() else battle.tutorial.lessons[battle.tutorial.index].done


## Runs until the current lesson is finished.
func finish_lesson(seconds: float) -> void:
	var start := lesson()
	var end: float = battle.state.seconds + seconds
	battle.paused = false
	while battle.state.seconds < end and lesson() == start and not battle.state.finished:
		battle._process(0.5)
	check(lesson() != start, "%s can be finished in %d seconds" % [start, seconds])


## Follows every lesson to the end, with the inputs each one names.
func test_tutorial() -> void:
	const TARGET := 2
	begin_tutorial()
	check(battle.hud._lesson.visible and "Moving, step 1 of 5" in battle.hud._lesson_title.text, "lessons are shown")
	for entry: Dictionary in battle.tutorial.lessons:
		check(entry.done in Tutorial.CHECKS, "%s can be checked" % entry.done)
	press_key(KEY_F1)
	press_overlay_button("Close")
	battle.paused = false
	check(lesson() == "selected", "opening help finishes nothing")
	check(battle.tutorial.points_at("Mild Concern") and battle.hud._spotlights.any(
			func(frame: Panel) -> bool: return frame.visible), "the lesson shows what it means")
	click(MOUSE_BUTTON_LEFT, on_screen(1))
	check(lesson() == "course", "selecting finishes the first lesson")
	click(MOUSE_BUTTON_RIGHT, on_screen(1) + Vector2(60, -40))
	check(lesson() == "fast", "then a course")
	press_key(KEY_EQUAL)
	check(lesson() == "paused", "then speed")
	press_key(KEY_SPACE)
	check(lesson() == "view", "then pausing")
	press_key(KEY_PAGEUP)
	check(lesson() == "fleet", "then zooming")
	press_key(KEY_HOME)
	press_key(KEY_QUOTELEFT)
	check(lesson() == "attacking", "then everyone")
	click(MOUSE_BUTTON_RIGHT, on_screen(TARGET))
	check(lesson() == "worn", "then an attack")
	finish_lesson(900)
	print("  worn at %d s, station hull %.2f" % [battle.state.seconds, battle.ships[TARGET].hull])
	check(lesson() == "resting" and battle.ships[TARGET].hull > 0.2, "the station outlasts the lesson")
	var away: Vector2 = (battle.ships[0].position - battle.ships[TARGET].position).normalized()
	battle.speed = 1.0
	click(MOUSE_BUTTON_RIGHT, battle.map.to_screen(battle.ships[TARGET].position + away * 100.0))
	finish_lesson(400)
	check(lesson() == "taken", "then a rest")
	press_key(KEY_E)
	press_key(KEY_C)
	finish_lesson(1200)
	print("  taken at %d s, hulls %.2f %.2f" % [battle.state.seconds, battle.ships[0].hull, battle.ships[1].hull])
	run_battle(20)
	check(battle.ships[TARGET].status == "disabled", "crews stop firing at a disabled station")
	press_key(KEY_1)
	press_key(KEY_V)
	finish_lesson(600)
	press_key(KEY_B)
	check(lesson() == "met", "then a party")
	check(not battle.tutorial.already_done or battle.hud._lesson_button.text == "Next",
			"lessons that are already done wait to be read")
	run_battle(90)
	if battle.tutorial.already_done:
		press_button("Next")
	check(lesson() == "left", "then the objective")
	press_key(KEY_QUOTELEFT)
	press_key(KEY_K)
	run_battle(1500)
	check(battle.state.finished and battle.hud._overlay_title.text == "Orientation complete",
			"and leaving completes the tutorial")
	print("  finished at %d s" % battle.state.seconds)
	check(battle.settings.tutorial_done, "which is remembered")
	press_overlay_button("Challenges")
	battle.scenario = "supply_station"


func test_tutorial_can_be_skipped() -> void:
	begin_tutorial()
	var count := battle.tutorial.lessons.size()
	for i in count:
		check("{" not in battle.hud._lesson_text.text, "lesson %d names real keys" % (i + 1))
		battle.tutorial.advance()
		battle.hud.refresh()
	check(battle.tutorial.is_over() and not battle.hud._lesson.visible, "every lesson can be skipped")
	battle.scenario = "supply_station"


func test_tutorial_frames_go_away() -> void:
	begin_tutorial()
	battle.hud.refresh()
	check(battle.hud._spotlights.any(func(frame: Control) -> bool: return frame.visible),
			"a lesson marks what it is about")
	battle.hud.show_menu()
	check(not battle.hud._spotlights.any(func(frame: Control) -> bool: return frame.visible),
			"and the marks go away with the tutorial")
	battle.scenario = "supply_station"


func test_tutorial_recovers() -> void:
	begin_tutorial()
	battle.state.objective_status = "failed"
	battle.hud.refresh()
	press_button("Restart")
	check(battle.state.objective_status == "pending" and battle.tutorial.index == 0,
			"losing the station offers a new start")
	battle.scenario = "supply_station"


func test_tutorial_fits() -> void:
	begin_tutorial()
	battle.paused = true
	battle.focus = 2
	for scale: float in [1.0, 2.0]:
		battle.settings.change(&"text_scale", scale)
		for i in battle.tutorial.lessons.size():
			battle.tutorial.index = i
			battle.tutorial.already_done = true
			await settle()
			var hud := battle.hud
			check(find_clipped(hud).is_empty(), "lesson %d fits at %d%%" % [i + 1, 100 * scale])
			check(hud._panels.size.y <= 900 - 23 and hud._left_scroll.size.y >= 100,
					"lesson %d leaves room at %d%%: %s %s" % [i + 1, 100 * scale, hud._panels.size, hud._left_scroll.size])
	battle.settings.change(&"text_scale", 1.0)
	battle.scenario = "supply_station"


func test_wheel_changes_no_orders() -> void:
	battle.select([CRUISER])
	await settle()
	for slider: HSlider in [battle.hud._shield, battle.hud._range]:
		var before := slider.value
		for i in 3:
			click(MOUSE_BUTTON_WHEEL_UP, slider.get_global_rect().get_center())
		check(slider.value == before, "scrolling past %s leaves it alone" % slider.accessibility_name)
	check(battle.ships[CRUISER].shield_share == 0.5, "and gives no order")


func test_station_orders() -> void:
	const OWN_STATION := 3
	battle.choose_battle("house_guests")
	press_overlay_button("Begin")
	battle.paused = true
	press_key(KEY_4)
	check(battle.selected == [OWN_STATION], "number keys match the numbers on the cards")
	battle.hud.refresh()
	check(not battle.hud._moves[0].visible and not battle.hud._stances[0].visible,
			"a station offers no orders to move")
	press_key(KEY_1)
	battle.hud.refresh()
	check(battle.hud._moves[0].visible, "ships still do")
	press_key(KEY_QUOTELEFT)
	check(OWN_STATION not in battle.selected, "selecting everyone leaves the station out")
	battle.scenario = "supply_station"


func test_empty_orders_are_explained() -> void:
	battle.ships[FRIGATE].status = "disabled"
	battle.select([CRUISER])
	press_key(KEY_2)
	check(battle.selected == [CRUISER], "choosing a wreck keeps the selection")
	check("Mild Concern (2) cannot take orders: disabled" in messages(), "and says why")
	battle.focus = -1
	press_key(KEY_C)
	check("Choose an enemy first" in messages(), "attacking nobody is explained")
	battle.selected.clear()
	click(MOUSE_BUTTON_RIGHT, Vector2(800, 600))
	check("Select one of your ships first" in messages(), "so are orders to nobody")
	check(not battle._drawing, "which draw nothing")


func test_waypoints_survive_help() -> void:
	battle.select([CRUISER])
	press_key(KEY_N)
	press_key(KEY_F1)
	press_key(KEY_A)
	press_overlay_button("Close")
	check(battle.drawn_path.size() == 1, "reading the help keeps waypoints")


func test_messages_lead_back() -> void:
	battle.hud.show_briefing()
	press_overlay_button("How to play")
	press_overlay_button("Battle log")
	press_overlay_button("Back")
	check(battle.hud._overlay_title.text == battle.setup.title, "old messages lead back to the briefing")


func test_view_stays_near() -> void:
	battle.map.pan(Vector2(90000, -90000))
	var middle := battle.map.to_world(Vector2(800, 450))
	check(battle.map._area.grow(1.0).has_point(middle), "the battle cannot be lost from view")
	battle.map.reset()


func test_broken_battle() -> void:
	battle.scenario = "no such battle"
	battle.new_battle(5)
	check("cannot open" in battle.hud._overlay_text.text, "a broken battle is explained")
	await settle()
	press_overlay_button("Main menu")
	check(battle.hud._overlay_title.text == "Totally Peaceful Visitors", "and leads to the menu")
	battle.scenario = "supply_station"
	start_battle()
	run_battle(2)
	check(battle.state.seconds >= 2.0, "where other battles still work")


func test_smaller_battle_next() -> void:
	battle.selected = [5]
	battle.start_tutorial()
	check(battle.selected == [CRUISER], "a new battle forgets the old selection")
	battle.focus = 2
	battle.hud.refresh()
	check("Population 40" in battle.hud._target_info.text, "small populations are not rounded away")
	battle.scenario = "supply_station"


func test_status_texts() -> void:
	battle.select([CRUISER])
	battle.focus = STATION
	battle.engage_range = 50.0
	battle.hud.refresh()
	check("within its reach of 60" in battle.hud._range_label.text, "the enemy's reach is shown")
	battle.engage_range = 70.0
	battle.hud.refresh()
	check("beyond its reach" in battle.hud._range_label.text, "so is staying out of it")
	battle.engage_range = 50.0
	check(battle.hud._reinforcements.text.begins_with("Enemy reinforcements"), "their side is named")
	battle.leave()
	battle.hud.refresh()
	check("Withdrawing" in battle.hud._cards[CRUISER].status.text, "leaving is not just a course")
	var outside: Vector2 = battle.setup.outline[90] * 1.1
	battle.hud.log_event({kind = "shields_down", ship = STATION, target = STATION})
	check("Provisional Depot Nine (◆1) has lost" in messages(), "messages mark enemies")
	battle.order(func(ship: int) -> String:
		return battle.sim.set_course(ship, PackedVector2Array([Vector2(-100, 0)]), null))
	check(not battle.ships[CRUISER].leaving, "a course inside the boundary does not leave")
	battle.order(func(ship: int) -> String:
		return battle.sim.set_course(ship, PackedVector2Array([outside]), null))
	check(battle.ships[CRUISER].leaving, "a course across it does")
	battle.ships[STATION].hull = 0.001
	check("hull 1%" in battle.hud.describe_ship(STATION), "reports never show an empty hull either")


## Only raids make the player fly home. Anything else can be ended on the spot.
func test_ending_a_decided_battle() -> void:
	check(not battle.state.can_end and battle.sim.end_battle() != "", "an open battle cannot be ended")
	battle.choose_battle("opening_remarks")
	press_overlay_button("Begin")
	battle.ships = battle.sim.get_ships()
	for enemy: Dictionary in battle.ships:
		if enemy.enemy:
			battle.focus = battle.ships.find(enemy)
	battle.select([0, 1])
	battle.attack()
	var waited := 0
	while battle.state.objective_status == "pending" and waited < 3000:
		battle.paused = false
		battle._process(1.0)
		waited += 1
	check(battle.state.can_end and not battle.state.finished, "the battle is decided, but goes on")
	check(title() == "Objective complete" and battle.paused, "the player is asked")
	press_overlay_button("Keep fighting")
	battle._process(0.1)
	check(not battle.hud.is_blocking() and battle.hud._leave.text == "End battle", "only once")
	press_button("End battle")
	battle._process(0.1)
	check(battle.state.finished and "Victory" in title(), "ending shows the result: " + title())
	battle.settings.best_scores.clear()
	battle.scenario = "supply_station"


func test_ship_designs() -> void:
	for ship_class: String in ["heavy_cruiser", "light_frigate", "supply_station"]:
		var outlines: Array = []
		for design in ShipArt.designs(ship_class):
			var hull := ShipArt.outline(design)
			check(not Geometry2D.triangulate_polygon(hull).is_empty(), "%s: the hull can be drawn" % ship_class)
			check(hull not in outlines and hull.size() >= 12, "%s: every hull has its own shape" % ship_class)
			check(ship_class == "supply_station" or ShipArt.half_width(design) <= 0.125,
					"%s: hulls are long and narrow" % ship_class)
			outlines.append(hull)
		check(outlines.size() >= 3, "%s comes in several designs" % ship_class)
	var cruiser: Dictionary = battle.ships[CRUISER]
	var frigate: Dictionary = battle.ships[FRIGATE]
	check(ShipArt.design_of(cruiser) == ShipArt.design_of(cruiser.duplicate()), "a ship keeps its looks")
	for zoom: float in [1.0, 8.0, 30.0]:
		battle.map._zoom = zoom
		check(is_equal_approx(battle.map.ship_size(cruiser), 4.0 * battle.map.ship_size(frigate)),
				"a cruiser is four times as long as a frigate at every zoom")
	battle.map.reset()
	var bow: Vector2 = battle.map._placement(cruiser) * Vector2(0.45, 0)
	check(battle.ship_at(bow) == CRUISER, "the whole hull can be clicked")
	check(battle.ship_at(on_screen(FRIGATE)) == FRIGATE, "and small ships beside it still can")


func test_objective_is_announced() -> void:
	battle.settings.change(&"pause_on_events", true)
	battle.paused = false
	battle.state.objective_status = "met"  # As if it had just been lost again.
	battle._process(0.1)
	check("Disable or seize" in messages(), "changes to the objective are reported")
	check(battle.paused, "and pause if asked to")
	battle.settings.change(&"pause_on_events", false)


## Boarding is the main reason to look at a target, so its button must not hide below the fold.
func test_target_panel_fits() -> void:
	for i in 9:
		battle.hud.log_line("5:34  Provisional Depot Nine launches fighters toward Kind Regards")
	battle.select([CRUISER])
	battle.focus = ENEMY_FRIGATE
	await settle()
	check(battle.hud._right_scroll.get_global_rect().encloses(battle.hud._finish.get_global_rect()),
			"every action on a target shows without scrolling")
	check(not battle.hud._right_scroll.get_global_rect().intersects(
			battle.hud._orders_scroll.get_global_rect()), "beside the orders")
	press_button("Hide panels")
	check(not battle.hud._right_scroll.is_visible_in_tree(), "it hides with the others")
	press_button("Show panels")
	check(battle.hud._right_scroll.is_visible_in_tree(), "and comes back")


## Buttons that move while the battle runs are easy to miss.
func test_steady_layout() -> void:
	var places := func() -> Array:
		return ([battle.hud._pause, battle.hud._hide] + battle.hud._speeds + battle.hud._cards.values()
				.map(func(card: Dictionary) -> Button: return card.button)).map(
				func(button: Button) -> Vector2: return button.global_position)
	await settle()
	var before: Array = places.call()
	battle.paused = false
	battle.state.seconds = 754.0
	battle.state.target_taken = true
	for ship: int in [CRUISER, FRIGATE]:
		battle.ships[ship].order = "course"
		battle.ships[ship].shields_down = true
		battle.ships[ship].failed = ["engines", "guns"]
	battle.set_process(false)
	await settle()
	check(battle.hud._pause.text == "Pause" and places.call() == before,
			"buttons stay in place: %s %s" % [before, places.call()])
	battle.set_process(true)
	battle.paused = true


func test_labels_avoid_panels() -> void:
	var panels: Array[Rect2] = [Rect2(0, 0, 100, 500), Rect2(900, 0, 100, 500)]
	check(BattleMap.beside(Rect2(80, 50, 90, 20), panels).position == Vector2(100, 50),
			"a name beside the left panel moves right")
	check(BattleMap.beside(Rect2(850, 50, 90, 20), panels).end.x == 900.0, "or left at the right one")
	check(BattleMap.beside(Rect2(20, 50, 60, 20), panels).position == Vector2(20, 50),
			"but a ship behind a panel keeps its name")


func test_small_words() -> void:
	battle.state.swarms = [{home = ENEMY_FRIGATE, target = CRUISER, enemy = true, fighters = 1.2,
			position = Vector2.ZERO, velocity = Vector2.RIGHT, returning = false, fighting = false}]
	battle.hud.show_report()
	check("swarm of 1 fighter," in battle.hud._overlay_text.text, "one fighter is not several")
	check(battle.settings.input_name("faster") == "= (equals)", "symbols are shown as printed")
	check(battle.settings.input_name("slower") == "- (minus)", "and named")


func target_buttons() -> Array:
	return battle.hud._target.find_children("*", "Button", true, false)


## The longest text about a target needs two lines, which must not push its buttons down.
func test_target_buttons_stay() -> void:
	for scale: float in [1.0, 1.5, 2.0]:
		battle.settings.change(&"text_scale", scale)
		battle.focus = ENEMY_FRIGATE
		var enemy: Dictionary = battle.ships[ENEMY_FRIGATE]
		for problem: String in ["shields_down", "in_crossfire"]:
			enemy[problem] = false
		enemy.failed = []
		await settle()
		var places := func() -> Array: return target_buttons().map(
				func(button: Button) -> Vector2: return button.global_position)
		var before: Array = places.call()
		for problem: String in ["shields_down", "in_crossfire"]:
			enemy[problem] = true
		enemy.failed = ["engines", "guns", "reactor", "air"]
		await settle()
		check(places.call() == before, "a target in trouble keeps its buttons in place at %d%%: %s %s"
				% [100 * scale, before, places.call()])
	battle.settings.change(&"text_scale", 1.0)


func test_target_buttons_with_large_text() -> void:
	var hud := battle.hud
	var all_visible := func() -> bool: return target_buttons().all(func(button: Button) -> bool:
		return hud._right_scroll.get_global_rect().grow(1.0).encloses(button.get_global_rect()))
	for scale: float in [1.0, 1.2, 1.5, 2.0]:
		battle.settings.change(&"text_scale", scale)
		battle.select([CRUISER])
		battle.focus = -1
		await settle()
		press_key(KEY_E)
		await settle()
		check(battle.focus >= 0 and all_visible.call(),
				"choosing an enemy shows every button for it at %d%%: %s in %s" % [100 * scale,
				target_buttons().map(func(button: Button) -> Rect2: return button.get_global_rect()),
				hud._right_scroll.get_global_rect()])
	# At this size the panel has to scroll, but never under the mouse.
	battle.focus = -1
	await settle()
	hud._right_scroll.scroll_vertical = 0
	await settle()
	var next: Button = hud._right_scroll.find_children("*", "Button", true, false).filter(
			func(button: Button) -> bool: return button.text == "Next enemy")[0]
	hud._right_scroll.ensure_control_visible(next)
	await settle()
	var at := next.get_global_rect().get_center()
	var motion := InputEventMouseMotion.new()
	motion.position = at
	motion.global_position = at
	root.push_input(motion, true)
	click(MOUSE_BUTTON_LEFT, at)
	await settle()
	check(battle.focus >= 0 and next.get_global_rect().has_point(at),
			"the button that was clicked stays under the mouse")
	battle.settings.change(&"text_scale", 1.0)


func test_condition() -> void:
	var hud := battle.hud
	var ship: Dictionary = battle.ships[CRUISER]
	var card: Dictionary = hud._cards[CRUISER]
	hud.refresh()
	check(card.condition.text == "No damage" and not card.details.visible, "cards start short")
	ship.gauges.merge({engines = 0.9, guns = 0.3, reactor = 1.0, air = 0.0}, true)
	ship.failed = ["air"]
	ship.air_seconds = 65.0
	hud.refresh()
	check(card.condition.text == "No air, 1:05 left, guns 30%", "the worst problems come first: %s"
			% card.condition.text)
	card.condition.pressed.emit()
	await settle()
	check(card.details.visible and card.gauges.guns.value == 0.3, "a card opens to show every meter")
	check(card.gauges.guns.get_meta("label").text == "Guns 30%", "with numbers")
	check("no air" in hud.describe_ship(CRUISER), "the report has the same problems")
	check(battle.map._alert(ship) == "NO AIR 1:05", "and so does the map")
	ship.failed = ["engines"]
	hud.refresh()
	check(card.status.text.begins_with("Adrift"), "a ship without engines is adrift, whatever its orders")
	check(battle.map._alert(ship) == "ADRIFT", "also on the map")
	ship.air_lost = true
	ship.air_seconds = 240.0
	check(battle.map._alert(ship) == "VITAL CREW ONLY 4:00", "losing the air matters more")
	hud.show_result()
	check("lost with its air" in hud._overlay_text.text, "the result explains a ship that is lost anyway")


func test_people() -> void:
	var hud := battle.hud
	var ship: Dictionary = battle.ships[CRUISER]
	hud.refresh()
	check("40,000 crew, 12,000 defenders" in hud._cards[CRUISER].details_text.text,
			"cards count people: %s" % hud._cards[CRUISER].details_text.text)
	for scale: float in [1.0, 2.0]:
		battle.settings.change(&"text_scale", scale)
		battle.hud._cards[CRUISER].details.show()
		await settle()
		var starts := {}
		for meter: ProgressBar in battle.hud._cards[CRUISER].gauges.values():
			starts[roundi(meter.global_position.x)] = true
		check(starts.size() == 1, "bars line up at %d%%: %s" % [100 * scale, starts.keys()])
	battle.settings.change(&"text_scale", 1.0)
	ship = battle.ships[CRUISER]
	ship.gauges.merge({crew = 0.8, defenders = 0.4, morale = 0.6}, true)
	check(hud.troubles(ship) == ["defenders 40%", "morale 60%", "crew 80%"],
			"people are among the troubles: %s" % [hud.troubles(ship)])
	ship.failed = ["defenders"]
	check(hud.troubles(ship)[0] == "no defenders" and battle.map._alert(ship) == "NO DEFENDERS",
			"a ship open to boarders stands out")
	ship.failed = ["morale"]
	check(hud.troubles(ship)[0] == "morale broken" and battle.map._alert(ship) == "MORALE BROKEN",
			"and so does a crew without hope")
	ship.unrest = "wavering"
	ship.unrest_seconds = 23.4
	check(hud.troubles(ship)[0] == "surrenders in 0:24"
			and battle.map._alert(ship) == "SURRENDERS IN 0:24", "one that will give up counts down")
	ship.unrest = "mutiny"
	check(hud.troubles(ship)[0] == "mutiny 0:24 left" and battle.map._alert(ship) == "MUTINY 0:24",
			"and so does a mutiny: %s" % [hud.troubles(ship)])
	ship.unrest = "none"
	ship.failed = ["defenders"]
	ship.air_lost = true
	check(hud.troubles(ship).size() == 2 and "crew 80%" not in hud.troubles(ship),
			"a vital crew says it all: %s" % [hud.troubles(ship)])
	battle.focus = STATION
	hud.refresh()
	check("Crew 15,000, defenders 5,000" in hud._target_info.text, "the target panel counts people")
	battle.hud.log_event({kind = "party_lost", ship = CRUISER, target = STATION, gauge = "guns"})
	check("lost its party" in messages() and "damaged the guns" in messages(), "sabotage is reported")
	battle.ships[ENEMY_FRIGATE].failed = ["crew"]
	battle.hud.log_event({kind = "disabled", ship = ENEMY_FRIGATE, target = ENEMY_FRIGATE, gauge = ""})
	check("has no crew left to work it" in messages(), "the reason why a ship stops is reported")


func test_arm_crew() -> void:
	battle.select([CRUISER])
	battle.hud.refresh()
	var before := battle.hud._log_lines.size()
	press_key(KEY_I)
	check("defenders are at full strength" in messages(), "a full ship needs no more defenders")
	check(battle.hud._log_lines.size() == before + 1, "and nothing else happens")
	check(battle.ships[CRUISER].gauges.crew == 1.0, "nobody left their work")
	battle.select([])
	press_key(KEY_I)
	check("Select one of your ships first" in messages(), "it needs a ship")
	check(battle.sim.arm_crew(99) != "", "unknown ships are refused")


func test_repairs() -> void:
	battle.select([CRUISER])
	battle.hud.refresh()
	check(battle.hud._repairs.text == "Crew picks repairs", "crews decide at first")
	battle.hud._repairs.selected = 2
	battle.hud._repairs.item_selected.emit(2)
	battle.hud.refresh()
	check(battle.ships[CRUISER].repairs == "guns" and battle.hud._repairs.text == "Repair guns first",
			"the list sets what comes first")
	press_key(KEY_P)
	check(battle.ships[CRUISER].repairs == "reactor", "a key steps through the choices")
	check("Repairs: the reactor first" in messages(), "and says so")
	press_key(KEY_P)
	press_key(KEY_P)
	check(battle.ships[CRUISER].repairs == "", "and comes back to the crew")
	check(battle.sim.set_repairs(CRUISER, "plumbing") != "", "unknown repairs are refused")
	battle.choose_battle("house_guests")
	press_overlay_button("Begin")
	battle.paused = true
	battle.select([3])
	battle.hud.refresh()
	check(battle.hud._repairs.is_item_disabled(1) and not battle.hud._repairs.is_item_disabled(2),
			"a station has no engines to repair")
	battle.scenario = "supply_station"


func test_failures_are_reported() -> void:
	for words: Array in [["engines", "has lost its engines"], ["guns", "has no working guns"],
			["reactor", "has lost its reactor"], ["air", "has lost its air, with 75 seconds"],
			["defenders", "has no defenders left"]]:
		battle.hud.log_event({kind = "gauge_failed", ship = CRUISER, target = CRUISER, gauge = words[0]})
		check("Kind Regards (1) " + words[1] in messages(), "failed %s are reported" % words[0])
		battle.hud.log_event({kind = "gauge_restored", ship = CRUISER, target = CRUISER, gauge = words[0]})
	check("has defenders again" in messages()
			and "has repaired its air" in messages(), "and so is each recovery")
	battle.hud._log_lines.clear()
	# The rest is played, to see events as the simulation sends them. No single battle is certain to
	# have a repair, so this goes on to the next one, always in the same order.
	battle.settings.change(&"pause_on_events", true)
	var seen := {}
	for number: int in range(1, 7):
		if seen.size() == 3:
			break
		battle.new_battle(number)
		press_overlay_button("Begin")
		for ship: int in 3:
			battle.sim.hold_range(ship, STATION, 70.0)
		battle.speed = 4.0
		while battle.state.seconds < 1200.0 and not battle.state.finished and seen.size() < 3:
			battle.paused = false
			for ship: int in 3:  # Pull back to repair, as a player would.
				var worn: Dictionary = battle.ships[ship]
				if not worn.failed.is_empty() and worn.order == "range":
					var away: Vector2 = (worn.position - battle.ships[STATION].position).normalized()
					battle.sim.set_course(ship, PackedVector2Array([worn.position + away * 60.0]), null)
			var before := battle.hud._log_lines.size()
			battle._process(0.25)
			for line: String in battle.hud._log_lines.slice(before):
				if "has repaired its" in line:
					seen.repair = true
				for words: String in ["has lost its engines", "no working guns", "lost its reactor",
						"lost its air"]:
					if words in line:
						seen.failure = true
						if battle.paused and "◆" not in line:
							seen.pause = true
	check(seen.has("failure") and seen.has("repair"), "failures and repairs are reported: %s" % seen)
	check(seen.has("pause"), "and failures of your own ships can pause the battle")
	battle.settings.change(&"pause_on_events", false)


func test_condition_keeps_cards_in_place() -> void:
	var places := func() -> Array: return battle.hud._cards.values().map(
			func(card: Dictionary) -> float: return card.condition.global_position.y)
	battle.set_process(false)
	for scale: float in [1.0, 1.5, 2.0]:
		battle.settings.change(&"text_scale", scale)
		for ship: int in [CRUISER, FRIGATE]:
			battle.ships[ship].failed = []
			battle.ships[ship].air_lost = false
		await settle()
		var before: Array = places.call()
		for ship: int in [CRUISER, FRIGATE]:
			battle.ships[ship].failed = ["engines", "guns", "reactor", "air", "defenders", "morale"]
			battle.ships[ship].air_lost = true
			battle.ships[ship].air_seconds = 299.0
			battle.hud._refresh_card(ship)
		await settle()
		check(places.call() == before, "damage moves no cards at %d%%: %s %s"
				% [100 * scale, before, places.call()])
		check("guns out" in battle.hud._cards[CRUISER].condition.tooltip_text, "the tooltip has it all")
	battle.settings.change(&"text_scale", 1.0)
	battle.set_process(true)


func test_surrender() -> void:
	battle.select([CRUISER, FRIGATE])
	press_key(KEY_Z)
	check(battle.hud._surrender_dialog.visible and battle.hud.is_blocking(), "surrender asks first")
	check("Kind Regards and Mild Concern" in battle.hud._surrender_dialog.dialog_text
			and "The enemy spares ships" in battle.hud._surrender_dialog.dialog_text,
			"and says who and what to expect: %s" % battle.hud._surrender_dialog.dialog_text)
	check(battle.ships[CRUISER].status == "active", "asking changes nothing")
	battle.hud._surrender_dialog.hide()
	battle.select([FRIGATE])
	battle.settings.change(&"pause_on_events", true)
	battle.hud._surrender_dialog.confirmed.emit()
	check(battle.ships[FRIGATE].status == "surrendered" and battle.selected.is_empty(),
			"a ship that surrenders takes no more orders")
	run_battle(1)
	check("Mild Concern (2) has surrendered" in messages(), "it is reported")
	battle.settings.change(&"pause_on_events", false)
	battle.select([FRIGATE])
	check("cannot take orders: surrendered" in messages(), "and so is why it does not react")
	battle.hud.refresh()
	check(battle.hud._cards[FRIGATE].status.text == "Surrendered", "its card says so")
	battle.hud.show_report()
	check("Mild Concern, light frigate: surrendered" in battle.hud._overlay_text.text, "and the report")
	press_overlay_button("Close")
	battle.choose_battle("house_guests")
	press_overlay_button("Begin")
	battle.paused = true
	battle.select([3])
	battle.hud.refresh()
	await show_everything()
	press_button("Surrender...")
	check(battle.hud._surrender_dialog.visible, "stations can surrender too")
	battle.hud._surrender_dialog.hide()
	battle.scenario = "supply_station"


func test_quarter() -> void:
	battle.select([CRUISER, FRIGATE])
	battle.sim.surrender(ENEMY_FRIGATE)
	battle._refresh()
	battle.engage(ENEMY_FRIGATE)
	check("Refuse quarter first" in messages(), "guns spare a ship that has surrendered")
	check(battle.ships[CRUISER].order != "range", "and nobody chases it")
	battle.hud.refresh()
	check("Surrendered" in battle.hud._target_info.text, "the target panel says why")
	check(battle.hud._quarter.text == "Quarter: given", "mercy is the default")
	await show_everything()
	press_button("Quarter: given")
	battle.hud.refresh()
	check(not battle.ships[CRUISER].quarter and not battle.ships[FRIGATE].quarter
			and battle.hud._quarter.text == "Quarter: refused", "one press changes every selected ship")
	check("No quarter" in messages(), "and says what it means")
	press_key(KEY_U)
	check(battle.ships[CRUISER].quarter, "a key changes it back")
	press_key(KEY_U)
	battle.engage(ENEMY_FRIGATE)
	check(battle.ships[CRUISER].order == "range", "now the order counts")
	check(battle.hud._standing_text() == "", "a neutral enemy needs no explanation")
	battle.speed = 4.0
	for i in 200:
		if battle.ships[ENEMY_FRIGATE].betrayed:
			break
		run_battle(5)
	check("which has surrendered" in messages(), "firing on it is reported")
	battle.hud.show_report()
	check("opinion of you is -30" in battle.hud._overlay_text.text
			and "gives no quarter" in battle.hud._overlay_text.text, "with what follows from it")
	press_overlay_button("Close")
	battle.hud.ask_surrender()
	check("gives no quarter" in battle.hud._surrender_dialog.dialog_text, "also when it matters most")
	battle.hud._surrender_dialog.hide()
	battle.hud.show_result()
	check("after it had surrendered" in battle.hud._overlay_text.text
			and "opinion of you: -30" in battle.hud._overlay_text.text, "the result remembers it")


func test_mutiny() -> void:
	var data := battle.data_dir
	battle.data_dir = changed_data({
		"scenarios/supply_station.json": {"\"start_scatter\"": "\"standing\": { \"opinion\": -80, "
				+ "\"reputation\": -70, \"enemy\": { \"quarter\": 0.5, \"custody\": 0.5 } }, "
				+ "\"start_scatter\""},
		"rules.json": {"\"casualties\": 160": "\"casualties\": 90000"}})
	battle.new_battle(5)
	check("never surrender" in battle.hud._overlay_text.text and "your crews mutiny" in
			battle.hud._overlay_text.text, "the briefing warns: %s" % battle.hud._overlay_text.text)
	press_overlay_button("Begin")
	battle.select([CRUISER])
	press_key(KEY_Y)
	check("no mutiny aboard" in messages(), "without a mutiny there is nothing to put down")
	battle.settings.change(&"pause_on_events", true)
	battle.engage(STATION)
	battle.speed = 4.0
	var paused_for := {}
	for i in 4000:
		if battle.ships[CRUISER].unrest == "mutiny" or battle.ships[CRUISER].status != "active":
			break
		battle.paused = false
		battle._process(0.1)
		if battle.paused:
			paused_for[battle.ships[CRUISER].unrest] = true
	check(battle.ships[CRUISER].unrest == "mutiny", "a crew without hope mutinies")
	check(paused_for.has("wavering") and paused_for.has("mutiny"), "both steps can pause the battle")
	check("It will mutiny after" in messages() and "Mutiny on Kind Regards (1)!" in messages(),
			"and both are reported")
	battle.select([CRUISER])
	battle.hud.refresh()
	check(battle.hud._quell.visible and not battle.hud._arm.visible, "the button changes")
	for scale: float in [1.0, 2.0]:
		battle.settings.change(&"text_scale", scale)
		battle.hud.refresh()
		await settle()
		check(battle.hud._quell.get_global_rect().end.x <= battle.hud._orders.get_global_rect().end.x
				and battle.hud._orders.size.x <= battle.hud._orders_scroll.size.x + 1.0,
				"and fits at %d%%" % [100 * scale])
	battle.settings.change(&"text_scale", 1.0)
	check("% odds" in battle.hud._quell.text, "and shows the odds: %s" % battle.hud._quell.text)
	press_key(KEY_Y)
	run_battle(1)
	check("put down the mutiny" in messages() or "Mutineers" in messages(), "the result is reported")
	check(battle.ships[CRUISER].unrest == "none", "either way it is over")
	battle.settings.change(&"pause_on_events", false)
	battle.data_dir = data


# --- Campaign ---

func title() -> String:
	return battle.hud._overlay_title.text


func start_campaign(relaxed := false) -> CampaignView:
	battle.hud.show_menu()
	battle.campaign.begin("Quill", PackedStringArray(["they", "them", "their"]), relaxed)
	press_overlay_button("Begin")
	await settle()
	return battle.campaign


## Lets days pass and closes every window, until a battle is waiting.
func pass_until_battle(most := 400) -> void:
	var campaign := battle.campaign
	for day in most:
		if not campaign.sim.get_battle().is_empty():
			break
		campaign.advance_day()
		campaign._windows.clear()
		battle.hud.close_window()
	campaign._next_window()


func test_surrender_while_paused_ends_battle() -> void:
	battle.paused = true
	battle.select_all()
	for ship: int in battle.ships.size():
		if not battle.ships[ship].enemy:
			battle.sim.surrender(ship)
	battle._refresh()
	check(battle.state.finished, "nobody is left to fight")
	await settle()
	check(battle.hud.is_blocking() and title().begins_with("Defeat"), "the result appears: " + title())


func test_campaign_by_keyboard() -> void:
	battle.hud.show_menu()
	await settle()
	press_key(KEY_TAB)
	press_key(KEY_ENTER)
	await settle()
	check(title().begins_with("Who commands"), "the keyboard opens the campaign: " + title())
	for tab in 5:  # Past the name, pronouns, difficulty and saving, to Begin.
		if root.gui_get_focus_owner() is Button and root.gui_get_focus_owner().text == "Begin":
			break
		press_key(KEY_TAB)
	press_key(KEY_ENTER)
	await settle()
	check(battle.campaign.active and battle.campaign.state.admiral == "Quill", "the campaign begins")
	press_key(KEY_ENTER)
	await settle()
	var campaign := battle.campaign
	check(not battle.hud.is_blocking(), "Enter closes the first window")
	press_key(KEY_SPACE)
	check(campaign.running, "space lets days pass")
	press_key(KEY_SPACE)
	check(not campaign.running, "and stops them")
	var before := campaign.system
	press_key(KEY_E)
	check(campaign.system == before + 1, "a key steps through the systems")
	press_key(KEY_M)
	await settle()
	check(title().begins_with("Send Kind Regards"), "a key sends the fleet, after asking")
	press_key(KEY_ENTER)
	await settle()
	check(campaign.fleets[0].next >= 0, "the fleet is under way")
	press_key(KEY_TAB)
	check(root.gui_get_focus_owner() == campaign.panels._advance, "Tab reaches the panels")
	press_key(KEY_ESCAPE)
	press_key(KEY_ESCAPE)
	check(title() == "Settings", "Escape opens the settings")


func test_campaign_opening() -> void:
	var campaign: CampaignView = await start_campaign()
	check(not campaign.parties[1].at_war, "the League is no enemy yet")
	for day in 60:
		if battle.hud.is_blocking():
			break
		campaign.advance_day()
	check(title() == "The Canceled Election", "the story begins: " + title())
	check(campaign.systems[0].owner == 0, "the colony has joined")
	check(campaign.parties[1].at_war, "and the League is an enemy")
	press_overlay_button("Continue")
	for day in 60:
		if battle.hud.is_blocking():
			break
		campaign.advance_day()
	check(title() == "Disobeying Orders", "news of the squadron comes later: " + title())
	press_overlay_button("Show on map")
	check(campaign.system == 0 and not battle.hud.is_blocking(), "the place is shown")
	campaign.panels.update()
	check("Disobeying Orders" in campaign.panels._task.text, "the next battle stays on screen")


func test_campaign_battle() -> void:
	var campaign: CampaignView = await start_campaign()
	pass_until_battle()
	check(title() == "Battle: Disobeying Orders", "the battle comes: " + title())
	var day: int = campaign.state.day
	check(not campaign.sim.step(), "the date waits for it")
	press_overlay_button("Take command")
	check(campaign.fighting and battle.setup.title == "Disobeying Orders", "it is fought in the battle view")
	check(battle.ships.any(func(ship: Dictionary) -> bool: return ship.name == "Kind Regards"),
			"with the player's own ships")
	check(not battle.hud._overlay_buttons.get_children().any(
			func(button: Button) -> bool: return button.text == "Challenges"), "challenges are elsewhere")
	press_overlay_button("Begin")
	battle.select_all()
	for ship in battle.ships.size():
		if battle.ships[ship].enemy:
			battle.engage(ship)
	run_battle(400)
	if not battle.state.finished:  # Nothing but the player limits how long it takes.
		battle.select_all()
		battle.leave()
		run_battle(1200)
	await settle()
	check(battle.state.finished, "the battle ends")
	press_overlay_button("Back to the map")
	await settle()
	check(campaign.active and not campaign.fighting and campaign.state.day == day, "the map returns")
	check(campaign.sim.get_battle().is_empty(), "the battle is over there too")
	check(campaign.fleets.any(func(fleet: Dictionary) -> bool: return fleet.ships.any(
			func(ship: Dictionary) -> bool: return ship.hull < 100)), "damage stays")
	check(battle.settings.best_scores.keys().all(
			func(key: String) -> bool: return key.begins_with("supply_station")), "scores are for challenges")


func test_campaign_far_battle() -> void:
	for commanded: bool in [true, false]:
		var campaign: CampaignView = await start_campaign()
		for day in 12:
			campaign.advance_day()
			campaign._windows.clear()
			battle.hud.close_window()
		campaign.panels.show_ships()
		press_overlay_button("Detach")
		battle.hud.close_window()
		# The frigate goes to Fallow Weald, where the League keeps one of its own.
		var there := 4
		var scout: Dictionary = campaign.fleets.filter(
				func(fleet: Dictionary) -> bool: return not fleet.has_admiral)[0]
		check(campaign.sim.move_fleet(scout.id, there) == "", "the fleet leaves")
		# The admiral goes to Halcyon Wick, out of the way of the story.
		check(campaign.sim.move_fleet(campaign.fleets[0].id, 27) == "", "and so does the admiral")
		var target: int = -1
		for day in 120:
			campaign.advance_day()
			campaign._windows.clear()
			battle.hud.close_window()
			campaign.select_fleet(scout.id)
			if campaign.fleet_info().at == there or not campaign.sim.get_battle().is_empty():
				break
		if campaign.sim.get_battle().is_empty():
			for fleet: Dictionary in campaign.systems[there].fleets:
				target = fleet.id
			check(target >= 0, "the enemy is known")
			check(campaign.sim.attack(scout.id, target) == "", "an attack can be ordered from afar")
			for day in 40:
				if not campaign.sim.get_battle().is_empty():
					break
				campaign.advance_day()
				campaign._windows.clear()
				battle.hud.close_window()
		campaign._next_window()
		check(title() == "Battle: An Unplanned Meeting", "a distant battle waits: " + title())
		if commanded:
			press_overlay_button("Take command")
			press_overlay_button("Begin")
			battle.paused = true
			battle.select_all()
			battle.surrender()
			await settle()
			press_overlay_button("Back to the map")
			await settle()
			check(campaign.active, "a distant battle can be commanded")
			continue
		var day: int = campaign.state.day
		press_overlay_button("Leave it to your captains")
		check("to reach you" in campaign.panels._latest.text, "it says when news comes")
		check(campaign.sim.get_battle().is_empty(), "the captains have fought it")
		var heard := -1
		for later in 80:
			campaign.advance_day()
			campaign._windows.clear()
			battle.hud.close_window()
			if campaign.sim.get_news().any(func(event: Dictionary) -> bool:
					return event.at == there and event.kind == "battle"):
				heard = campaign.state.day
				break
		check(heard - day == campaign.sim.courier_days(there), "and the news takes as long as a ship")


func test_campaign_defeat() -> void:
	var campaign: CampaignView = await start_campaign()
	pass_until_battle()
	press_overlay_button("Take command")
	press_overlay_button("Begin")
	battle.paused = true
	battle.select_all()
	battle.surrender()
	await settle()
	press_overlay_button("Back to the map")
	await settle()
	var lost := false
	for day in 90:
		if title() == "Defeat: Disobeying Orders" and battle.hud.is_blocking():
			lost = true
		battle.hud.close_window()
		campaign.advance_day()
	check(lost, "the defeat is announced")
	check(campaign.state.outcome == "ongoing", "a lost fleet is not the end")
	check(campaign.systems[0].owner == 0, "the last system is spared")
	check(not campaign.fleets.is_empty(), "and it fits out a new ship")


## Continues the saved campaign as if things had long been hopeless.
func lose_hope(campaign: CampaignView, hope := 1) -> void:
	campaign.autosave()
	var text := campaign.sim.save()
	check(text.contains("\"hope\":0") and text.contains("\"weak_since\":null"), "there was hope")
	FileAccess.open(campaign.save_dir.path_join(CampaignView.AUTOSAVE), FileAccess.WRITE).store_string(
			text.replace("\"hope\":0", "\"hope\":%d" % hope).replace("\"weak_since\":null",
			"\"weak_since\":3").replace("\"fought_on\":false",
			"\"fought_on\":%s" % ("true" if hope == 2 else "false")))
	battle.hud.close_window()
	campaign.resume()
	await settle()


func test_campaign_hopeless() -> void:
	var campaign: CampaignView = await start_campaign()
	pass_until_battle()
	await lose_hope(campaign)
	check(title() == "Defeat is inevitable", "the player is told: " + title())
	check("cannot win" in battle.hud._overlay_text.text, "in clear words")
	press_overlay_button("Start over")
	check(title() == "Start over?", "starting over asks first")
	press_overlay_button("Back")
	check(title() == "Defeat is inevitable", "and can be called off")
	press_overlay_button("Fight to the bitter end")
	check(campaign.state.hope == "last_stand" and campaign.state.fought_on, "the player fights on")
	check(title().begins_with("Battle:"), "and the battle still waits: " + title())
	battle.hud.close_window()
	campaign.panels.update()
	check("Last stand" in campaign.panels._task.text, "the screen says so")
	await lose_hope_again(campaign)


## Starting over keeps the admiral, and nothing else.
func lose_hope_again(campaign: CampaignView) -> void:
	await start_campaign(true)
	for day in 3:
		campaign.advance_day()
	await lose_hope(campaign)
	press_overlay_button("Start over")
	press_overlay_button("Start over")
	await settle()
	check(campaign.state.day == 0 and campaign.state.hope == "some", "it is the first day again")
	check(campaign.state.admiral == "Quill" and campaign.state.relaxed, "with the same admiral")


func test_campaign_go_back() -> void:
	var campaign: CampaignView = await start_campaign()
	pass_until_battle()
	var days: Array = campaign.list_points().map(func(point: Array) -> int: return point[1])
	check(days.size() == 2 and days[0] > 0 and days[1] == 0, "saved before a key battle: %s" % [days])
	await lose_hope(campaign)
	campaign._save_point()
	check(campaign.list_points().size() == 2, "hopeless days are not worth going back to")
	press_overlay_button("Go back")
	press_overlay_button("Day %d" % days[0])
	await settle()
	check(campaign.state.day == days[0] and campaign.state.hope == "some", "there is hope again")
	pass_until_battle()
	check(not campaign.sim.get_battle().is_empty(), "and the campaign goes on")
	await lose_hope(campaign)
	press_overlay_button("Go back")
	press_overlay_button("Day 0")
	await settle()
	check(campaign.state.day == 0 and campaign.list_points().size() == 1, "later days never happened")
	# Another campaign has save points of its own.
	await start_campaign()
	check(campaign.list_points().size() == 1, "save points do not mix")


func test_campaign_legend() -> void:
	var campaign: CampaignView = await start_campaign()
	var opinion: float = campaign.parties[8].opinion
	check(not campaign.has_legend(), "nobody is a legend yet")
	await lose_hope(campaign, 2)
	campaign.state.outcome = "lost"
	campaign._note_end()
	check(campaign.has_legend(), "a last stand is remembered")
	campaign._next_window()
	check("last stand" in battle.hud._overlay_text.text, "the player hears of it")
	press_overlay_button("New campaign")
	var choice: OptionButton = battle.hud.window_content.find_children("*", "OptionButton", true, false)[-1]
	check("last stand" in choice.get_item_text(0), "it is offered")
	choice.select(1)
	press_overlay_button("Begin")
	await settle()
	check(campaign.parties[8].opinion == opinion and campaign.has_legend(), "it can wait")
	battle.hud.show_menu()
	campaign.panels.show_creation()
	press_overlay_button("Begin")
	await settle()
	check(campaign.parties[8].opinion > opinion, "it helps from the first day")
	check(campaign.state.legend and not campaign.has_legend(), "but only once")


func test_campaign_saves() -> void:
	var campaign: CampaignView = await start_campaign()
	for day in 5:
		campaign.advance_day()
	battle.hud.show_menu()
	check(not campaign.active and campaign.has_autosave(), "leaving saves")
	campaign.panels.show_menu()
	press_overlay_button("Continue")
	await settle()
	check(campaign.state.day == 5 and campaign.state.admiral == "Quill", "the campaign goes on")
	campaign.panels.update()
	check(not campaign.panels._save.visible, "with one save there is nothing to choose")
	# A battle left halfway starts again.
	pass_until_battle()
	press_overlay_button("Take command")
	press_overlay_button("Begin")
	run_battle(20)
	battle.hud.show_abandon()
	check("just before" in battle.hud._overlay_text.text, "it says what is lost")
	press_overlay_button("Main menu")
	campaign.resume()
	await settle()
	check(title().begins_with("Battle:"), "the battle still waits: " + title())


func test_campaign_relaxed_saves() -> void:
	var campaign: CampaignView = await start_campaign(true)
	campaign.panels.update()
	check(campaign.panels._save.visible, "a relaxed campaign can be saved freely")
	campaign.panels.show_saves()
	press_overlay_button("Save now")
	check(campaign.list_saves().size() == 1, "one save")
	battle.hud.close_window()
	for day in 4:
		campaign.advance_day()
	campaign.panels.show_saves()
	press_overlay_button("Load day 0")
	await settle()
	check(campaign.state.day == 0, "loading goes back")
	campaign.panels.show_saves()
	press_overlay_button("Delete")
	check(campaign.list_saves().size() == 1, "deleting asks first")
	press_overlay_button("Delete")
	check(campaign.list_saves().is_empty(), "and then deletes")


func test_campaign_damaged_save() -> void:
	await start_campaign()
	battle.hud.show_menu()
	FileAccess.open(battle.campaign.save_dir.path_join(CampaignView.AUTOSAVE), FileAccess.WRITE) \
			.store_string("{ not a campaign")
	battle.campaign.resume()
	check(not battle.campaign.active and battle.hud.is_blocking(), "a damaged save opens nothing")
	check("cannot load" in battle.hud._overlay_text.text, "and says why")
	press_overlay_button("Main menu")
	check(title() == "Totally Peaceful Visitors", "the menu still works")


func test_campaign_orders() -> void:
	var campaign: CampaignView = await start_campaign()
	pass_until_battle(12)  # Rathe Stead joins on the way.
	battle.hud.close_window()
	campaign.panels.show_ships()
	press_overlay_button("Detach")
	check(campaign.fleets.size() == 2, "a ship can leave the fleet")
	battle.hud.close_window()
	campaign.select_fleet(campaign.fleets[1].id)
	campaign.select_system(1)
	campaign.panels.ask_send()
	press_overlay_button("Send")
	check(campaign.fleet_place(campaign.fleets[1]).begins_with("sent to"), "a distant fleet is out of sight")
	var risks: Array = range(campaign.systems.size()).map(campaign.courier_risk).filter(
			func(risk: String) -> bool: return risk != "")
	check(not risks.is_empty() and risks.size() < campaign.systems.size(),
			"some orders have to pass a known enemy")
	check(risks.all(func(risk: String) -> bool: return risk.ends_with(" may catch the courier.")),
			"the danger is named")
	campaign.select_system(0)
	campaign.panels.ask_build(0, "light_frigate")
	press_overlay_button("Build")
	check("Enter a name" in battle.hud._overlay_text.text, "a ship needs a name")
	battle.hud.window_content.find_children("*", "LineEdit", true, false)[0].text = "Proof of Concept"
	press_overlay_button("Build")
	check("cannot afford" in battle.hud._overlay_text.text, "refusals are explained in the window")
	battle.hud.close_window()
	campaign.panels.ask_aid(1)
	press_overlay_button("10 Materiel")
	check("needs" in campaign.panels._latest.text, "aid travels: " + campaign.panels._latest.text)
	campaign.panels.ask_cede(0)
	press_overlay_button("The Purples")
	press_overlay_button("Give it away")
	check(campaign.systems[0].owner == 2, "a system can be handed over")


func test_campaign_text_fits() -> void:
	var campaign: CampaignView = await start_campaign()
	pass_until_battle()
	battle.hud.close_window()
	for text_size: float in [0.8, 1.0, 1.5, 2.0]:
		battle.settings.change(&"text_scale", text_size)
		campaign.map.open_at(0)
		await settle()
		var screen := battle.hud.get_viewport_rect().grow(1.0)
		for panel: Control in [campaign.panels._top, campaign.panels._left, campaign.panels._right,
				campaign.panels._log_panel]:
			check(screen.encloses(panel.get_global_rect()), "%s stays on screen at %d%%"
					% [panel.name, roundi(100 * text_size)])
		check(not campaign.panels._left.get_global_rect().intersects(
				campaign.panels._log_panel.get_global_rect()), "the fleets do not cover the news")
		for open: Callable in [campaign.panels.show_ships, campaign.panels.show_powers,
				campaign.panels.show_systems, campaign.panels.show_report, campaign.panels.show_help,
				campaign.panels.show_party.bind(8), campaign.panels.show_creation,
				campaign.panels.show_hopeless, campaign.panels.show_points, campaign.panels.show_loss]:
			open.call()
			await settle()
			check(screen.encloses(battle.hud._overlay.get_global_rect()), "%s fits at %d%%"
					% [title(), roundi(100 * text_size)])
		battle.hud.close_window()
	battle.settings.change(&"text_scale", 1.0)


func test_campaign_controls_have_names() -> void:
	var campaign: CampaignView = await start_campaign()
	campaign.advance_day()
	campaign.panels.update()
	campaign.panels.show_creation()
	for place: Control in [campaign.panels, battle.hud._overlay]:
		for kind: String in ["Button", "LineEdit"]:
			for control in place.find_children("*", kind, true, false):
				check((control is Button and control.text != "") or control.accessibility_name != "",
						"%s has a name" % control.get_path())


func test_campaign_one_button() -> void:
	var campaign: CampaignView = await start_campaign()
	var at := campaign.map.to_screen(campaign.map._place(1))
	click(MOUSE_BUTTON_LEFT, at)
	check(campaign.system == 1, "clicking chooses a system")
	await settle()
	var labels := campaign.panels.find_children("*", "Button", true, false).filter(
			func(button: Button) -> bool: return button.is_visible_in_tree()).map(
			func(button: Button) -> String: return button.text)
	for wanted: String in ["Send Kind Regards", "Left", "Zoom in", "Show all", "Advance", "Systems"]:
		check(labels.any(func(text: String) -> bool: return text.begins_with(wanted)),
				"there is a button to do this: " + wanted)


func test_campaign_shows_only_what_is_known() -> void:
	var campaign: CampaignView = await start_campaign()
	for index: int in campaign.systems.size():
		var days := campaign.sim.courier_days(index)
		check(campaign.state.day - campaign.systems[index].day == days or campaign.state.day < days,
				"%s is as old as its news" % campaign.systems[index].name)
	for party: Dictionary in campaign.parties:
		if party.kind == "band":
			check(party.lair == -1 and party.opinion == null, "%s hides" % party.name)


func test_campaign_news_text() -> void:
	var campaign: CampaignView = await start_campaign()
	for kind: String in ["fleet_arrived", "fleet_lost", "order_failed", "ship_repaired", "ship_built",
			"militia_raised", "crews_unpaid", "system_changed", "battle", "ship_lost", "ship_captured",
			"ship_recovered", "ship_returned", "prisoners_taken", "prisoners_returned", "offer_accepted",
			"offer_refused", "revolt_began", "revolt_crushed", "vote_lost", "raided", "allied",
			"favor_asked", "favor_done", "band_destroyed", "peace_offered", "peace_signed", "order_lost",
			"courier_caught"]:
		for who: int in [0, 1]:
			var event := {kind = kind, day = 3, heard = 5, at = 1, who = who, other = 1 - who,
					detail = "revolt" if kind == "system_changed" else "Mild Concern"}
			var line := NewsText.line(campaign, event)
			check(line.begins_with("Day 5: ") and line.ends_with(", 2 days ago.")
					and "Something" not in line and "%" not in line, "%s reads well: %s" % [kind, line])


# --- Survival ---

func start_survival(place := "open_house") -> SurvivalView:
	battle.hud.show_menu()
	battle.survival.begin(place)
	return battle.survival


## Continues the run after changing its save, to reach situations that take long to play.
func change_run(change: Callable) -> void:
	var path := battle.survival.save_dir.path_join(SurvivalView.SAVE)
	var data: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(path))
	data.state.random = 5  # Godot reads numbers this large only roughly.
	data.state.battle_seed = 5
	change.call(data.state)
	FileAccess.open(path, FileAccess.WRITE).store_string(JSON.stringify(data, "", true, true))
	battle.survival.resume()


func window_labels() -> String:
	return "\n".join(battle.hud.window_content.find_children("*", "Label", true, false).map(
			func(label: Label) -> String: return label.text))


func window_choices() -> Array:
	return battle.hud.window_buttons().map(func(button: Button) -> String: return button.text)


## Presses the first choice of a window that begins like this.
func choose(start: String) -> void:
	for button: Button in battle.hud.window_buttons():
		if button.text.begins_with(start):
			button.pressed.emit()
			return
	check(false, "the window offers: " + start)


func surrender_side(enemy: bool) -> void:
	for ship: int in battle.ships.size():
		if battle.ships[ship].enemy == enemy and battle.ships[ship].status == "active":
			battle.sim.surrender(ship)
	battle._refresh()


## Makes every visitor give up, as soon as they have arrived.
func beat_visitors() -> void:
	for i in 200:
		surrender_side(true)
		battle.paused = false
		battle._process(5.0)
		if battle.survival.is_cleared():
			return


func test_survival_by_keyboard() -> void:
	battle.hud.show_menu()
	await settle()
	for i in 2:
		press_key(KEY_TAB)
	press_key(KEY_ENTER)
	await settle()
	check(title() == "Survival", "the menu opens survival: " + title())
	press_key(KEY_ENTER)
	await settle()
	check(title() == "In waves", "the first choice is a run in waves: " + title())
	press_key(KEY_ENTER)
	await settle()
	check(title() == "Before wave 1", "the first place begins a run: " + title())
	check(root.gui_get_focus_owner().text.begins_with("Let in"), "the keyboard starts at the door")
	press_key(KEY_ENTER)
	await settle()
	check(battle.survival.fighting and title().begins_with("Wave 1: "), "the visitors come in: " + title())
	press_key(KEY_ENTER)
	await settle()
	check(not battle.paused, "and the battle begins")


func test_survival_wave() -> void:
	battle.settings.best_scores.clear()
	var survival := start_survival()
	choose("Let in")
	check(battle.setup.title.begins_with("Wave 1: "), "the wave has a title")
	check(battle.ships[0].name == "Open House" and not battle.ships[0].enemy, "the station takes part")
	press_overlay_button("Begin")
	battle.paused = true
	await settle()
	check("visiting hours end in 12:00" in battle.hud._objective.text, "the bar shows how long it lasts: "
			+ battle.hud._objective.text)
	check(not battle.hud._score.visible, "there is no score")
	check(battle.hud.card_ships() == [1, 2, 3, 0], "the station has the last card and number")
	battle.hud.show_report()
	check("Score" not in battle.hud._overlay_text.text, "not even in the report")
	battle.hud.close_window()
	run_battle(1.0)
	check(not battle.state.finished and not battle.hud._lesson.visible, "the visitors are still at it")
	battle.settings.pause_on_events = true
	beat_visitors()
	battle.settings.pause_on_events = false
	await settle()
	check(survival.is_cleared() and not battle.hud.is_blocking(), "beaten visitors do not end the wave")
	check(not battle.state.can_end and battle.sim.end_battle() != "", "and no order does either")
	check(battle.paused and "All beaten" in messages(), "but the player is told")
	check(battle.hud._lesson.visible, "and may end it")
	battle.hud._lesson_button.pressed.emit()
	await settle()
	check(title() == "Wave 1 survived", "the wave is over: " + title())
	# How much depends on who came, which is a matter of chance.
	var pay := RegEx.create_from_string("Materiel: [1-9]\\d* for your trouble, and [1-9]\\d* from wrecks")
	check("sold for scrap" in battle.hud._overlay_text.text
			and pay.search(battle.hud._overlay_text.text) != null,
			"the result says what came of it: " + battle.hud._overlay_text.text.replace("\n", " / "))
	check(battle.settings.best_score("survival", "normal") == 1.0, "the record is kept")
	press_overlay_button("Continue")
	await settle()
	check(title() == "Before wave 2" and battle.setup.is_empty(), "the next lull begins: " + title())
	battle.settings.best_scores.clear()


func test_survival_can_restart_a_wave() -> void:
	var survival := start_survival()
	var lull := survival.sim.save()
	choose("Let in")
	press_overlay_button("Back to the lull")
	check(title() == "Before wave 1" and survival.sim.save() == lull, "the door can be closed again")
	choose("Let in")
	press_overlay_button("Begin")
	battle.paused = true
	run_battle(20.0)
	var first: Array = battle.ships.map(func(ship: Dictionary) -> Vector2: return ship.position)
	battle.hud.show_abandon()
	check("lull" in battle.hud._overlay_text.text, "leaving says what is kept")
	press_overlay_button("Main menu")
	check(not survival.fighting and battle.setup.is_empty(), "the menu closes the wave")
	press_overlay_button("Survival")
	press_overlay_button("Continue")
	check(survival.sim.save() == lull, "the run goes on from the lull")
	choose("Let in")
	press_overlay_button("Begin")
	battle.paused = true
	run_battle(20.0)
	check(battle.ships.map(func(ship: Dictionary) -> Vector2: return ship.position) == first,
			"starting over brings the same wave")


func test_survival_orders() -> void:
	var survival := start_survival()
	change_run(func(data: Dictionary) -> void:
		data.materiel = 1000.0
		data.ships[1].condition.hull *= 0.5
		data.ships[2].condition.hull *= 0.5
		data.offers = ["engines", "flak", "bunks"]
		data.prizes = [data.ships[2].duplicate(true), data.ships[2].duplicate(true)]
		data.prizes[0].name = "Quick Word"
		data.prizes[1].name = "Small Print")
	await settle()
	check("Quick Word" in window_labels(), "prizes are listed")
	choose("Keep Quick Word")
	await settle()
	check(survival.state.ships.size() == 5 and "yours now" in battle.hud._overlay_text.text, "one is kept")
	choose("Sell Small Print")
	await settle()
	check(survival.state.materiel > 1000.0 and survival.state.prizes.is_empty(), "the other is sold")
	choose("Hire a light frigate")
	await settle()
	check(survival.state.ships.size() == 6, "a ship is hired")
	choose("Kind Regards")
	await settle()
	check(title() == "Kind Regards" and "hull 50%" in battle.hud._overlay_text.text, "a ship has a page")
	choose("Repair for")
	await settle()
	check("hull 100%" in battle.hud._overlay_text.text, "it is repaired")
	choose("Flak batteries")
	await settle()
	check("Fitted with flak batteries" in battle.hud._overlay_text.text, "it is equipped")
	check(root.gui_get_focus_owner() in battle.hud.window_buttons(), "the keyboard stays in the window")
	press_overlay_button("Back")
	choose("Open House")
	choose("Tuned engines")
	check("no use to a station" in battle.hud._overlay_text.text, "refusals are explained")
	check(not window_choices().any(func(text: String) -> bool: return text.begins_with("Sell")),
			"the station is not for sale")
	press_overlay_button("Back")
	choose("Repair everything")
	check(survival.state.ships.all(func(ship: Dictionary) -> bool: return ship.repair_price < 0.01),
			"everything is repaired")
	choose("Quick Word")
	choose("Sell Quick Word")
	check(title() == "Sell Quick Word?", "selling asks first")
	press_overlay_button("Sell")
	check(survival.state.ships.size() == 5 and title() == "Before wave 1", "and then it is gone")
	var state := survival.sim.save()
	survival.resume()
	check(survival.sim.save() == state, "every order is saved")


func test_survival_ends() -> void:
	battle.settings.best_scores.clear()
	var survival := start_survival()
	change_run(func(data: Dictionary) -> void: data.wave = 6)
	choose("Let in")
	press_overlay_button("Begin")
	battle.paused = true
	surrender_side(false)
	await settle()
	check(title() == "The visitors are staying", "the run ends: " + title())
	check("Open House has fallen" in battle.hud._overlay_text.text and "Your best: 5 waves on Normal"
			in battle.hud._overlay_text.text, "with what was achieved")
	press_overlay_button("New run")
	check(title() == "Survival" and "Continue" not in window_choices(), "it cannot be continued")
	check(survival.sim == null, "and is closed")
	battle.settings.best_scores.clear()


func test_survival_saves() -> void:
	battle.settings.change(&"difficulty", "hard")
	start_survival("quiet_lodgings")
	battle.settings.change(&"difficulty", Settings.DEFAULT_DIFFICULTY)
	battle.hud.show_menu()
	press_overlay_button("Survival")
	check("Wave 1 at Quiet Lodgings, on Hard." in window_labels(), "the menu names the saved run")
	press_overlay_button("Continue")
	choose("Let in")
	check(battle.difficulty.id == "hard", "a run keeps its level")
	battle.hud.show_menu()
	var path := battle.survival.save_dir.path_join(SurvivalView.SAVE)
	FileAccess.open(path, FileAccess.WRITE).store_string("nonsense")
	press_overlay_button("Survival")
	check("Continue" not in window_choices(), "a damaged run is not offered")
	press_overlay_button("In waves")
	press_overlay_button("Open House")
	check(title() == "Before wave 1", "but a new one can begin")


func test_survival_words() -> void:
	var survival := battle.survival
	var frigate := {"class": "light_frigate"}
	var party := {ships = [frigate, frigate, {"class": "heavy_cruiser"}], points = 657.0, pay = 1.5,
			for_station = true, groups = [{angle = PI / 2.0, seconds = 0.0}]}
	check(survival.describe_party(party) == "2 light frigates and 1 heavy cruiser, worth 657 points, "
			+ "from the north. They are after the station. They pay 50% more.", "a party is described")
	party.groups.append({angle = 0.0, seconds = 45.0})
	check("first from the north and then after 0:45 from the east" in survival.describe_party(party),
			"in the order they arrive: " + survival.describe_party(party))
	party.groups.append({angle = 0.1, seconds = 90.0})
	check("then every 0:45 from the east. They" in survival.describe_party(party).replace(",", "."),
			"each side is named once: " + survival.describe_party(party))
	party.groups = range(6).map(func(i: int) -> Dictionary: return {angle = i * TAU / 6.0, seconds = 0.0})
	check("from every side" in survival.describe_party(party), "or from everywhere")
	# Compares the words with where the ships really appear.
	start_survival()
	var direction: String = survival._arrivals(survival.state.parties[0]).trim_prefix("from ")
	choose("Let in")
	var at: Vector2 = battle.ships.filter(func(ship: Dictionary) -> bool: return ship.enemy)[0].position
	check(Hud.compass(at.angle()) in direction or direction == "every side",
			"%s is where they come from: %s" % [direction, Hud.compass(at.angle())])


func test_survival_text_fits() -> void:
	var survival := start_survival()
	change_run(func(data: Dictionary) -> void:
		data.materiel = 1000.0
		data.ships[1].condition.hull *= 0.5
		data.ships[1].fittings = ["flak", "bunks"]
		data.prizes = [data.ships[2].duplicate(true)]
		data.prizes[0].name = "Not a Moment Too Soon")
	for text_size: float in [0.8, 1.0, 1.5, 2.0]:
		battle.settings.change(&"text_scale", text_size)
		for open: Callable in [survival.show_lull, survival.show_ship.bind(1), survival.ask_sale.bind(1),
				survival.show_help.bind(survival.show_lull)]:
			open.call()
			await settle()
			check(find_clipped(battle.hud._overlay).is_empty(), "%s fits at %d%%: %s" % [title(),
					roundi(100 * text_size), find_clipped(battle.hud._overlay)])
			for control in battle.hud._overlay.find_children("*", "Button", true, false):
				check(control.text != "", "every button has a name")
	survival.show_menu()
	await settle()
	check(find_clipped(battle.hud._overlay).is_empty(), "the menu fits")
	survival.resume()
	choose("Let in")
	press_overlay_button("Begin")
	battle.paused = true
	beat_visitors()
	await settle()
	check(battle.hud._lesson.visible and find_clipped(battle.hud).is_empty(), "a beaten wave fits: %s"
			% str(find_clipped(battle.hud)))
	battle.end_visit()
	await settle()
	check(find_clipped(battle.hud._overlay).is_empty(), "the result fits")
	battle.settings.change(&"text_scale", 1.0)


# --- Endless visits ---

func start_endless() -> SurvivalView:
	battle.hud.show_menu()
	battle.survival.begin_endless("open_house")
	press_overlay_button("Begin")
	battle.paused = true
	return battle.survival


func test_endless_from_the_menu() -> void:
	battle.settings.best_scores.clear()
	battle.hud.show_menu()
	press_overlay_button("Survival")
	check("Endless" in window_choices(), "survival has a wave that never ends")
	press_overlay_button("Endless")
	press_overlay_button("How it works")
	check(title() == "How an endless visit works", "it is explained: " + title())
	press_overlay_button("Back")
	press_overlay_button("Quiet Lodgings")
	check(title() == "Endless visit" and battle.ships[0].name == "Quiet Lodgings", "it begins: " + title())
	check(not battle.hud._overlay_buttons.get_children().any(func(button: Button) -> bool:
			return button.text in ["Back to the lull", "Challenges"]), "without a way back to a lull")
	press_overlay_button("Difficulty: Normal")
	press_overlay_button("Hard")
	check(battle.difficulty.id == "hard" and battle.ships[0].name == "Quiet Lodgings"
			and battle.survival.endless, "the level can be changed")
	battle.settings.change(&"difficulty", Settings.DEFAULT_DIFFICULTY)
	battle.hud.show_menu()
	check(battle.settings.best_scores.is_empty(), "nothing is recorded before it has begun")
	check(not battle.survival.endless and battle.is_separate(), "leaving closes it")


func test_endless_groups() -> void:
	var survival := start_endless()
	battle.settings.pause_on_events = true
	battle.paused = false
	battle._process(0.1)
	await settle()
	check(battle.paused, "the news of a group can pause the battle")
	battle.settings.pause_on_events = false
	check("Group 1 is on its way: " in messages() and "1 ship from the " in messages(),
			"and is told: " + messages())
	check("1 on the way, coming from the " in battle.hud._reinforcements.text
			and " in 0:" in battle.hud._reinforcements.text, "the bar counts down: "
			+ battle.hud._reinforcements.text)
	check(battle.hud._objective.text == "Endless visit. 0 here, 0 beaten", "and counts visitors: "
			+ battle.hud._objective.text)
	check(not battle.hud._score.visible, "there is no score")
	battle.hud.show_report()
	check("on the way" in battle.hud._overlay_text.text and "Score" not in battle.hud._overlay_text.text,
			"the report has it too")
	battle.hud.close_window()
	battle.select([1])
	run_battle(35.0)
	await settle()
	check("has arrived" in messages() and "1 here" in battle.hud._objective.text, "the visitor arrives")
	surrender_side(true)
	run_battle(0.5)
	await settle()
	check("Group 2 is on its way" in messages(), "the next one follows when nobody is left")
	check("1 beaten" in battle.hud._objective.text and not survival.is_cleared(), "but the visit goes on")
	check(survival.announcement() == "", "each group is told once")


func test_endless_ends() -> void:
	battle.settings.best_scores.clear()
	var survival := start_endless()
	run_battle(90.0)
	battle.sim.surrender(0)
	battle._refresh()
	await settle()
	check(title() == "The visitors are staying" and battle.hud._overlay_text.text.begins_with(
			"Open House has fallen. You held out for 1:3"), "the end says how long it took: "
			+ battle.hud._overlay_text.text)
	var best := battle.settings.best_score("endless", "normal")
	check(best > 1.4 and best < 1.7, "the time is kept: %f" % best)
	press_overlay_button("Try again")
	check(survival.endless and battle.ships[0].name == "Open House" and battle.state.seconds == 0.0,
			"it can be tried again")
	press_overlay_button("Begin")
	battle.paused = true
	run_battle(120.0)
	battle.hud.show_abandon()
	check("counts" in battle.hud._overlay_text.text, "leaving early says what is kept")
	press_overlay_button("Main menu")
	check(battle.settings.best_score("endless", "normal") > best, "and the longer time is kept")
	press_overlay_button("Survival")
	check("Your best: 2:0" in window_labels(), "the menu shows it: " + window_labels())
	battle.settings.best_scores.clear()


func test_endless_keeps_the_run() -> void:
	var saved := start_survival().sim.save()
	start_endless()
	run_battle(40.0)
	battle.sim.surrender(0)
	battle._refresh()
	await settle()
	press_overlay_button("Survival")
	press_overlay_button("Continue")
	check(title() == "Before wave 1" and battle.survival.sim.save() == saved, "the run in waves is untouched")
	choose("Let in")
	check(battle.setup.title.begins_with("Wave 1: ") and battle.survival.announcement() == "",
			"and its waves are ordinary ones")
	battle.settings.best_scores.clear()


func test_endless_text_fits() -> void:
	battle.settings.best_scores.clear()
	for text_size: float in [0.8, 1.0, 1.5, 2.0]:
		battle.settings.change(&"text_scale", text_size)
		var survival := start_endless()
		run_battle(1.0)
		await settle()
		check(find_clipped(battle.hud).is_empty(), "the battle fits at %d%%: %s" % [roundi(100 * text_size),
				find_clipped(battle.hud)])
		battle.sim.surrender(0)
		battle._refresh()
		await settle()
		for open: Callable in [func() -> void: pass, survival.show_menu, survival.show_places.bind(true),
				survival.show_places.bind(false), survival.show_endless_help.bind(survival.show_menu)]:
			open.call()
			await settle()
			check(find_clipped(battle.hud._overlay).is_empty(), "%s fits at %d%%: %s" % [title(),
					roundi(100 * text_size), find_clipped(battle.hud._overlay)])
	battle.settings.change(&"text_scale", 1.0)
	battle.settings.best_scores.clear()


# --- Level creator ---

func start_level() -> LevelCreator:
	battle.hud.show_menu()
	battle.creator.show_menu()
	press_overlay_button("New level")
	press_overlay_button("A planet and two ships")
	await settle()
	return battle.creator


func saved_level() -> Dictionary:
	return JSON.parse_string(FileAccess.get_file_as_string(battle.creator._path(battle.creator.file)))


func press_panel_button(text: String) -> void:
	for button: Button in battle.creator.panels.find_children("*", "Button", true, false):
		if button.text == text and button.is_visible_in_tree() and not button.disabled:
			button.pressed.emit()
			return
	check(false, "the creator has a button called " + text)


## The field of the details with this name.
func field(title: String) -> Control:
	for control: Control in battle.creator.panels._details.find_children("*", "Control", true, false):
		if control.accessibility_name == title:
			return control
	check(false, "there is a field called " + title)
	return null


func pick(options: OptionButton, text: String) -> void:
	for i in options.item_count:
		if options.get_item_text(i) == text:
			options.select(i)
			options.item_selected.emit(i)
			return
	check(false, "%s offers %s" % [options.accessibility_name, text])


func ship_place(index: int) -> Vector2:
	return Level.place(battle.creator.level.data.ships[index])


func test_creator_first_level() -> void:
	battle.settings.best_scores.clear()
	battle.hud.show_menu()
	press_overlay_button("Level creator")
	check(title() == "Level creator" and window_choices() == ["New level"], "the list starts out empty")
	var creator := await start_level()
	check(creator.active and creator.problem == "", "a new level can be played at once: " + creator.problem)
	check(saved_level().title == "Untitled", "and is saved")
	press_panel_button("Play")
	check(creator.playing and battle.setup.title == "Untitled", "it is played in the battle view")
	check(battle.hud._overlay_buttons.get_children().all(
			func(button: Button) -> bool: return button.text != "Challenges"), "challenges are elsewhere")
	press_overlay_button("Begin")
	battle.paused = true
	battle.sim.surrender(0)
	battle._refresh()
	await settle()
	check(title().begins_with("Defeat"), "it ends like any battle: " + title())
	check(battle.settings.best_scores.is_empty(), "but no record is kept")
	press_overlay_button("Edit the level")
	await settle()
	check(creator.active and not creator.playing and battle.setup.is_empty(), "the map returns")
	press_panel_button("Play")
	press_overlay_button("Difficulty: Normal")
	press_overlay_button("Easy")
	check(battle.difficulty.id == "easy" and creator.playing, "it can be played at any level")
	battle.settings.change(&"difficulty", Settings.DEFAULT_DIFFICULTY)
	press_overlay_button("Edit the level")
	await settle()
	press_key(KEY_ESCAPE)
	press_overlay_button("Main menu")
	check(not creator.active and title() == "Totally Peaceful Visitors", "the menu closes it")


func test_creator_by_mouse() -> void:
	var creator := await start_level()
	var map := creator.map
	var from := map.to_screen(ship_place(0))
	click(MOUSE_BUTTON_LEFT, from)
	check(creator.kind == "ship" and creator.index == 0, "a click chooses a ship")
	check(ship_place(0) == Vector2(-140, 0), "without moving it")
	drag(from, from + Vector2(60, -40), true, MOUSE_BUTTON_LEFT)
	var wanted := map.to_world(from + Vector2(60, -40))
	check(ship_place(0).distance_to(wanted) < 0.2, "dragging moves it")
	check(Level.place(saved_level().ships[0]).distance_to(wanted) < 0.2, "and the file follows")
	drag(map.to_screen(ship_place(0)), from, true, MOUSE_BUTTON_LEFT)
	creator.undo()
	check(ship_place(0).distance_to(wanted) < 0.2, "each drag is one step to undo")
	click(MOUSE_BUTTON_RIGHT, map.to_screen(Vector2(-100, 60)))
	check(ship_place(0).distance_to(Vector2(-100, 60)) < 0.2, "the other button moves it at once")
	click(MOUSE_BUTTON_LEFT, map.to_screen(Vector2.ZERO))
	check(creator.kind == "body", "planets can be chosen too")
	click(MOUSE_BUTTON_LEFT, map.to_screen(Vector2(20, 100)))
	check(creator.kind == "", "and empty space chooses nothing")


func test_creator_by_keyboard() -> void:
	var creator := await start_level()
	press_key(KEY_E)
	check(creator.kind == "ship" and creator.index == 0, "a key steps through the ships")
	press_key(KEY_E)
	press_key(KEY_E)
	check(creator.kind == "body" and creator.index == 0, "then the planets")
	press_key(KEY_E)
	check(creator.kind == "ship" and creator.index == 0, "and around")
	creator.map.move_pointer(Vector2(-200, -100))
	var at := creator.map.to_world(creator.map.pointer())
	press_key(KEY_M)
	check(ship_place(0).distance_to(at) < 0.2, "a key moves the ship to the pointer")
	creator.map.move_pointer(Vector2(0, -80))
	press_key(KEY_F)
	check(absf(creator.level.data.ships[0].heading_degrees - 90.0) < 0.5, "another turns it")
	creator.map.move_pointer(Vector2(0, 80))
	creator.choose("", -1)
	press_key(KEY_ENTER)
	check(creator.kind == "ship" and "Kind Regards" in creator.panels._latest.text,
			"Enter chooses what is there and says so")
	press_key(KEY_T)
	check(title() == "Report" and "Enemy Second Notice, heavy cruiser" in battle.hud._overlay_text.text,
			"the report describes the level")
	press_key(KEY_ESCAPE)
	press_key(KEY_F1)
	check(title() == "How the level creator works", "help is one key away")
	press_key(KEY_ESCAPE)
	press_key(KEY_TAB)
	check(root.gui_get_focus_owner() == creator.panels._play, "Tab reaches the panels")
	press_key(KEY_ESCAPE)
	press_key(KEY_ESCAPE)
	check(title() == "Settings", "Escape opens the settings")
	battle.settings.change(&"text_scale", 1.2)
	battle.settings.change(&"text_scale", 1.0)


func test_creator_one_button() -> void:
	var creator := await start_level()
	press_panel_button("◆ Second Notice")
	check(creator.kind == "ship" and creator.index == 1, "the list chooses ships")
	press_panel_button("Move here")
	click(MOUSE_BUTTON_LEFT, creator.map.to_screen(Vector2(90, 90)))
	check(ship_place(1).distance_to(Vector2(90, 90)) < 0.2, "a click can move")
	press_panel_button("Turn here")
	click(MOUSE_BUTTON_LEFT, creator.map.to_screen(Vector2(0, 90)))
	check(absf(creator.level.data.ships[1].heading_degrees - 180.0) < 1.0, "or turn")
	press_panel_button("Select")
	press_panel_button("Zoom in")
	press_panel_button("Show all")


func test_creator_fields() -> void:
	var creator := await start_level()
	var data := func() -> Dictionary: return creator.level.data.ships[creator.index]
	press_panel_button("Add an enemy")
	check(title() == "Add an enemy", "the class is asked for")
	choose("Supply Station")
	check(creator.kind == "ship" and data.call()["class"] == "supply_station", "a station is added")
	check(creator.problem == "", "at a place where it can start: " + creator.problem)
	field("East").value = -40.0
	field("North").value = 5.0
	check(ship_place(creator.index) == Vector2(-40, 5), "numbers move it")
	check(data.call().movement == "orbit_left" and data.call().velocity[1] < 0.0, "it stays in orbit")
	pick(field("When the battle begins"), "In orbit, clockwise")
	check(data.call().velocity[1] > 0.0, "either way around")
	field("Facing, in degrees").value = 45.0
	check(data.call().heading_degrees == 45.0, "it can face anywhere")
	field("Arrives after seconds").value = 120.0
	check(data.call().arrives_at_seconds == 120.0, "it can come later")
	field("Arrives after seconds").value = 0.0
	check(not data.call().has("arrives_at_seconds"), "or not")
	pick(field("Class"), "Light Frigate")
	pick(field("Side"), "Yours")
	check(data.call()["class"] == "light_frigate" and data.call().side == "player", "it can be another ship")
	press_panel_button("Make a copy")
	check(creator.level.data.ships.size() == 4 and creator.problem == "", "copies fit in: " + creator.problem)
	press_panel_button("Remove")
	check(creator.level.data.ships.size() == 3 and creator.kind == "", "and can go")
	press_panel_button("Add a planet or moon")
	choose("Moon")
	check(creator.kind == "body" and creator.problem == "", "a moon finds a place: " + creator.problem)
	check(creator.space.bodies.size() == 2, "and shows")
	field("Size").value = 7.0
	field("Gravity").value = 0.8
	field("Reach of the boundary").value = 120.0
	check(field("Usual sizes").get_item_text(field("Usual sizes").selected) == "Your own", "it has its own size")
	pick(field("Usual sizes"), "Small moon")
	check(creator.level.data.bodies[1].radius == 4.0 and field("Size").value == 4.0, "or a usual one")
	check(saved_level() == JSON.parse_string(creator.level.text()), "every change is saved")
	for i in 20:
		creator.level.add_ship("enemy", "light_frigate", Vector2(100, 0))
	creator.changed()
	press_panel_button("Add an enemy")
	check(not battle.hud.is_blocking() and "room for" in creator.panels._latest.text, "fleets have a limit")


func test_creator_typing_stays_with_its_ship() -> void:
	var creator := await start_level()
	creator.choose("ship", 0)
	field("Name").grab_focus()
	type_text("Warm Welcome")
	click(MOUSE_BUTTON_LEFT, creator.map.to_screen(ship_place(1)))
	check(creator.level.data.ships[0].name == "Warm Welcome", "a new name applies on leaving the field")
	check(creator.level.data.ships[1].name == "Second Notice" and field("Name").text == "Second Notice",
			"and only to its own ship")
	field("East").get_line_edit().grab_focus()
	type_text("150")
	click(MOUSE_BUTTON_LEFT, creator.map.to_screen(ship_place(0)))
	check(ship_place(1).x == 150.0 and ship_place(0).x == -140.0, "so does a number: %s, %s"
			% [ship_place(0), ship_place(1)])
	field("Name").text = "Second Notice"
	field("Name").text_submitted.emit("Second Notice")
	check(creator.level.data.ships[0].name == "Warm Welcome" and field("Name").text == "Warm Welcome"
			and "already called" in creator.panels._latest.text, "names stay unique")


func test_creator_objectives() -> void:
	var creator := await start_level()
	var level := creator.level
	creator.add_ship("enemy", "supply_station")
	var station: String = level.data.ships[2].name
	press_panel_button("Goal and texts")
	var options := func(name: String) -> OptionButton: return battle.hud.window_content.find_children(
			"*", "OptionButton", true, false).filter(func(entry: OptionButton) -> bool: return entry.accessibility_name == name)[0]
	pick(options.call("Objective"), "Take one ship and hold it")
	check(level.data.objective.target == station, "stations are taken first: " + str(level.data.objective))
	check(level.data.goal == "Take %s and hold it." % station, "the goal follows: " + level.data.goal)
	pick(options.call("Which ship"), "Second Notice")
	check(level.data.objective.target == "Second Notice" and creator.problem == "", "another can be chosen")
	battle.hud.close_window()
	level.rename_ship(1, "Loose Change")
	creator.changed()
	check(level.data.objective.target == "Loose Change" and "Loose Change" in level.data.briefing
			and creator.problem == "", "a new name changes everything about it")
	level.set_text("goal", "Mind the step.")
	level.remove_ship(1)
	creator.changed()
	check(level.data.objective.target == station and creator.problem == "", "a lost target is replaced")
	check(level.data.goal == "Mind the step.", "texts that somebody wrote stay")
	for type: String in Level.OBJECTIVES:
		level.set_objective(type)
		creator.changed()
		check(creator.problem == "", "%s works: %s" % [type, creator.problem])
		creator.panels.show_level_settings()
	var briefing: TextEdit = battle.hud.window_content.find_children("*", "TextEdit", true, false)[0]
	briefing.grab_focus()
	type_text("Be polite.")
	press_key(KEY_ENTER)
	await process_frame
	check(level.data.briefing == "Be polite.\n" and saved_level().briefing == "Be polite.\n",
			"a briefing can have lines: " + level.data.briefing)
	press_key(KEY_TAB)
	await process_frame
	check(not briefing.has_focus() and level.data.briefing == "Be polite.\n", "Tab leaves the briefing")
	briefing.text = "a".repeat(3000)
	briefing.text_changed.emit()
	check(briefing.text.length() == Level.LONGEST_BRIEFING, "and it has a longest length")
	briefing.text = "Too late."
	creator.close()
	await process_frame
	check(creator.level == null, "a level that is closed takes no more changes")
	creator = await start_level()
	level = creator.level
	creator.panels.show_level_settings()
	pick(options.call("Objective"), "Protect one ship for a while")
	for spin: SpinBox in battle.hud.window_content.find_children("*", "SpinBox", true, false):
		spin.value = 5.0
	check(level.data.objective.until_seconds == 300.0, "minutes are stored as seconds")


func test_creator_undo() -> void:
	var creator := await start_level()
	var first := creator.level.text()
	check(not creator.level.can_undo() and creator.panels._undo.disabled, "nothing to undo yet")
	creator.choose("ship", 0)
	for degrees in 5:
		field("Facing, in degrees").value = degrees + 1.0
	creator.level.finish_change()
	field("Facing, in degrees").value = 90.0
	creator.remove_chosen()
	creator.add_ship("player", "light_frigate")
	var last := creator.level.text()
	for i in 4:
		creator.undo()
	check(creator.level.text() == first and not creator.level.can_undo(), "undo leads back to the start")
	for i in 4:
		creator.redo()
	check(creator.level.text() == last and not creator.level.can_redo(), "redo leads forward again")
	creator.undo()
	check(saved_level() == JSON.parse_string(creator.level.text()), "the file follows")
	creator.undo()
	creator.level.set_side(0, "enemy")
	check(not creator.level.can_redo(), "a new change ends the old future")


func test_creator_explains_problems() -> void:
	var creator := await start_level()
	creator.choose("ship", 0)
	creator.move_chosen(Vector2(900, 0))
	check("outside the boundary" in creator.panels._status.text, "a lost ship: " + creator.panels._status.text)
	press_panel_button("Play")
	check(not creator.playing and "Not ready" in creator.panels._latest.text, "the level cannot be played")
	press_panel_button("Trial battles")
	check(not battle.hud.is_blocking(), "or tried")
	creator.remove_chosen()
	check("ship that can move" in creator.problem, "nobody to play: " + creator.problem)
	creator.choose("body", 0)
	creator.remove_chosen()
	check("bodies" in creator.problem, "nothing to fight over: " + creator.problem)
	creator.map.reset()
	await settle()
	creator.show_menu()
	check("Not ready to play" in window_labels(), "the list says so too: " + window_labels())
	press_overlay_button("Untitled")
	check("Play" not in window_choices() and "Edit" in window_choices(), "it can only be edited")


func test_creator_copies_challenges() -> void:
	for entry: Array in battle.list_battles():
		battle.creator.show_menu()
		press_overlay_button("New level")
		press_overlay_button("Copy of %s" % entry[1])
		await settle()
		var creator := battle.creator
		check(creator.problem == "", "%s can be played: %s" % [entry[1], creator.problem])
		battle.sim.start(battle.data_dir, entry[0], 5, "normal")
		var original := battle.sim.get_ships()
		check(battle.sim.start_level(battle.data_dir, creator.level.text(), 5, "normal") == "", "it starts")
		check(battle.sim.get_ships() == original, "with every ship as it was in %s" % entry[1])


func test_creator_withdrawal() -> void:
	var read := func(file: String) -> Level:
		return Level.parse(battle.creator.tools, battle.creator.guide, FileAccess.get_file_as_string(
				battle.data_dir.path_join("scenarios/%s.json" % file)))
	battle.creator.show_menu()  # Reads the limits and the ship classes.
	var raid: Level = read.call("stern_letter")
	check(raid.must_withdraw(), "a copy of a raid is still a raid")
	raid.set_objective("defeat")
	check(raid.must_withdraw(), "also with another objective")
	raid.set_must_withdraw(false)
	check(not raid.must_withdraw() and not raid.data.objective.has("withdraw"), "until someone changes it")
	raid.undo()
	check(raid.must_withdraw(), "which can be undone")
	check(not read.call("opening_remarks").must_withdraw(), "other battles end on the spot")


func test_numbers_match_cards() -> void:
	start_survival()
	choose("Let in")
	var own: Array[int] = battle.hud.card_ships()
	for i in own.size():
		check(battle.tag(own[i]) == str(i + 1), "the map numbers ships like their cards and keys")
	check(not battle.ships[own.back()].can_maneuver, "stations come last")


func test_creator_list() -> void:
	var creator := await start_level()
	await start_level()
	check(creator.list_files() == ["untitled", "untitled_2"], "files have names of their own: %s"
			% str(creator.list_files()))
	creator.level.set_text("title", "Über/..\\Level?")
	creator.changed()
	press_panel_button("Done")
	press_overlay_button("Über/..\\Level?")
	press_overlay_button("Make a copy")
	check(creator.file == "ber_level_copy" and title() == "Über/..\\Level?, copy", "odd titles make plain files: "
			+ creator.file)
	press_overlay_button("Delete")
	check(title().begins_with("Delete "), "deleting asks first")  # Going on would fill the real trash.
	press_overlay_button("Back")
	press_overlay_button("Play")
	check(battle.setup.title == "Über/..\\Level?, copy", "levels can be played from the list")


func test_creator_damaged_files() -> void:
	var creator := battle.creator
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(creator.save_dir))
	var bad := {nonsense = "hello", empty = "", list = "[]", wrong = '{"bodies": 3, "ships": {}}',
			crowd = JSON.stringify({bodies = [], ships = range(5000)}),
			odd = '{"title": 7, "bodies": [4, {"position": "x", "mu": null}], "ships": [null, {"class": "ark"}, '
			+ '{"class": "heavy_cruiser", "position": [1], "velocity": {}, "name": {}}], "objective": [], "script": 5}'}
	for name: String in bad:
		FileAccess.open(creator._path(name), FileAccess.WRITE).store_string(bad[name])
	battle.hud.show_menu()
	creator.show_menu()
	for name: String in ["nonsense", "empty", "list", "wrong", "crowd"]:
		check("%s.json is not a level." % name in window_labels(), "%s is not a level" % name)
	press_overlay_button("7.0")
	press_overlay_button("Edit")
	await settle()
	check(creator.active and creator.problem != "", "half a level can be opened and mended: " + creator.problem)
	press_key(KEY_E)
	await settle()
	creator.show_menu()


func test_creator_trials() -> void:
	var creator := await start_level()
	creator.guide.trial_battles = 2
	press_panel_button("Trial battles")
	for i in 12:
		await process_frame
	check("fought it 2 times, with the enemy on Normal" in battle.hud._overlay_text.text, "trials give a result: "
			+ battle.hud._overlay_text.text)
	press_overlay_button("Close")
	press_panel_button("Trial battles")
	press_overlay_button("Close")
	for i in 12:
		await process_frame
	check(not battle.hud.is_blocking(), "closing the window stops them")


func test_creator_orbits() -> void:
	var creator := await start_level()
	creator.add_ship("player", "supply_station")
	creator.move_chosen(Vector2(-45, 0))
	creator.choose("body", 0)
	creator.move_chosen(Vector2(10, 0))
	var station: Dictionary = creator.level.data.ships[2]
	var speed := Vector2(station.velocity[0], station.velocity[1])
	check(absf(speed.length() - sqrt(3.0 / 55.0)) < 1e-4, "a moved planet changes the orbits around it")
	press_panel_button("Play")
	press_overlay_button("Begin")
	battle.paused = true
	var from: float = battle.ships[2].position.distance_to(Vector2(10, 0))
	run_battle(200.0)
	check(absf(battle.ships[2].position.distance_to(Vector2(10, 0)) - from) < 8.0, "the station stays up")


func test_creator_text_fits() -> void:
	var creator := await start_level()
	creator.add_ship("player", "supply_station")
	creator.level.set_objective("protect")
	creator.changed()
	for text_size: float in [0.8, 1.0, 1.5, 2.0]:
		battle.settings.change(&"text_scale", text_size)
		for item: Array in [["ship", 0], ["body", 0]]:
			creator.choose(item[0], item[1])
			creator.panels.announce("Something has happened.")
			await settle()
			check(find_clipped(creator.panels).is_empty(), "the panels fit at %d%%: %s" % [
					roundi(100 * text_size), find_clipped(creator.panels)])
			check(not creator.panels._left.get_global_rect().intersects(
					creator.panels._message.get_global_rect()), "nothing covers the list")
			for control in creator.panels.find_children("*", "Control", true, false):
				if control is Button or control is LineEdit or control is OptionButton:
					check(control.accessibility_name != "" or (control is Button and control.text != ""),
							"%s has a name" % control.get_path())
		for open: Callable in [creator.panels.show_level_settings, creator.panels.show_report,
				creator.panels.show_help, creator.panels._show_add_ship.bind("enemy"),
				creator.panels._show_add_body]:
			open.call()
			await settle()
			check(find_clipped(battle.hud._overlay).is_empty(), "%s fits at %d%%: %s" % [title(),
					roundi(100 * text_size), find_clipped(battle.hud._overlay)])
		battle.hud.close_window()
	creator.show_menu()
	await settle()
	check(find_clipped(battle.hud._overlay).is_empty(), "the list fits")
	battle.settings.change(&"text_scale", 1.0)
