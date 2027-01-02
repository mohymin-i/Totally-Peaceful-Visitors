class_name LevelMap
extends MapView
## Draws a level while it is being made.

const PICK_PIXELS := 22.0

var creator: LevelCreator


func reset() -> void:
	if creator.level == null or creator.space.outline.is_empty():
		return
	var area := Rect2(creator.space.outline[0], Vector2.ZERO)
	for point: Vector2 in creator.space.outline:
		area = area.expand(point)
	var free := creator.panels.free_area()
	_zoom = clampf(minf(free.size.x / area.size.x, free.size.y / area.size.y) / 1.08, _least_zoom,
			_most_zoom)
	# The panels leave more room on one side, so the middle of the map goes to the middle of that.
	var shift := (free.get_center() - get_viewport_rect().size / 2.0) / _zoom
	_center = area.get_center() - Vector2(shift.x, -shift.y)
	_area = area.expand(_center)


## Lets the view follow a boundary that has grown.
func allow(outline: PackedVector2Array) -> void:
	for point: Vector2 in outline:
		_area = _area.expand(point)


## The ship or body under a screen position, as [kind, number], or an empty array. Ships come
## first, because bodies are easier to hit.
func item_at(screen: Vector2) -> Array:
	var best: Array = []
	var best_distance := PICK_PIXELS
	for i: int in creator.level.data.ships.size():
		var ship: Dictionary = creator.level.data.ships[i]
		var distance := _hull_distance(screen, _placement(ship),
				creator.class_info(ship["class"]).can_maneuver)
		if distance < best_distance:
			best = ["ship", i]
			best_distance = distance
	if not best.is_empty():
		return best
	for i: int in creator.space.bodies.size():
		var body: Dictionary = creator.space.bodies[i]
		if to_screen(body.position).distance_to(screen) < maxf(PICK_PIXELS, float(body.radius) * _zoom):
			return ["body", i]
	return []


func _panels_over() -> Array[Rect2]:
	return creator.panels.side_panels()


func _process(delta: float) -> void:
	if visible:
		_follow_keys(delta)
		queue_redraw()


func _draw() -> void:
	if creator == null or creator.level == null:
		return
	_draw_stars()
	_draw_space(creator.space.outline, creator.space.bodies)
	if creator.kind == "body":
		var body: Dictionary = creator.space.bodies[creator.index]
		_draw_marker(to_screen(body.position), maxf(18.0, float(body.radius) * _zoom * 1.5), false)
	for i: int in creator.space.bodies.size():
		var body: Dictionary = creator.space.bodies[i]
		_label(to_screen(body.position) + Vector2(0, float(body.radius) * _zoom + 24.0),
				creator.level.body_name(i), _color(&"dim"), 12)
	for i: int in creator.level.data.ships.size():
		_draw_ship(i)
	_draw_labels()
	_draw_pointer()


func _placement(ship: Dictionary) -> Transform2D:
	return _hull_placement(to_screen(Level.place(ship)), deg_to_rad(ship.heading_degrees),
			creator.class_info(ship["class"]).length)


func _draw_ship(index: int) -> void:
	var ship: Dictionary = creator.level.data.ships[index]
	var type := creator.class_info(ship["class"])
	var middle := to_screen(Level.place(ship))
	var is_enemy: bool = ship.side == "enemy"
	var is_late: bool = ship.has("arrives_at_seconds")
	var color := _color(&"enemy" if is_enemy else &"player")
	var reach := maxf(_ship_pixels(type.length) * 0.62, 18.0)
	if creator.kind == "ship" and creator.index == index:
		draw_circle(middle, float(type.reach) * _zoom, Color(color, 0.7), false, 1.2, true)
		_draw_course(ship)
		_draw_marker(middle, reach, is_enemy)
	_draw_hull(ship, _placement(ship), color.lerp(METAL, 0.5) if is_late else color)
	_label(middle + Vector2(0, reach + 20.0), ("◆ " if is_enemy else "") + ship.name, _color(&"text"),
			12, "ARRIVES %s" % Hud.time_text(ship.arrives_at_seconds) if is_late else "")


## Where the chosen ship is going when the battle begins.
func _draw_course(ship: Dictionary) -> void:
	var from := Level.place(ship)
	if ship.movement.begins_with("orbit"):
		var body := creator.tools.strongest_body(creator.level.data.bodies, from)
		if body >= 0:
			var middle := Level.place(creator.level.data.bodies[body])
			_dashed_circle(to_screen(middle), from.distance_to(middle) * _zoom, Color(_color(&"text"), 0.5), 60)
	var velocity := Vector2(ship.velocity[0], ship.velocity[1])
	if velocity.length() > 1e-5:
		var way := Vector2(velocity.x, -velocity.y).normalized()
		var tip := to_screen(from) + way * 58.0
		draw_line(to_screen(from) + way * 26.0, tip, _color(&"text"), 2.0, true)
		draw_polyline(PackedVector2Array([tip + way.rotated(2.6) * 9.0, tip, tip + way.rotated(-2.6) * 9.0]),
				_color(&"text"), 2.0, true)
