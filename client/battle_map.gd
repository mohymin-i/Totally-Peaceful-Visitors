class_name BattleMap
extends Node2D
## Draws the battle from above with placeholder shapes, and converts between screen and
## simulation positions. The simulation's y axis points up.

const TEXT := Color("d9d8c9")
const DIM := Color("7d8482")
const PLAYER := Color("b0605a")
const ENEMY := Color("4f8a68")
const METAL := Color("2b3033")
const WARNING := Color("d9a441")
const TRACER_SECONDS := 0.5
const PAN_SPEED := 600.0
const MIN_SHIP_PIXELS := 30.0
## Hull outline seen from above, as shares of ship length: a chisel bow and stepped sides.
const HULL: Array[Vector2] = [
	Vector2(0.50, 0.02), Vector2(0.42, 0.05), Vector2(0.24, 0.06), Vector2(0.21, 0.09),
	Vector2(0.06, 0.09), Vector2(0.03, 0.12), Vector2(-0.16, 0.12), Vector2(-0.19, 0.10),
	Vector2(-0.36, 0.10), Vector2(-0.39, 0.07), Vector2(-0.48, 0.07),
]
const STATION: Array[Vector2] = [
	Vector2(0.50, 0.10), Vector2(0.22, 0.10), Vector2(0.22, 0.26), Vector2(0.10, 0.26),
	Vector2(0.10, 0.46), Vector2(-0.10, 0.46), Vector2(-0.10, 0.26), Vector2(-0.22, 0.26),
	Vector2(-0.22, 0.10), Vector2(-0.50, 0.10),
]

var battle: BattleView
var _center := Vector2.ZERO
var _zoom := 2.4
var _tracers: Array[Dictionary] = []
var _stars := PackedVector2Array()


func _ready() -> void:
	var random := RandomNumberGenerator.new()
	random.seed = 7
	for i in 260:
		_stars.append(Vector2(random.randf(), random.randf()))


func reset() -> void:
	_tracers.clear()
	var area := Rect2(battle.setup.outline[0], Vector2.ZERO)
	for point: Vector2 in battle.setup.outline:
		area = area.expand(point)
	_center = area.get_center()
	_zoom = get_viewport_rect().size.y / (area.size.y * 1.08)


func to_screen(world: Vector2) -> Vector2:
	var offset := (world - _center) * _zoom
	return get_viewport_rect().size / 2.0 + Vector2(offset.x, -offset.y)


func to_world(screen: Vector2) -> Vector2:
	var offset := (screen - get_viewport_rect().size / 2.0) / _zoom
	return _center + Vector2(offset.x, -offset.y)


func pan(pixels: Vector2) -> void:
	_center -= Vector2(pixels.x, -pixels.y) / _zoom


func zoom_at(screen: Vector2, factor: float) -> void:
	var before := to_world(screen)
	_zoom = clampf(_zoom * factor, 0.8, 24.0)
	_center += before - to_world(screen)


func show_event(event: Dictionary) -> void:
	if event.kind == "salvo":
		_tracers.append({ship = event.ship, target = event.target, powered = event.powered,
				hits = event.hits, age = 0.0})


func _process(delta: float) -> void:
	var direction := Vector2(
			Input.get_axis("ui_left", "ui_right"), Input.get_axis("ui_up", "ui_down"))
	for key: Array in [[KEY_A, Vector2.LEFT], [KEY_D, Vector2.RIGHT],
			[KEY_W, Vector2.UP], [KEY_S, Vector2.DOWN]]:
		if Input.is_physical_key_pressed(key[0]):
			direction += key[1]
	if direction != Vector2.ZERO and not battle.hud.is_blocking():
		pan(-direction.limit_length() * PAN_SPEED * delta)
	if not battle.paused:
		for tracer in _tracers:
			tracer.age += delta
		_tracers = _tracers.filter(
				func(tracer: Dictionary) -> bool: return tracer.age < TRACER_SECONDS)


func _draw() -> void:
	if battle == null or battle.setup.is_empty():
		return
	_draw_background()
	for ship in battle.selected:
		_draw_gun_arcs(battle.ships[ship])
		_draw_prediction(ship)
	_draw_drawn_path()
	for tracer in _tracers:
		_draw_tracer(tracer)
	for party: Dictionary in battle.state.parties:
		_draw_party(party)
	for i: int in battle.ships.size():
		if battle.ships[i].status not in ["not_arrived", "departed", "destroyed"]:
			_draw_ship(i)
	for swarm: Dictionary in battle.state.swarms:
		_draw_swarm(swarm)


func _draw_background() -> void:
	var view := get_viewport_rect().size
	for i in _stars.size():
		draw_rect(Rect2(_stars[i] * view, Vector2.ONE * (1.0 + i % 2)), Color(TEXT, 0.12 + 0.05 * (i % 4)))
	var outline: PackedVector2Array = battle.setup.outline
	for i in range(0, outline.size(), 2):
		draw_line(to_screen(outline[i]), to_screen(outline[(i + 1) % outline.size()]),
				Color(WARNING, 0.55), 1.2, true)
	# Labelled on the left side, where the fleet arrives.
	_label(to_screen(outline[outline.size() / 2]) + Vector2(0, -14), "OUTER BOUNDARY",
			Color(WARNING, 0.75), 12)

	for body: Dictionary in battle.setup.bodies:
		var middle := to_screen(body.position)
		var radius: float = float(body.radius) * _zoom
		draw_circle(middle, radius, Color("3a4148"), true, -1.0, true)
		draw_circle(middle + Vector2(-0.12, -0.12) * radius, radius * 0.85, Color("4a525a"),
				true, -1.0, true)
		_dashed_circle(middle, float(body.safe_radius) * _zoom, Color(DIM, 0.6), 36)


func _draw_gun_arcs(ship: Dictionary) -> void:
	var middle := to_screen(ship.position)
	for battery: Dictionary in ship.batteries:
		var color := Color(TEXT if battery.powered else WARNING, 0.05)
		var reach: float = float(battery.range) * _zoom
		# Arcs match sim::Arc: bow, broadside, all.
		if battery.arc == 0:
			_wedge(middle, reach, -ship.heading, battle.setup.bow_arc, color)
		elif battery.arc == 1:
			_wedge(middle, reach, -ship.heading - PI / 2.0, battle.setup.broadside_arc, color)
			_wedge(middle, reach, -ship.heading + PI / 2.0, battle.setup.broadside_arc, color)


func _wedge(middle: Vector2, reach: float, angle: float, half_width: float, color: Color) -> void:
	var points := PackedVector2Array([middle])
	for i in 25:
		points.append(middle + Vector2.from_angle(angle + half_width * (i / 12.0 - 1.0)) * reach)
	draw_colored_polygon(points, color)
	points.append(middle)
	draw_polyline(points, Color(color, 0.22), 1.0, true)


func _draw_prediction(ship: int) -> void:
	var path: PackedVector2Array = battle.paths.get(ship, PackedVector2Array())
	for i in range(1, path.size()):
		var fade := 0.9 - 0.7 * i / path.size()
		draw_circle(to_screen(path[i]), 2.6 if i % 6 == 0 else 1.5, Color(TEXT, fade), true, -1.0, true)


func _draw_drawn_path() -> void:
	if battle.drawn_path.is_empty():
		return
	var points := PackedVector2Array()
	for point in battle.drawn_path:
		points.append(to_screen(point))
	points.append(get_viewport().get_mouse_position())
	draw_polyline(points, WARNING, 2.0, true)


func _draw_tracer(tracer: Dictionary) -> void:
	var from := to_screen(battle.ships[tracer.ship].position)
	var to := to_screen(battle.ships[tracer.target].position)
	var progress: float = tracer.age / TRACER_SECONDS
	if tracer.hits == 0:
		to += (to - from).orthogonal().normalized() * 14.0
	var fade := 1.0 - progress
	if tracer.powered:
		draw_line(from, to, Color(TEXT, 0.8 * fade), 2.0, true)
	else:
		draw_dashed_line(from.lerp(to, progress * 0.5), to, Color(WARNING, 0.8 * fade), 1.5, 5.0, true, true)
	if tracer.hits > 0:
		draw_arc(to, 4.0 + 9.0 * progress, 0.0, TAU, 12, Color(TEXT, fade), 1.5, true)


func _draw_party(party: Dictionary) -> void:
	var from := to_screen(battle.ships[party.ship].position)
	var to := to_screen(battle.ships[party.target].position)
	draw_line(from, to, TEXT, 3.0, true)
	draw_circle(from, float(battle.setup.boarding_leash) * _zoom, Color(TEXT, 0.4), false, 1.0, true)
	_label(to + Vector2(0, -34), "PARTY ABOARD %ds" % ceili(party.seconds_remaining), TEXT, 13)


## One dart for every three fighters, so a swarm visibly thins out.
func _draw_swarm(swarm: Dictionary) -> void:
	var middle := to_screen(swarm.position)
	var color := (ENEMY if swarm.enemy else PLAYER).lightened(0.35)
	if swarm.fighting:
		draw_line(middle, to_screen(battle.ships[swarm.target].position), Color(color, 0.35), 1.0, true)
	var facing: float = -swarm.velocity.angle()
	var darts := ceili(swarm.fighters / 3.0)
	for i in darts:
		# A golden-angle spiral spreads any number of darts evenly.
		var drift: float = battle.state.seconds * (0.9 if swarm.fighting else 0.15)
		var at := middle + Vector2.from_angle(i * 2.4 + drift) * (3.5 * sqrt(i + 0.5))
		var placement := Transform2D(facing, at)
		draw_colored_polygon(placement * PackedVector2Array(
				[Vector2(4, 0), Vector2(-2.5, 2), Vector2(-1, 0), Vector2(-2.5, -2)]), color)
	_label(middle + Vector2(0, -10 - 3.5 * sqrt(darts)), "%s%d%s" % ["◆ " if swarm.enemy else "",
			roundi(swarm.fighters), " returning" if swarm.returning else ""], color, 11)


func _draw_ship(index: int) -> void:
	var ship: Dictionary = battle.ships[index]
	var middle := to_screen(ship.position)
	var size := maxf(float(ship.length) * _zoom, MIN_SHIP_PIXELS * (0.75 + 0.08 * float(ship.length)))
	var working: bool = ship.status == "active"
	var enemy: bool = ship.enemy
	if ship.status == "seized":
		enemy = not enemy
	var color := ENEMY if enemy else PLAYER
	if not working:
		color = color.lerp(METAL, 0.6)

	var half: Array[Vector2] = HULL if ship.can_maneuver else STATION
	var outline := PackedVector2Array(half)
	for i in range(half.size() - 1, -1, -1):
		outline.append(Vector2(half[i].x, -half[i].y))
	var placement := Transform2D(-ship.heading, middle).scaled_local(Vector2(size, size))
	if ship.can_maneuver:
		for side: float in [-0.045, 0.0, 0.045]:
			var nozzle := placement * PackedVector2Array([Vector2(-0.47, side - 0.017),
					Vector2(-0.55, side - 0.02), Vector2(-0.55, side + 0.02), Vector2(-0.47, side + 0.017)])
			draw_colored_polygon(nozzle, WARNING if working and ship.thrust > 0.1 else METAL)
	var points := placement * outline
	draw_colored_polygon(points, color)
	points.append(points[0])
	draw_polyline(points, METAL.darkened(0.4), 1.5, true)
	draw_line(placement * Vector2(-0.3, 0.0), placement * Vector2(0.3, 0.0), METAL, size * 0.03, true)

	# Sides differ by marker shape as well as color: brackets for the player, a diamond for enemies.
	var reach := maxf(size * 0.62, 18.0)
	if index in battle.selected or index == battle.focus:
		if ship.enemy:
			draw_polyline(PackedVector2Array([middle + Vector2(0, -reach), middle + Vector2(reach, 0),
					middle + Vector2(0, reach), middle + Vector2(-reach, 0), middle + Vector2(0, -reach)]),
					WARNING, 1.5, true)
		else:
			for corner: Vector2 in [Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1)]:
				var at := middle + corner * reach * 0.8
				draw_polyline(PackedVector2Array([at - Vector2(corner.x * 7, 0), at,
						at - Vector2(0, corner.y * 7)]), TEXT, 1.5, true)

	var below := middle + Vector2(0, reach + 6)
	if working:
		_bar(below, ship.hull, color)
		_bar(below + Vector2(0, 5), ship.power, TEXT)
		_label(below + Vector2(0, 23), ("◆ " if ship.enemy else "") + ship.name, TEXT, 12)
	else:
		_label(below + Vector2(0, 8), "%s: %s" % [ship.name, ship.status.to_upper()], DIM, 12)


func _bar(middle: Vector2, share: float, color: Color) -> void:
	var corner := middle - Vector2(20, 0)
	draw_rect(Rect2(corner, Vector2(40, 3)), METAL)
	draw_rect(Rect2(corner, Vector2(40.0 * clampf(share, 0.0, 1.0), 3)), color)


func _dashed_circle(middle: Vector2, radius: float, color: Color, dashes: int) -> void:
	for i in dashes:
		var start := TAU * i / dashes
		draw_arc(middle, radius, start, start + TAU / dashes * 0.55, 6, color, 1.2, true)


func _label(at: Vector2, text: String, color: Color, size: int) -> void:
	var width := 300.0
	draw_string(ThemeDB.fallback_font, at - Vector2(width / 2.0, 0), text,
			HORIZONTAL_ALIGNMENT_CENTER, width, size, color)
