class_name BattleMap
extends MapView
## Draws the battle from above with placeholder shapes.

const TRACER_SECONDS := 0.5
## Opacity of lines that carry information. The interface tests check their contrast.
const ARC_EDGE := 0.45
const STEADY_FIRE := 0.5

var _tracers: Array[Dictionary] = []


func reset() -> void:
	_tracers.clear()
	if battle.setup.is_empty():
		return
	var area := Rect2(battle.setup.outline[0], Vector2.ZERO)
	for point: Vector2 in battle.setup.outline:
		area = area.expand(point)
	_area = area
	_center = area.get_center()
	# Large text widens the panels, so fit the battle between them.
	var view := get_viewport_rect().size
	_zoom = minf(view.y / (area.size.y * 1.08),
			(view.x - 2.0 * battle.hud.side_width() - 50.0) / area.size.x)


func show_event(event: Dictionary) -> void:
	if event.kind != "salvo":
		return
	if battle.settings.reduce_flashing:
		# One steady line for as long as a ship keeps firing, instead of a new one for every shot.
		for tracer in _tracers:
			if tracer.ship == event.ship and tracer.target == event.target \
					and tracer.powered == event.powered:
				tracer.age = 0.0
				tracer.hits = event.hits
				return
	_tracers.append({ship = event.ship, target = event.target, powered = event.powered,
			hits = event.hits, age = 0.0})


func _process(delta: float) -> void:
	_follow_keys(delta)
	if not battle.paused:
		for tracer in _tracers:
			# Steady lines must outlast a reload, and reloads follow the speed of the battle.
			tracer.age += delta * (battle.speed if battle.settings.reduce_flashing else 1.0)
		_tracers = _tracers.filter(
				func(tracer: Dictionary) -> bool: return tracer.age < _tracer_seconds(tracer))


func _tracer_seconds(tracer: Dictionary) -> float:
	if not battle.settings.reduce_flashing:
		return TRACER_SECONDS
	# Battle time. Longer than any gun takes to reload, so the line does not blink.
	return 9.0 if tracer.powered else 4.0


func _draw() -> void:
	if battle == null:
		return
	_draw_stars()
	if battle.setup.is_empty():
		return
	_draw_space(battle.setup.outline, battle.setup.bodies)
	for ship in battle.selected:
		_draw_gun_arcs(battle.ships[ship])
		_draw_prediction(ship)
	_draw_drawn_path()
	_draw_enemy_reach()
	_draw_hold_area()  # On top, because its color matters more.
	for tracer in _tracers:
		_draw_tracer(tracer)
	for party: Dictionary in battle.state.parties:
		_draw_party(party)
	for i: int in battle.ships.size():
		if battle.ships[i].status not in ["not_arrived", "departed", "destroyed"]:
			_draw_ship(i)
		elif battle.survival.endless and battle.ships[i].status == "not_arrived":
			_draw_arrival(battle.ships[i])
	for swarm: Dictionary in battle.state.swarms:
		_draw_swarm(swarm)
	# On the left, above where the fleet arrives and below the bars. Last, so it makes way for the names
	# of ships.
	var outline: PackedVector2Array = battle.setup.outline
	_label(to_screen(outline[outline.size() * 4 / 9]) + Vector2(0, -14), "OUTER BOUNDARY",
			Color(_color(&"warning"), 0.75), 12)
	_draw_labels()
	if battle.paused and not battle.hud.is_blocking():
		_draw_paused()
	_draw_pointer()


## A still battle and a quiet one look the same, so this says which it is.
func _draw_paused() -> void:
	_label(Vector2(get_viewport_rect().size.x / 2.0, battle.hud.map_top() + 32.0
			* battle.settings.text_scale), "PAUSED", _color(&"warning"), 22)
	_draw_labels()


## Where an announced visitor will appear, and when, so that somebody can be there to say hello.
func _draw_arrival(ship: Dictionary) -> void:
	var middle := to_screen(ship.position)
	var color := _color(&"enemy")
	draw_polyline(PackedVector2Array([middle + Vector2(0, -9), middle + Vector2(9, 0),
			middle + Vector2(0, 9), middle + Vector2(-9, 0), middle + Vector2(0, -9)]), color, 1.5, true)
	_label(middle + Vector2(0, 26), "◆ IN %s" % Hud.time_text(maxf(0.0, ship.arrives_at
			- battle.state.seconds)), color, 12)


func _draw_gun_arcs(ship: Dictionary) -> void:
	var middle := to_screen(ship.position)
	for battery: Dictionary in ship.batteries:
		var color := Color(_color(&"text") if battery.powered else _color(&"warning"), 0.05)
		var reach: float = float(battery.range) * _zoom
		# Arcs match sim::Arc: bow, broadside, all.
		if battery.arc == 0:
			_wedge(middle, reach, -ship.heading, battle.setup.bow_arc, color)
		elif battery.arc == 1:
			_wedge(middle, reach, -ship.heading - PI / 2.0, battle.setup.broadside_arc, color)
			_wedge(middle, reach, -ship.heading + PI / 2.0, battle.setup.broadside_arc, color)
		else:
			draw_circle(middle, reach, color, true, -1.0, true)
			draw_circle(middle, reach, Color(color, ARC_EDGE), false, 1.0, true)


func _wedge(middle: Vector2, reach: float, angle: float, half_width: float, color: Color) -> void:
	var points := PackedVector2Array([middle])
	for i in 25:
		points.append(middle + Vector2.from_angle(angle + half_width * (i / 12.0 - 1.0)) * reach)
	draw_colored_polygon(points, color)
	points.append(middle)
	draw_polyline(points, Color(color, ARC_EDGE), 1.0, true)


func _draw_prediction(ship: int) -> void:
	var path: PackedVector2Array = battle.paths[ship]
	for i in range(1, path.size()):
		var fade := 0.9 - 0.7 * i / path.size()
		draw_circle(to_screen(path[i]), 2.6 if i % 6 == 0 else 1.5, Color(_color(&"text"), fade), true, -1.0, true)


## Where a ship must stay to hold a target, if the objective is to take one.
func _draw_hold_area() -> void:
	var objective: Dictionary = battle.setup.objective
	if objective.is_empty() or objective.type != "take" or battle.state.objective_status != "pending":
		return
	_dashed_circle(to_screen(battle.ships[objective.target].position),
			float(objective.hold_radius) * _zoom,
			_color(&"warning") if battle.state.contested else Color(_color(&"text"), 0.5), 48)


## How far the enemy in the target panel can shoot, so that ships can be kept out of its reach.
func _draw_enemy_reach() -> void:
	if battle.focus < 0 or battle.ships[battle.focus].status != "active":
		return
	var ship: Dictionary = battle.ships[battle.focus]
	draw_circle(to_screen(ship.position), BattleView.reach(ship) * _zoom, _color(&"enemy"), false,
			1.2, true)


func _draw_drawn_path() -> void:
	if battle.drawn_path.is_empty():
		return
	var points := PackedVector2Array()
	for point in battle.drawn_path:
		points.append(to_screen(point))
	points.append(pointer())
	draw_polyline(points, _color(&"warning"), 2.0, true)


func _draw_tracer(tracer: Dictionary) -> void:
	var from := to_screen(battle.ships[tracer.ship].position)
	var to := to_screen(battle.ships[tracer.target].position)
	var progress: float = tracer.age / TRACER_SECONDS
	if battle.settings.reduce_flashing:
		draw_line(from, to, Color(_color(&"text" if tracer.powered else &"warning"), STEADY_FIRE), 1.5, true)
		return
	if battle.settings.reduce_motion:
		progress = 0.0
	if tracer.hits == 0:
		to += (to - from).orthogonal().normalized() * 14.0
	var fade: float = 1.0 - tracer.age / TRACER_SECONDS
	if tracer.powered:
		draw_line(from, to, Color(_color(&"text"), 0.8 * fade), 2.0, true)
	else:
		draw_dashed_line(from.lerp(to, progress * 0.5), to, Color(_color(&"warning"), 0.8 * fade), 1.5, 5.0, true, true)
	if tracer.hits > 0:
		draw_arc(to, 4.0 + 9.0 * progress, 0.0, TAU, 12, Color(_color(&"text"), fade), 1.5, true)


func _draw_party(party: Dictionary) -> void:
	var from := to_screen(battle.ships[party.ship].position)
	var to := to_screen(battle.ships[party.target].position)
	draw_line(from, to, _color(&"text"), 3.0, true)
	draw_circle(from, float(battle.setup.boarding_leash) * _zoom, Color(_color(&"text"), 0.4), false, 1.0, true)
	_label(to + Vector2(0, -34), "PARTY ABOARD %ds" % ceili(party.seconds_remaining), _color(&"text"), 13)


## One dart for every three fighters, so a swarm visibly thins out.
func _draw_swarm(swarm: Dictionary) -> void:
	var middle := to_screen(swarm.position)
	var color := (_color(&"enemy") if swarm.enemy else _color(&"player")).lightened(0.35)
	if swarm.fighting:
		draw_line(middle, to_screen(battle.ships[swarm.target].position), Color(color, 0.35), 1.0, true)
	var facing: float = -swarm.velocity.angle()
	var darts := ceili(swarm.fighters / 3.0)
	for i in darts:
		# A golden-angle spiral spreads any number of darts evenly.
		var drift: float = 0.0 if battle.settings.reduce_motion \
				else battle.state.seconds * (0.9 if swarm.fighting else 0.15)
		var at := middle + Vector2.from_angle(i * 2.4 + drift) * (3.5 * sqrt(i + 0.5))
		var placement := Transform2D(facing, at)
		draw_colored_polygon(placement * PackedVector2Array(
				[Vector2(4, 0), Vector2(-2.5, 2), Vector2(-1, 0), Vector2(-2.5, -2)]), color)
	_label(middle + Vector2(0, -10 - 3.5 * sqrt(darts)), "%s%d%s" % ["◆ " if swarm.enemy else "",
			roundi(swarm.fighters), " returning" if swarm.returning else ""], color, 11)


func _draw_ship(index: int) -> void:
	var ship: Dictionary = battle.ships[index]
	var middle := to_screen(ship.position)
	var size := _ship_pixels(ship.length)
	var working: bool = ship.status == "active"
	var enemy: bool = ship.enemy
	if ship.status == "seized":
		enemy = not enemy
	var color := _color(&"enemy") if enemy else _color(&"player")
	if not working:
		color = color.lerp(METAL, 0.6)

	_draw_hull(middle, size, ship.heading, color, ship.can_maneuver, working and ship.thrust > 0.1)
	var reach := maxf(size * 0.62, 18.0)
	if index in battle.selected or index == battle.focus:
		_draw_marker(middle, reach, ship.enemy)

	var below := middle + Vector2(0, reach + 6)
	if working:
		_bar(below, ship.hull, color)
		_bar(below + Vector2(0, 6), ship.power, _color(&"text"))
		_label(below + Vector2(0, 23), ("◆ " if ship.enemy else "") + ship.name, _color(&"text"), 12,
				_alert(ship))
	else:
		_label(below + Vector2(0, 8), "%s: %s" % [ship.name, ship.status.to_upper()], _color(&"dim"), 12)


## The most urgent problem of a working ship, or "". Only one, because the map gets crowded.
func _alert(ship: Dictionary) -> String:
	var seconds := maxi(0, ceili(ship.air_seconds))
	if ship.air_lost:
		return "VITAL CREW ONLY %d:%02d" % [seconds / 60, seconds % 60]
	if ship.unrest != "none":
		var left := maxi(0, ceili(ship.unrest_seconds))
		return "%s %d:%02d" % [battle.hud.unrest_text(ship).to_upper(), left / 60, left % 60]
	if "air" in ship.failed:
		return "NO AIR %d:%02d" % [seconds / 60, seconds % 60]
	if "engines" in ship.failed:
		return "ADRIFT"
	if "reactor" in ship.failed:
		return "NO REACTOR"
	if "guns" in ship.failed:
		return "NO GUNS"
	if "defenders" in ship.failed:
		return "NO DEFENDERS"
	if "morale" in ship.failed:
		return "MORALE BROKEN"
	return "CROSSFIRE" if ship.in_crossfire else ""


func _bar(middle: Vector2, share: float, color: Color) -> void:
	var corner := middle - Vector2(20, 0)
	draw_rect(Rect2(corner, Vector2(40, 3)).grow(1.0), _color(&"edge"))
	draw_rect(Rect2(corner, Vector2(40, 3)), _color(&"track"))
	draw_rect(Rect2(corner, Vector2(40.0 * clampf(share, 0.0, 1.0), 3)), color)
