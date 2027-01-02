class_name BattleView
extends Node
## Runs the battle and turns input into orders. It holds no game rules: orders go to the
## simulation, which accepts or refuses them.

const SPEEDS: Array[float] = [0.25, 0.5, 1.0, 2.0, 4.0]
const ZOOM_STEP := 1.15
## The scenario that teaches the game.
const TUTORIAL := "tutorial"
## Events that pause the battle if the player asks for that.
const PAUSE_EVENTS: Array[String] = ["arrived", "disabled", "destroyed", "party_won", "party_lost",
		"surrendered", "mutiny_lost", "scuttled"]
## The same, but only for the player's own ships.
const OWN_PAUSE_EVENTS: Array[String] = ["gauge_failed", "air_lost", "wavering", "mutiny"]
const PREDICTION_SECONDS := 300.0
const PREDICTION_INTERVAL := 0.25
## Shorter right-drags count as a click.
const DRAG_PIXELS := 12.0
const WAYPOINT_PIXELS := 40.0
## A stroke that begins this close to a ship begins at the ship, in map units.
const BESIDE_SHIP := 40.0
const PICK_PIXELS := 30.0

var settings := Settings.new()
var sim: BattleSim
var setup: Dictionary
## Every difficulty from easiest to hardest, and the one this battle uses.
var difficulties: Array
var difficulty: Dictionary
var state: Dictionary
var ships: Array
## The player's ships that receive orders.
var selected: Array[int] = []
## The enemy shown in the target panel, or -1.
var focus := -1
var paused := true
var speed := 1.0
var engage_range := 50.0
## Share of the fighters aboard that the next launch sends.
var launch_share := 0.5
## Predicted path of every ship.
var paths: Array = []
## The course being drawn, in simulation units.
var drawn_path := PackedVector2Array()

## What the select button does on the map, so that one button is enough to play: "select", "move",
## "attack", "waypoint" or "face". All but waypoints go back to "select" after one order.
var click_mode := "select"

## Lessons for the player, or null outside the tutorial.
var tutorial: Tutorial

var _drawing := false
## Whether the result of this battle has been shown.
var _is_over := false
var _draw_start := Vector2.ZERO
var _prediction_age := 0.0
var _seed := 0
## File name of the current battle in data/scenarios, without the extension.
var scenario := "supply_station"

## During development the data folder sits beside the client folder. Tests replace it.
var data_dir := ProjectSettings.globalize_path("res://").path_join("../data").simplify_path()

@onready var map: BattleMap = $Map
@onready var hud: Hud = $Layer/Hud
var campaign: CampaignView
var survival: SurvivalView
var creator: LevelCreator


## Runs before the map and the panels start, and they need all of these.
func _enter_tree() -> void:
	settings.load_saved()
	campaign = $Campaign
	survival = $Survival
	creator = $Creator
	$Map.battle = self
	$Layer/Hud.battle = self


func _ready() -> void:
	hud.show_menu()


## Puts the battle away, so that menus have an empty map behind them.
func close_battle() -> void:
	paused = true
	setup = {}
	state = {}
	ships = []
	paths = []
	selected.clear()
	focus = -1
	tutorial = null
	set_click_mode("select")
	difficulties = BattleSim.new().list_difficulties(data_dir)
	difficulty = _find_difficulty(settings.difficulty)


func start_tutorial() -> void:
	choose_battle(TUTORIAL)


func _find_difficulty(id: String) -> Dictionary:
	for wanted: String in [id, Settings.DEFAULT_DIFFICULTY]:
		for entry: Dictionary in difficulties:
			if entry.id == wanted:
				return entry
	return {} if difficulties.is_empty() else difficulties[0]


## Starts the same battle again at another difficulty, or from a menu, uses it for the next one.
func choose_difficulty(id: String) -> void:
	settings.change(&"difficulty", id)
	if setup.is_empty():
		hud.show_battles()
	else:
		new_battle(_seed)


func new_battle(battle_seed: int) -> void:
	_seed = battle_seed
	sim = BattleSim.new()
	difficulties = sim.list_difficulties(data_dir)
	# A run of survival in waves keeps the level it began with.
	difficulty = _find_difficulty(survival.state.get("difficulty", settings.difficulty)
			if survival.fighting else settings.difficulty)
	if scenario == TUTORIAL and is_separate() and not difficulties.is_empty():
		difficulty = difficulties[0]  # Lessons should not depend on the player's usual level.
	var level: String = difficulty.get("id", "")
	var error := ""
	if campaign.fighting:
		error = sim.start_campaign_battle(data_dir, campaign.sim, level)
	elif survival.endless:
		error = sim.start_endless(data_dir, survival.place, battle_seed, level)
	elif survival.fighting:
		error = sim.start_survival_battle(data_dir, survival.sim, level)
	elif creator.playing:
		error = sim.start_level(data_dir, creator.level.text(), battle_seed, level)
	else:
		error = sim.start(data_dir, scenario, battle_seed, level)
	if error != "":
		printerr(error)
		close_battle()
		hud.show_error(error)
		return
	setup = sim.get_setup()
	_is_over = false
	paused = true
	speed = 1.0
	# Numbers from the last battle mean other ships here, or none.
	selected.clear()
	focus = -1
	set_click_mode("select")
	_refresh()
	select([_player_ships()[0]])
	map.reset()
	var lessons: Array = _read_scenario(scenario).get("tutorial", []) if is_separate() else []
	tutorial = null if lessons.is_empty() else Tutorial.new(self, lessons)
	if tutorial != null:
		tutorial.begin()
	hud.show_briefing()


## Whether this battle comes from the files of the game, and not from a campaign, a run of survival or
## the level creator.
func is_separate() -> bool:
	return not campaign.fighting and not survival.fighting and not creator.playing


func replay() -> void:
	new_battle(_seed)


func _read_scenario(file: String) -> Dictionary:
	var data: Variant = JSON.parse_string(FileAccess.get_file_as_string(
			data_dir.path_join("scenarios").path_join(file + ".json")))
	return data if data is Dictionary else {}


## Every challenge, as [file name, title, goal, order, group], in the order the files ask for. Battles without an
## objective are only for tests.
func list_battles() -> Array:
	var result: Array = []
	for file in DirAccess.get_files_at(data_dir.path_join("scenarios")):
		if file.get_extension() != "json":
			continue
		var data := _read_scenario(file.get_basename())
		if data.has("objective") and not data.has("tutorial"):
			result.append([file.get_basename(), data.get("title", file.get_basename()), data.get("goal", ""),
					data.get("menu_order", INF), data.get("group", "Other")])
	result.sort_custom(func(a: Array, b: Array) -> bool:
		return a[3] < b[3] if a[3] != b[3] else a[1] < b[1])
	return result


## The player's best result in a challenge at the hardest level they have won, or at the hardest one
## they have tried. Empty if there is none.
func best_result(file: String) -> String:
	var text := ""
	var won := false
	for level: Dictionary in difficulties:  # From easiest to hardest.
		var score: float = settings.best_score(file, level.id)
		if is_nan(score) or (won and roundi(score) <= 0):
			continue
		won = roundi(score) > 0
		text = "Best: %+d on %s%s" % [roundi(score), level.name, "" if won else ", not won yet"]
	return text


func choose_battle(file: String) -> void:
	scenario = file
	new_battle(int(Time.get_unix_time_from_system()))


func _process(delta: float) -> void:
	if setup.is_empty():
		map.queue_redraw()
		hud.refresh()
		return
	# Orders can end a battle too, such as a surrender while it is paused.
	if state.finished and not _is_over:
		_finish()
	elif not paused and not state.finished:
		var objective_before: String = state.objective_status
		var events := sim.advance(delta * speed * setup.pace)
		_refresh()
		for event: Dictionary in events:
			map.show_event(event)
			hud.log_event(event)
			if settings.pause_on_events and (event.kind in PAUSE_EVENTS
					or (event.kind in OWN_PAUSE_EVENTS and not ships[event.ship].enemy)):
				paused = true
		var news: bool = survival.just_cleared() if survival.fighting \
				else state.objective_status != objective_before and not state.finished
		var coming := survival.announcement()
		if coming != "":
			hud.log_news(coming)
			news = true
		elif news:
			hud.log_objective()
		if news:
			if settings.pause_on_events:
				paused = true
			if state.can_end:
				hud.show_decided()
		if state.finished:
			_finish()
	if tutorial != null:
		tutorial.update()
	_prediction_age += delta
	if _prediction_age > PREDICTION_INTERVAL:
		update_predictions()
	map.queue_redraw()
	hud.refresh()


## Ends a wave whose visitors are all beaten, although there would be time to go on.
func end_visit() -> void:
	if survival.is_cleared():
		paused = true
		_finish()


func _finish() -> void:
	_is_over = true
	if survival.fighting:
		survival.finish_battle()
		return
	if tutorial != null and state.objective_status == "met":
		settings.change(&"tutorial_done", true)
	if tutorial == null and is_separate():
		settings.record_score(scenario, difficulty.id, state.score)
	hud.show_result()


func _refresh() -> void:
	state = sim.get_state()
	ships = sim.get_ships()
	selected = selected.filter(func(i: int) -> bool: return ships[i].status == "active")
	if focus >= 0 and ships[focus].status in ["destroyed", "departed", "not_arrived"]:
		focus = -1


func update_predictions() -> void:
	_prediction_age = 0.0
	paths = sim.predict_paths(PREDICTION_SECONDS)


## How far a ship can shoot with its longest guns.
static func reach(ship: Dictionary) -> float:
	var longest := 0.0
	for battery: Dictionary in ship.batteries:
		longest = maxf(longest, battery.range)
	return longest


## The short name of a ship, as on the map: its number, with a ◆ for enemies. The player's ships are
## numbered like their cards and their keys.
func tag(index: int) -> String:
	if not ships[index].enemy:
		return str(own_ships().find(index) + 1)
	var number := 0
	for i in index + 1:
		if ships[i].enemy == ships[index].enemy:
			number += 1
	return "◆%d" % number


## The player's ships in the order of their numbers. Stations come last, so that the first numbers
## belong to ships that can be sent somewhere.
func own_ships() -> Array:
	var own := range(ships.size()).filter(func(i: int) -> bool: return not ships[i].enemy)
	return own.filter(func(i: int) -> bool: return ships[i].can_maneuver) \
			+ own.filter(func(i: int) -> bool: return not ships[i].can_maneuver)


## The tags of every selected ship, such as "1, 3".
func selected_tags() -> String:
	var numbers := selected.duplicate()
	numbers.sort()
	return ", ".join(numbers.map(tag))


func _player_ships() -> Array[int]:
	var result: Array[int] = []
	for i in ships.size():
		# Stations take part but cannot be sent anywhere, so they are only selected one at a time.
		if not ships[i].enemy and ships[i].can_maneuver:
			result.append(i)
	return result


func select(new_selection: Array[int], add := false) -> void:
	if new_selection.size() == 1 and ships[new_selection[0]].status != "active":
		# Keeps the selection, or the next order would silently go to nobody.
		var ship: Dictionary = ships[new_selection[0]]
		hud.announce("%s (%s) cannot take orders: %s" % [ship.name, tag(new_selection[0]),
				ship.status.replace("_", " ")])
		return
	if not add:
		selected.clear()
	for ship in new_selection:
		if add and ship in selected:
			selected.erase(ship)
		elif ships[ship].status == "active" and ship not in selected:
			selected.append(ship)
	update_predictions()


## Gives the same order to every selected ship and reports any refusal.
func order(give: Callable) -> void:
	if not _has_selection():
		return
	for ship in selected:
		var refusal: String = give.call(ship)
		if refusal != "":
			hud.log_line("%s (%s): %s" % [ships[ship].name, tag(ship), refusal])
	_refresh()
	update_predictions()


## Whether there is a ship to give orders to. Says so if not, because nothing else would happen.
func _has_selection() -> bool:
	if selected.is_empty():
		hud.announce("Select one of your ships first")
	return not selected.is_empty()


## The same for orders that need an enemy.
func _has_focus() -> bool:
	if focus < 0:
		hud.announce("Choose an enemy first, with %s or by selecting it on the map"
				% settings.input_name("next_target"))
	return focus >= 0


## Attacks an enemy. Ships go alongside a disabled one instead, because attacking it once more would
## destroy it, and a prize or a whole mission with it.
func engage(target: int) -> void:
	focus = target
	if ships[target].status == "disabled":
		if _has_selection():
			hud.announce("%s is disabled. Coming alongside instead of firing. To destroy it, use "
					% ships[target].name + "Finish off (%s)" % settings.input_name("finish_off"))
			close_in()
		return
	_fire_on(target)


## Destroys a disabled enemy. Nothing else the player can order does.
func finish_off(target: int) -> void:
	focus = target
	_fire_on(target)


## Whether destroying a ship would lose the objective.
func is_needed_whole(target: int) -> bool:
	return setup.objective.get("type", "") == "take" and setup.objective.target == target \
			and state.objective_status != "met"


func _fire_on(target: int) -> void:
	order(func(ship: int) -> String:
		var refusal: String = sim.set_target(ship, target)
		return refusal if refusal != "" else sim.hold_range(ship, target, engage_range))


## Sends every selected ship out of reach of the enemy until it has its power back.
func pull_back() -> void:
	order(func(ship: int) -> String: return sim.pull_back(ship))


## The same for one ship, whatever is selected.
func pull_back_ship(ship: int) -> void:
	var refusal: String = sim.pull_back(ship)
	if refusal != "":
		hud.log_line("%s: %s" % [ships[ship].name, refusal])
	_refresh()
	update_predictions()


func leave() -> void:
	if state.can_end:
		end_battle()
		return
	order(func(ship: int) -> String:
		sim.recall_fighters(ship)  # Refused if none are out, which is fine here.
		return sim.leave(ship))


## Ends a battle that is decided. _process() then shows the result.
func end_battle() -> void:
	var refusal: String = sim.end_battle()
	if refusal != "":
		hud.announce(refusal)
	_refresh()


func launch(target: int) -> void:
	order(func(ship: int) -> String:
		return sim.launch_fighters(ship, target if target >= 0 else ship, launch_share))


## Sets what the crews of the selected ships repair first. "" lets them decide.
func order_repairs(gauge: String) -> void:
	order(func(ship: int) -> String:
		# Stations have no engines. Skipping them lets one order serve a mixed group.
		return "" if gauge != "" and not ships[ship].gauges.has(gauge) else sim.set_repairs(ship, gauge))


## Steps through what the selected ships can repair.
func cycle_repairs() -> void:
	if not _has_selection():
		return
	var choices: Array = [""] + Hud.MACHINES.filter(
			func(machine: String) -> bool: return ships[selected[0]].gauges.has(machine))
	var next: String = choices[(choices.find(ships[selected[0]].repairs) + 1) % choices.size()]
	order_repairs(next)
	hud.announce("Repairs: %s" % ("the crew decides" if next == "" else "the %s first" % next))


## Turns part of the crews of the selected ships into defenders.
func arm_crew() -> void:
	order(func(ship: int) -> String:
		var refusal: String = sim.arm_crew(ship)
		if refusal == "":
			hud.log_line("%s arms part of its crew" % ships[ship].name)
		return refusal)


## Sends the defenders of every selected ship that has a mutiny against it.
func quell_mutiny() -> void:
	var has_mutiny := func(ship: int) -> bool: return ships[ship].unrest == "mutiny"
	var any := selected.any(has_mutiny)
	order(func(ship: int) -> String:
		return "" if any and not has_mutiny.call(ship) else sim.quell_mutiny(ship))


## Decides for every selected ship whether it spares enemies that have surrendered.
func toggle_quarter() -> void:
	if not _has_selection():
		return
	var give: bool = not ships[selected[0]].quarter
	order(func(ship: int) -> String: return sim.set_quarter(ship, give))
	hud.announce("Quarter: ships that surrender are spared" if give
			else "No quarter: guns keep firing on ships that surrender")


func surrender() -> void:
	order(func(ship: int) -> String: return sim.surrender(ship))


func toggle_pause() -> void:
	if not hud.is_blocking():
		paused = not paused


## Ship under a screen position, or -1.
func ship_at(screen: Vector2) -> int:
	var best := -1
	var best_distance := PICK_PIXELS
	for i in ships.size():
		if ships[i].status in ["destroyed", "departed", "not_arrived"]:
			continue
		var distance := map.distance_to_ship(screen, ships[i])
		if distance < best_distance:
			best = i
			best_distance = distance
	return best


func _unhandled_input(event: InputEvent) -> void:
	if setup.is_empty():
		return  # Another map or a menu is open. See CampaignView and LevelCreator.
	if hud.is_blocking():
		if _drawing:  # Waypoints stay, so that help can be read halfway through placing them.
			_cancel_drawing()
		return
	if event is InputEventMouseMotion:
		map.hide_pointer()
		if settings.is_held("map_pan") and not _drawing:
			map.pan(event.relative)
		elif _drawing:
			_extend_path(event.position)
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_WHEEL_UP:
		if event.pressed:
			map.zoom_at(event.position, ZOOM_STEP)
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
		if event.pressed:
			map.zoom_at(event.position, 1.0 / ZOOM_STEP)
	elif (event is InputEventMouseButton or event is InputEventKey) and not event.is_echo():
		_on_action(settings.action_for(event), event)


## Does what the player bound to an input. Every action works from any key or mouse button.
func _on_action(action: String, event: InputEvent) -> void:
	if action == "map_order" or (action == "map_select" and click_mode in ["move", "attack"]):
		var hit := ship_at(pointer(event))
		if event.is_pressed() and action == "map_select" and hit >= 0 and not ships[hit].enemy:
			_select_at(pointer(event), event.shift_pressed or settings.click_adds)
		elif event.is_pressed() and click_mode == "attack" and hit < 0:
			hud.announce("Nothing to attack there. Choose a ship marked ◆")
		elif event.is_pressed():
			_begin_order(pointer(event))
		elif _drawing:
			_finish_path(pointer(event))
		return
	if not event.is_pressed():
		return
	if action == "map_select" and click_mode == "waypoint":
		action = "add_waypoint"
	elif action == "map_select" and click_mode == "face":
		action = "face"
	match action:
		"map_select", "pointer_select":
			_select_at(pointer(event), event.shift_pressed or settings.click_adds)
		"pause":
			toggle_pause()
		"slower":
			change_speed(-1)
		"faster":
			change_speed(1)
		"report":
			hud.show_report()
		"help":
			hud.show_help()
		"messages":
			hud.show_messages()
		"hide_panels":
			hud.toggle_panels()
		"next_target":
			cycle_target(1)
		"previous_target":
			cycle_target(-1)
		"engage":
			if _has_focus():
				engage(focus)
		"close_in":
			if _has_focus():
				close_in()
		"board":
			if _has_focus() and _has_selection():
				hud.send_party()
		"finish_off":
			if _has_focus() and _has_selection():
				hud.ask_finish_off()
		"pull_back":
			pull_back()
		"orbit":
			order_orbit()
		"face":
			face_pointer(pointer(event))
		"free_guns":
			order(func(ship: int) -> String: return sim.set_facing(ship, null))
		"clear":
			order(func(ship: int) -> String: return sim.clear_order(ship))
		"leave":
			leave()
		"launch":
			launch(focus)
		"recall":
			order(func(ship: int) -> String: return sim.recall_fighters(ship))
		"repairs":
			cycle_repairs()
		"arm_crew":
			arm_crew()
		"quell_mutiny":
			quell_mutiny()
		"quarter":
			toggle_quarter()
		"surrender":
			if _has_selection():
				hud.ask_surrender()
		"set_course":
			var hit := ship_at(pointer(event))
			if hit >= 0 and ships[hit].enemy:
				engage(hit)
			elif _has_selection():
				drawn_path.append(map.to_world(pointer(event)))
				follow_waypoints()
		"add_waypoint":
			if _has_selection():
				drawn_path.append(map.to_world(pointer(event)))
		"reset_view":
			map.reset()
		"zoom_in":
			map.zoom_at(pointer(event), ZOOM_STEP)
		"zoom_out":
			map.zoom_at(pointer(event), 1.0 / ZOOM_STEP)
		"fleet":
			select_all()
		_:
			if action.begins_with("ship_"):
				var number := int(action.trim_prefix("ship_")) - 1
				var own := hud.card_ships()
				if number < own.size():
					select([own[number]], event.shift_pressed or settings.click_adds)


## Where an order points: at the mouse event, or else at the keyboard pointer or the mouse.
func pointer(event: InputEvent = null) -> Vector2:
	return event.position if event is InputEventMouseButton else map.pointer()


func change_speed(steps: int) -> void:
	speed = SPEEDS[clampi(SPEEDS.find(speed) + steps, 0, SPEEDS.size() - 1)]


## Shows the next enemy that can be seen, so targets can be chosen without pointing.
func cycle_target(direction: int) -> void:
	var enemies: Array[int] = []
	for i in ships.size():
		if ships[i].enemy and ships[i].status not in ["destroyed", "departed", "not_arrived"]:
			enemies.append(i)
	if enemies.is_empty():
		return
	var at := enemies.find(focus)
	focus = enemies[0 if at < 0 else posmod(at + direction, enemies.size())]
	hud.announce("Target: %s" % hud.describe_ship(focus))


func _select_at(screen: Vector2, add: bool) -> void:
	var hit := ship_at(screen)
	if hit < 0:
		focus = -1
	elif ships[hit].enemy:
		focus = hit
	else:
		select([hit], add)


func set_click_mode(mode: String) -> void:
	click_mode = mode
	_cancel_drawing()


## For buttons: asks for a click on the map, or takes the question back.
func ask_for_click(mode: String) -> void:
	set_click_mode("select" if click_mode == mode or not _has_selection() else mode)


## Attacks the enemy in the target panel, or asks for one. Never one that is disabled, because only
## Finish off destroys those.
func attack() -> void:
	if can_attack_focus() and _has_selection():
		engage(focus)
	else:
		ask_for_click("attack")


func can_attack_focus() -> bool:
	return focus >= 0 and ships[focus].status != "disabled"


## Takes whatever step towards boarding is possible now: sends a party, or moves closer.
func board() -> void:
	if not _has_focus() or not _has_selection():
		return
	if selected.any(func(ship: int) -> bool: return sim.check_boarding(ship, focus) == ""):
		hud.send_party()
	else:
		close_in()


## What a click at a screen position would do, as lines of text. Empty if nothing.
func click_hint(screen: Vector2) -> Array[String]:
	var hit := ship_at(screen)
	var select_click := settings.press_name("map_select")
	var order_click := select_click if click_mode in ["move", "attack"] \
			else settings.press_name("map_order")
	var lines: Array[String] = []
	if hit >= 0:
		lines.append("%s  %s, %s" % [tag(hit), ships[hit].name, NewsText.ship_class(ships[hit]["class"])])
		if not ships[hit].enemy:
			lines.append("Selected" if hit in selected else "%s: select" % select_click)
			return lines
	if selected.is_empty():
		if hit >= 0:
			lines.append("Select one of your ships to attack it")
		return lines
	var who := selected_tags()
	if click_mode == "waypoint":
		lines.append("%s: add a waypoint for %s" % [select_click, who])
	elif click_mode == "face":
		lines.append("%s: turn %s this way" % [select_click, who])
	elif hit >= 0:
		lines.append("%s: %s with %s" % [order_click,
				"come alongside" if ships[hit].status == "disabled" else "attack", who])
	elif click_mode == "attack":
		lines.append("Choose a ship marked ◆")
	elif not sim.is_inside(map.to_world(screen)):
		lines.append("%s: withdraw %s from the battle" % [order_click, who])
	else:
		lines.append("%s: move %s here" % [order_click, who])
	return lines


func follow_waypoints() -> void:
	if not drawn_path.is_empty() and not selected.is_empty():
		_give_course(drawn_path.duplicate(), null)
		set_click_mode("select")


func select_all() -> void:
	select(_player_ships())


func _cancel_drawing() -> void:
	_drawing = false
	drawn_path = PackedVector2Array()


## Stops a course being drawn, or a button waiting for a click. Returns whether there was one.
func cancel_course() -> bool:
	var had_course := not drawn_path.is_empty() or click_mode != "select"
	set_click_mode("select")
	return had_course


func _begin_order(screen: Vector2) -> void:
	if not _has_selection():
		return
	var hit := ship_at(screen)
	if hit >= 0 and ships[hit].enemy:
		engage(hit)
		set_click_mode("select")
		return
	_drawing = true
	_draw_start = screen
	drawn_path = PackedVector2Array([map.to_world(screen)])


func _extend_path(screen: Vector2) -> void:
	var last := map.to_screen(drawn_path[-1])
	if last.distance_to(screen) > WAYPOINT_PIXELS:
		drawn_path.append(map.to_world(screen))


func _finish_path(screen: Vector2) -> void:
	var end := map.to_world(screen)
	var path := PackedVector2Array([end])
	var heading: Variant = null
	var is_stroke := _draw_start.distance_to(screen) > DRAG_PIXELS
	if is_stroke:
		path = drawn_path.duplicate()
		# Takes the place of a point just before it. A hand that slips while letting go would otherwise
		# turn the ship around.
		if path.size() > 1 and map.to_screen(path[-1]).distance_to(screen) < WAYPOINT_PIXELS / 2.0:
			path[-1] = end
		else:
			path.append(end)
		# The end of the stroke sets the final facing.
		heading = (path[-1] - path[-2]).angle()
	_give_course(path, heading, is_stroke)
	set_click_mode("select")


## The part of a stroke that is still ahead of a ship. A stroke that begins beside a ship means "from
## here on", so nobody should fly back to its first point.
static func ahead_of(ship: Vector2, stroke: PackedVector2Array) -> PackedVector2Array:
	if ship.distance_to(stroke[0]) > BESIDE_SHIP:
		return stroke
	var first := 0
	while first + 1 < stroke.size() \
			and ship.distance_to(stroke[first + 1]) <= ship.distance_to(stroke[first]):
		first += 1
	if first + 1 < stroke.size() \
			and ship.distance_to(stroke[first]) <= stroke[first].distance_to(stroke[first + 1]):
		first += 1
	return stroke.slice(first)


func _give_course(path: PackedVector2Array, heading: Variant, is_stroke := false) -> void:
	_cancel_drawing()
	# Keep ships in formation instead of stacking them on one point.
	var center := Vector2.ZERO
	for ship in selected:
		center += ships[ship].position / selected.size()
	order(func(ship: int) -> String:
		var offset: Vector2 = (ships[ship].position - center).limit_length(30.0)
		var own_path := PackedVector2Array()
		for point in path:
			# Spacing must not push a ship over the boundary when the drawn path stays inside.
			var spread := not sim.is_inside(point) or sim.is_inside(point + offset)
			own_path.append(point + offset if spread else point)
		if is_stroke:
			own_path = ahead_of(ships[ship].position, own_path)
		return sim.set_course(ship, own_path, heading))


func order_orbit() -> void:
	order(func(ship: int) -> String:
		return sim.hold_orbit(ship))


func close_in() -> void:
	var target := focus
	order(func(ship: int) -> String:
		sim.set_target(ship, -1)
		return sim.hold_range(ship, target, setup.boarding_range / 2.0))


func face_pointer(screen: Vector2) -> void:
	set_click_mode("select")
	var goal := map.to_world(screen)
	order(func(ship: int) -> String:
		return sim.set_facing(ship, (goal - ships[ship].position).angle()))
