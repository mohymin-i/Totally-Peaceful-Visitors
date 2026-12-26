class_name BattleView
extends Node
## Runs the battle and turns input into orders. It holds no game rules: orders go to the
## simulation, which accepts or refuses them.

const SPEEDS: Array[float] = [1.0, 2.0, 4.0]
const PREDICTION_SECONDS := 300.0
const PREDICTION_INTERVAL := 0.25
## Shorter right-drags count as a click.
const DRAG_PIXELS := 12.0
const WAYPOINT_PIXELS := 40.0
const PICK_PIXELS := 22.0

var sim: BattleSim
var setup: Dictionary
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

var _drawing := false
var _draw_start := Vector2.ZERO
var _prediction_age := 0.0
var _seed := 0

## During development the data folder sits beside the client folder. Tests replace it.
var data_dir := ProjectSettings.globalize_path("res://").path_join("../data").simplify_path()

@onready var map: BattleMap = $Map
@onready var hud: Hud = $Layer/Hud


func _ready() -> void:
	map.battle = self
	hud.battle = self
	new_battle(int(Time.get_unix_time_from_system()))


func new_battle(battle_seed: int) -> void:
	_seed = battle_seed
	sim = BattleSim.new()
	var error := sim.start(data_dir, "supply_station", battle_seed)
	if error != "":
		push_error(error)
		hud.show_error(error)
		set_process(false)
		set_process_unhandled_input(false)
		return
	setup = sim.get_setup()
	paused = true
	speed = 1.0
	focus = -1
	_cancel_drawing()
	_refresh()
	select([_player_ships()[0]])
	map.reset()
	hud.show_briefing()


func replay() -> void:
	new_battle(_seed)


func _process(delta: float) -> void:
	if not paused and not state.finished:
		var events := sim.advance(delta * speed)
		_refresh()
		for event: Dictionary in events:
			map.show_event(event)
			hud.log_event(event)
		if state.finished:
			hud.show_result()
	_prediction_age += delta
	if _prediction_age > PREDICTION_INTERVAL:
		update_predictions()
	map.queue_redraw()
	hud.refresh()


func _refresh() -> void:
	state = sim.get_state()
	ships = sim.get_ships()
	selected = selected.filter(func(i: int) -> bool: return ships[i].status == "active")
	if focus >= 0 and ships[focus].status in ["destroyed", "departed", "not_arrived"]:
		focus = -1


func update_predictions() -> void:
	_prediction_age = 0.0
	paths = sim.predict_paths(PREDICTION_SECONDS)


func _player_ships() -> Array[int]:
	var result: Array[int] = []
	for i in ships.size():
		if not ships[i].enemy:
			result.append(i)
	return result


func select(new_selection: Array[int], add := false) -> void:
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
	for ship in selected:
		var refusal: String = give.call(ship)
		if refusal != "":
			hud.log_line("%s: %s" % [ships[ship].name, refusal])
	_refresh()
	update_predictions()


func engage(target: int) -> void:
	focus = target
	order(func(ship: int) -> String:
		sim.set_target(ship, target)
		return sim.hold_range(ship, target, engage_range))


func leave() -> void:
	order(func(ship: int) -> String:
		sim.recall_fighters(ship)  # Refused if none are out, which is fine here.
		return sim.leave(ship))


func launch(target: int) -> void:
	order(func(ship: int) -> String:
		return sim.launch_fighters(ship, target if target >= 0 else ship, launch_share))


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
		var distance := map.to_screen(ships[i].position).distance_to(screen)
		if distance < best_distance:
			best = i
			best_distance = distance
	return best


func _unhandled_input(event: InputEvent) -> void:
	if hud.is_blocking():
		_cancel_drawing()
		return
	if event is InputEventMouseButton:
		_on_mouse_button(event)
	elif event is InputEventMouseMotion:
		if event.button_mask & MOUSE_BUTTON_MASK_MIDDLE:
			map.pan(event.relative)
		elif _drawing:
			_extend_path(event.position)
	elif event is InputEventKey and event.pressed and not event.echo:
		_on_key(event)


func _on_mouse_button(event: InputEventMouseButton) -> void:
	match event.button_index:
		MOUSE_BUTTON_WHEEL_UP:
			if event.pressed:
				map.zoom_at(event.position, 1.15)
		MOUSE_BUTTON_WHEEL_DOWN:
			if event.pressed:
				map.zoom_at(event.position, 1.0 / 1.15)
		MOUSE_BUTTON_LEFT:
			if event.pressed:
				var hit := ship_at(event.position)
				if hit < 0:
					focus = -1
				elif ships[hit].enemy:
					focus = hit
				else:
					select([hit], event.shift_pressed)
		MOUSE_BUTTON_RIGHT:
			if event.pressed:
				_begin_right_click(event.position)
			elif _drawing:
				_finish_path(event.position)


func _cancel_drawing() -> void:
	_drawing = false
	drawn_path = PackedVector2Array()


func _begin_right_click(screen: Vector2) -> void:
	if selected.is_empty():
		return
	var hit := ship_at(screen)
	if hit >= 0 and ships[hit].enemy:
		engage(hit)
		return
	_drawing = true
	_draw_start = screen
	drawn_path = PackedVector2Array([map.to_world(screen)])


func _extend_path(screen: Vector2) -> void:
	var last := map.to_screen(drawn_path[-1])
	if last.distance_to(screen) > WAYPOINT_PIXELS:
		drawn_path.append(map.to_world(screen))


func _finish_path(screen: Vector2) -> void:
	_drawing = false
	var end := map.to_world(screen)
	var path := PackedVector2Array([end])
	var heading: Variant = null
	if _draw_start.distance_to(screen) > DRAG_PIXELS:
		path = drawn_path.duplicate()
		if path[-1].distance_to(end) > 0.5:
			path.append(end)
		# The end of the stroke sets the final facing.
		if path.size() > 1:
			heading = (path[-1] - path[-2]).angle()
	drawn_path = PackedVector2Array()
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
		return sim.set_course(ship, own_path, heading))


func _on_key(event: InputEventKey) -> void:
	match event.physical_keycode:
		KEY_SPACE:
			toggle_pause()
		KEY_O:
			order_orbit()
		KEY_F:
			face_cursor()
		KEY_G:
			order(func(ship: int) -> String: return sim.set_facing(ship, null))
		KEY_X:
			order(func(ship: int) -> String: return sim.clear_order(ship))
		KEY_L:
			launch(focus)
		KEY_R:
			order(func(ship: int) -> String: return sim.recall_fighters(ship))
		KEY_HOME:
			map.reset()
		KEY_QUOTELEFT:
			select(_player_ships())
		_:
			var number := event.physical_keycode - KEY_1
			var own := _player_ships()
			if number >= 0 and number < own.size():
				select([own[number]], event.shift_pressed)


func order_orbit() -> void:
	order(func(ship: int) -> String:
		return sim.hold_orbit(ship))


func face_cursor() -> void:
	var cursor := map.to_world(map.get_viewport().get_mouse_position())
	order(func(ship: int) -> String:
		return sim.set_facing(ship, (cursor - ships[ship].position).angle()))
