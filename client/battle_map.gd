class_name BattleMap
extends MapView
## Draws the battle from above with placeholder shapes.

const METAL := Color("2b3033")
const TRACER_SECONDS := 0.5
## Opacity of lines that carry information. The interface tests check their contrast.
const ARC_EDGE := 0.45
const STEADY_FIRE := 0.5
## Pixels for each unit of ship length when the map shows more than that. One scale for every ship, so
## that a cruiser always looks four times as long as a frigate.
const MIN_SHIP_SCALE := 10.0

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
			tracer.age += delta * (battle.speed * battle.setup.get("pace", 1.0) if battle.settings.reduce_flashing else 1.0)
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
	_draw_bodies()
	# With several ships selected, their arcs would only hide each other.
	if battle.selected.size() == 1:
		_draw_gun_arcs(battle.ships[battle.selected[0]])
	for ship in battle.selected:
		_draw_prediction(ship)
	for i: int in battle.ships.size():
		_draw_order(i)
	_draw_drawn_path()
	_draw_enemy_reach()
	_draw_hold_area()  # On top, because its color matters more.
	for tracer in _tracers:
		_draw_tracer(tracer)
	for party: Dictionary in battle.state.parties:
		_draw_party(party)
	var in_view := _ships_by_size()
	for i: int in in_view:
		_draw_hull(battle.ships[i])
	for i: int in in_view:
		_draw_marks(i)
	for swarm: Dictionary in battle.state.swarms:
		_draw_swarm(swarm)
	# On the lower left, clear of where the fleet arrives. Last, so it makes way for the names
	# of ships.
	var outline: PackedVector2Array = battle.setup.outline
	_label(to_screen(outline[outline.size() * 5 / 8]) + Vector2(0, 14), "OUTER BOUNDARY",
			Color(_color(&"warning"), 0.75), 12)
	_draw_labels()
	if battle.paused and not battle.hud.is_blocking():
		_draw_paused()
	_draw_pointer()
	_draw_hint()


## Says at the pointer which ship is there and what a click would do.
func _draw_hint() -> void:
	if not battle.settings.pointer_hints or battle.hud.is_blocking() or battle._drawing:
		return
	# Over a panel, a click never reaches the map.
	if not _pointer_shown and get_viewport().gui_get_hovered_control() != null:
		return
	var lines := battle.click_hint(pointer())
	if lines.is_empty():
		return
	var font := ThemeDB.fallback_font
	var size := roundi(14 * battle.settings.text_scale)
	var height := font.get_height(size)
	var area := Vector2(0, height * lines.size()) + Vector2(16, 10)
	for line in lines:
		area.x = maxf(area.x, font.get_string_size(line, HORIZONTAL_ALIGNMENT_LEFT, -1, size).x + 16)
	var at := pointer() + Vector2(22, 22)
	var view := get_viewport_rect().size
	if at.x + area.x > view.x:
		at.x = pointer().x - 22 - area.x
	if at.y + area.y > view.y:
		at.y = pointer().y - 22 - area.y
	draw_rect(Rect2(at, area), _color(&"panel"))
	draw_rect(Rect2(at, area), _color(&"edge"), false, 1.0)
	for i in lines.size():
		draw_string(font, at + Vector2(8, 5 + font.get_ascent(size) + i * height), lines[i],
				HORIZONTAL_ALIGNMENT_LEFT, -1, size, _color(&"text"))


## Where one of the player's ships is going, or whom it attacks.
func _draw_order(index: int) -> void:
	var ship: Dictionary = battle.ships[index]
	if ship.enemy or ship.status != "active":
		return
	var from := to_screen(ship.position)
	if ship.order == "range" and ship.target >= 0:
		draw_dashed_line(from, to_screen(battle.ships[ship.target].position),
				Color(_color(&"warning"), 0.6), 1.5, 9.0, true, true)
	elif ship.has("destination"):
		var to := to_screen(ship.destination)
		var color := _color(&"player")
		draw_dashed_line(from, to, Color(color, 0.7), 1.5, 9.0, true, true)
		for corner: Vector2 in [Vector2(7, 7), Vector2(7, -7)]:
			draw_line(to - corner, to + corner, color, 2.5, true)


## A still battle and a quiet one look the same, so this says which it is.
func _draw_paused() -> void:
	_label(Vector2(get_viewport_rect().size.x / 2.0, battle.hud.map_top() + 32.0
			* battle.settings.text_scale), "PAUSED", _color(&"warning"), 22)
	_draw_labels()


func _draw_bodies() -> void:
	var outline: PackedVector2Array = battle.setup.outline
	for i in range(0, outline.size(), 2):
		draw_line(to_screen(outline[i]), to_screen(outline[(i + 1) % outline.size()]),
				Color(_color(&"warning"), 0.55), 1.2, true)

	for body: Dictionary in battle.setup.bodies:
		var middle := to_screen(body.position)
		var radius: float = float(body.radius) * _zoom
		draw_circle(middle, radius, Color("3a4148"), true, -1.0, true)
		draw_circle(middle + Vector2(-0.12, -0.12) * radius, radius * 0.85, Color("4a525a"),
				true, -1.0, true)
		draw_circle(middle, radius, _color(&"edge"), false, 1.5, true)
		_dashed_circle(middle, float(body.safe_radius) * _zoom, Color(_color(&"dim"), 0.6), 36)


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


## Length of a ship on screen, in pixels.
func ship_size(ship: Dictionary) -> float:
	return float(ship.length) * maxf(_zoom, MIN_SHIP_SCALE)


func _placement(ship: Dictionary) -> Transform2D:
	var size := ship_size(ship)
	return Transform2D(-ship.heading, to_screen(ship.position)).scaled_local(Vector2(size, size))


## How far a screen position is from the hull of a ship, in pixels.
func distance_to_ship(screen: Vector2, ship: Dictionary) -> float:
	var placement := _placement(ship)
	var nearest := Geometry2D.get_closest_point_to_segment(screen, placement * Vector2(0.45, 0),
			placement * Vector2(-0.45, 0)) if ship.can_maneuver else placement.origin
	# The center breaks ties between ships that overlap.
	return screen.distance_to(nearest) + 0.1 * screen.distance_to(placement.origin)


## Ships in view from the longest to the shortest, so that small ones are never hidden.
func _ships_by_size() -> Array:
	var order := range(battle.ships.size()).filter(func(i: int) -> bool:
		return battle.ships[i].status not in ["not_arrived", "departed", "destroyed"])
	order.sort_custom(func(a: int, b: int) -> bool:
		var lengths := [battle.ships[a].length, battle.ships[b].length]
		return lengths[0] > lengths[1] if lengths[0] != lengths[1] else a < b)
	return order


func _draw_hull(ship: Dictionary) -> void:
	var size := ship_size(ship)
	var working: bool = ship.status == "active"
	var color := _ship_color(ship)
	var design := ShipArt.design_of(ship)
	var placement := _placement(ship)
	for side: float in design.engines:
		draw_colored_polygon(placement * PackedVector2Array([Vector2(-0.47, side - 0.012),
				Vector2(-0.54, side - 0.016), Vector2(-0.54, side + 0.016), Vector2(-0.47, side + 0.012)]),
				_color(&"warning") if working and ship.thrust > 0.1 else METAL.lightened(0.15))
	var hull := placement * ShipArt.outline(design)
	var edge := hull.duplicate()
	edge.append(edge[0])
	# A bright rim lifts the hull off the dark background.
	draw_polyline(edge, color.lightened(0.45), clampf(size * 0.05, 1.5, 3.0), true)
	draw_colored_polygon(hull, color)
	# From far away these lines would cover the whole hull, and with it the color of its side.
	if size < 60.0:
		return
	draw_polyline(edge, METAL.darkened(0.4), clampf(size * 0.012, 0.4, 1.5), true)
	var stripe := ShipArt.stripe_of(ship)
	var width := minf(ShipArt.half_width_at(design, stripe), ShipArt.half_width_at(design, stripe - 0.03))
	_draw_block(placement, Rect2(stripe - 0.03, -width, 0.03, 2.0 * width), color.lightened(0.3))
	for deck: Rect2 in design.decks:
		_draw_block(placement, deck, color.lightened(0.14))
		if deck.position.y > 0.0:
			_draw_block(placement, Rect2(deck.position.x, -deck.end.y, deck.size.x, deck.size.y),
					color.lightened(0.14))
	for turret: Vector2 in design.turrets:
		draw_line(placement * turret, placement * (turret + Vector2(0.055, 0)), METAL, size * 0.012, true)
		_draw_block(placement, Rect2(turret - Vector2(0.016, 0.016), Vector2(0.032, 0.032)),
				color.darkened(0.35))


func _draw_block(placement: Transform2D, area: Rect2, color: Color) -> void:
	draw_colored_polygon(placement * PackedVector2Array([area.position,
			Vector2(area.end.x, area.position.y), area.end, Vector2(area.position.x, area.end.y)]), color)


func _ship_color(ship: Dictionary) -> Color:
	var enemy: bool = ship.enemy
	if ship.status == "seized":
		enemy = not enemy
	var color := _color(&"enemy") if enemy else _color(&"player")
	return color if ship.status == "active" else color.lerp(METAL, 0.6)


## What surrounds a hull: its number, its bars, and frames for selected ships.
func _draw_marks(index: int) -> void:
	var ship: Dictionary = battle.ships[index]
	var placement := _placement(ship)
	var middle := placement.origin
	var size := ship_size(ship)
	if battle.tutorial != null and battle.tutorial.points_at(ship.name):
		draw_circle(middle, size * 0.55 + 14.0, _color(&"warning"), false, 4.0, true)

	# Sides differ by marker shape as well as color: brackets for the player, a diamond for enemies.
	var wide := ShipArt.half_width(ShipArt.design_of(ship)) * size + 7.0
	var long := size * 0.5 + 9.0
	var turned := Transform2D(-ship.heading, middle)
	if index in battle.selected or index == battle.focus:
		if ship.enemy:
			var tip := 2.0 * wide
			draw_polyline(turned * PackedVector2Array([Vector2(long + 12, 0), Vector2(0, tip),
					Vector2(-long - 12, 0), Vector2(0, -tip), Vector2(long + 12, 0)]),
					_color(&"warning"), 1.5, true)
		else:
			for corner: Vector2 in [Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1)]:
				var at := corner * Vector2(long, wide)
				draw_polyline(turned * PackedVector2Array([at - Vector2(corner.x * 7, 0), at,
						at - Vector2(0, corner.y * 7)]), _color(&"text"), 1.5, true)

	# Beside the ship, because fleets fly abreast. Below it, a number would end up on the next ship.
	var aside := absf(cos(ship.heading)) * long + absf(sin(ship.heading)) * wide
	var side := middle - Vector2(aside + 8, 0)
	if ship.status == "active":
		_bar(side + Vector2(-20, -8), ship.hull, _ship_color(ship))
		_bar(side + Vector2(-20, -2), ship.power, _color(&"text"))
		_label(side + Vector2(-46, 2), battle.tag(index), _color(&"text"), 20, _alert(ship), true)
	else:
		_label(side + Vector2(0, 5), "%s %s" % [battle.tag(index), ship.status.to_upper()],
				_color(&"dim"), 15, "", true)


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


func _dashed_circle(middle: Vector2, radius: float, color: Color, dashes: int) -> void:
	for i in dashes:
		var start := TAU * i / dashes
		draw_arc(middle, radius, start, start + TAU / dashes * 0.55, 6, color, 1.2, true)
