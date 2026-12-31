class_name MapView
extends Node2D
## A map that can be moved, zoomed and pointed at with mouse or keyboard, with labels that keep out
## of each other's way. Positions on the map have a y axis that points up.

const POINTER_SPEED := 420.0
const PAN_SPEED := 600.0
const METAL := Color("2b3033")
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
var _pointer := Vector2.ZERO
## Whether the pointer moved by keyboard is in use instead of the mouse.
var _pointer_shown := false
var _center := Vector2.ZERO
var _zoom := 2.4
var _least_zoom := 0.8
var _most_zoom := 24.0
## The part of space worth seeing. The view stays centered somewhere in it.
var _area := Rect2()
## Text to draw once everything else is in place: position, text, color and size.
var _labels: Array[Dictionary] = []
var _stars := PackedVector2Array()


func _ready() -> void:
	var random := RandomNumberGenerator.new()
	random.seed = 7
	for i in 260:
		_stars.append(Vector2(random.randf(), random.randf()))


## Moves the view and the pointer while their keys are held.
func _follow_keys(delta: float) -> void:
	# While a button or slider has the keyboard, arrow keys belong to it.
	if not visible or battle.hud.is_blocking() or get_viewport().gui_get_focus_owner() != null:
		return
	var view_step := _held_direction("pan")
	if view_step != Vector2.ZERO:
		pan(-view_step * PAN_SPEED * delta)
	var step := _held_direction("pointer")
	if step != Vector2.ZERO:
		move_pointer(step * POINTER_SPEED * delta)


## Panels that cover part of the map, which labels should avoid.
func _panels_over() -> Array[Rect2]:
	return battle.hud.side_panels()


func to_screen(world: Vector2) -> Vector2:
	var offset := (world - _center) * _zoom
	return get_viewport_rect().size / 2.0 + Vector2(offset.x, -offset.y)


func to_world(screen: Vector2) -> Vector2:
	var offset := (screen - get_viewport_rect().size / 2.0) / _zoom
	return _center + Vector2(offset.x, -offset.y)


## Changes whenever the player looks somewhere else.
func view() -> Array:
	return [_center, _zoom]


func pan(pixels: Vector2) -> void:
	_move_center(_center - Vector2(pixels.x, -pixels.y) / _zoom)


func zoom_at(screen: Vector2, factor: float) -> void:
	var before := to_world(screen)
	_zoom = clampf(_zoom * factor, _least_zoom, _most_zoom)
	_move_center(_center + before - to_world(screen))


## Keeps the map within reach, since empty space looks the same everywhere.
func _move_center(center: Vector2) -> void:
	_center = center.clamp(_area.position, _area.end)


func _held_direction(prefix: String) -> Vector2:
	var direction := Vector2.ZERO
	for part: Array in [["left", Vector2.LEFT], ["right", Vector2.RIGHT], ["up", Vector2.UP],
			["down", Vector2.DOWN]]:
		if battle.settings.is_held("%s_%s" % [prefix, part[0]]):
			direction += part[1]
	return direction.limit_length()


## Screen position that keyboard orders refer to.
func pointer() -> Vector2:
	return _pointer if _pointer_shown else get_viewport().get_mouse_position()


func move_pointer(pixels: Vector2) -> void:
	var view := get_viewport_rect().size
	if not _pointer_shown:
		_pointer_shown = true
		_pointer = view / 2.0
	var wanted := _pointer + pixels
	_pointer = wanted.clamp(Vector2.ZERO, view)
	# Pushing against the edge moves the view, so the whole map can be reached.
	pan(_pointer - wanted)


func hide_pointer() -> void:
	_pointer_shown = false


func _color(name: StringName) -> Color:
	return battle.settings.color(name)


func _draw_pointer() -> void:
	if not _pointer_shown:
		return
	for direction: Vector2 in [Vector2.UP, Vector2.DOWN, Vector2.LEFT, Vector2.RIGHT]:
		draw_line(_pointer + direction * 6.0, _pointer + direction * 20.0, Color.BLACK, 6.0)
		draw_line(_pointer + direction * 6.0, _pointer + direction * 20.0, _color(&"text"), 3.0)


func _draw_stars() -> void:
	var view := get_viewport_rect().size
	draw_rect(Rect2(Vector2.ZERO, view), _color(&"space"))
	for i in _stars.size():
		draw_rect(Rect2(_stars[i] * view, Vector2.ONE * (1.0 + i % 2)), Color(_color(&"text"), 0.12 + 0.05 * (i % 4)))


## `alert` goes on a second line. It is part of the label, or in a crowd it could end up under the
## name of another ship.
func _label(at: Vector2, text: String, color: Color, size: int, alert := "") -> void:
	_labels.append({at = at, text = text, color = color, alert = alert,
			size = roundi(maxi(14, size) * battle.settings.text_scale)})


## Draws every label, moving those that would cover another one.
func _draw_labels() -> void:
	var font := ThemeDB.fallback_font
	var wanted: Array[Rect2] = []
	for label in _labels:
		var area := font.get_string_size(label.text, HORIZONTAL_ALIGNMENT_LEFT, -1, label.size)
		if label.alert != "":
			var second := font.get_string_size(label.alert, HORIZONTAL_ALIGNMENT_LEFT, -1, label.size)
			area = Vector2(maxf(area.x, second.x), area.y + second.y)
		wanted.append(beside(Rect2(label.at - Vector2(area.x / 2.0, font.get_ascent(label.size)), area),
				_panels_over()))
	var placed := separate(wanted)
	for i in _labels.size():
		var label := _labels[i]
		if absf(placed[i].position.y - wanted[i].position.y) > 1.5 * font.get_height(label.size):
			# Far from what it names, so show where it belongs.
			draw_line(wanted[i].get_center(), placed[i].get_center(), Color(label.color, 0.6), 1.0, true)
	for i in _labels.size():
		var label := _labels[i]
		var start := placed[i].position + Vector2(0, font.get_ascent(label.size))
		_draw_line_of(label, label.text, label.color, start, placed[i].size.x)
		if label.alert != "":
			_draw_line_of(label, label.alert, _color(&"warning"),
					start + Vector2(0, font.get_height(label.size)), placed[i].size.x)
	_labels.clear()


## Moves each area down or up, as little as possible, until it covers none before it.
static func separate(wanted: Array[Rect2]) -> Array[Rect2]:
	var placed: Array[Rect2] = []
	for area in wanted:
		var best := area
		var best_shift := INF
		var shifts: Array[float] = [0.0]
		for other in placed:
			shifts.append(other.end.y - area.position.y)
			shifts.append(other.position.y - area.end.y)
		for shift in shifts:
			var moved := Rect2(area.position + Vector2(0, shift), area.size)
			# Slightly smaller, so that areas may touch.
			var is_free := not placed.any(func(other: Rect2) -> bool:
				return other.intersects(moved.grow(-0.1)))
			if is_free and absf(shift) < best_shift:
				best = moved
				best_shift = absf(shift)
		placed.append(best)
	return placed


## One centered line of a label. A dark edge keeps it readable over ships, planets and gunfire.
func _draw_line_of(label: Dictionary, text: String, color: Color, start: Vector2, width: float) -> void:
	var font := ThemeDB.fallback_font
	draw_string_outline(font, start, text, HORIZONTAL_ALIGNMENT_CENTER, width, label.size, 5, _color(&"space"))
	draw_string(font, start, text, HORIZONTAL_ALIGNMENT_CENTER, width, label.size, color)


## Moves a label sideways out from under a panel that covers part of it. The name of a ship that is
## itself behind the panel stays with the ship.
static func beside(area: Rect2, panels: Array[Rect2]) -> Rect2:
	for panel in panels:
		var middle := area.get_center().x
		if not area.intersects(panel) or (middle > panel.position.x and middle < panel.end.x):
			continue
		area.position.x = panel.end.x if middle >= panel.end.x else panel.position.x - area.size.x
	return area


# --- Space and ships ---

## The boundary and every body, each as {position, radius, safe_radius}.
func _draw_space(outline: PackedVector2Array, bodies: Array) -> void:
	for i in range(0, outline.size(), 2):
		draw_line(to_screen(outline[i]), to_screen(outline[(i + 1) % outline.size()]),
				Color(_color(&"warning"), 0.55), 1.2, true)

	for body: Dictionary in bodies:
		var middle := to_screen(body.position)
		var radius: float = float(body.radius) * _zoom
		draw_circle(middle, radius, Color("3a4148"), true, -1.0, true)
		draw_circle(middle + Vector2(-0.12, -0.12) * radius, radius * 0.85, Color("4a525a"),
				true, -1.0, true)
		draw_circle(middle, radius, _color(&"edge"), false, 1.5, true)
		_dashed_circle(middle, float(body.safe_radius) * _zoom, Color(_color(&"dim"), 0.6), 36)


func _ship_pixels(length: float) -> float:
	return maxf(length * _zoom, MIN_SHIP_PIXELS * (0.75 + 0.08 * length))


func _draw_hull(middle: Vector2, size: float, heading: float, color: Color, can_maneuver: bool,
		is_burning := false) -> void:
	var half: Array[Vector2] = HULL if can_maneuver else STATION
	var outline := PackedVector2Array(half)
	for i in range(half.size() - 1, -1, -1):
		outline.append(Vector2(half[i].x, -half[i].y))
	var placement := Transform2D(-heading, middle).scaled_local(Vector2(size, size))
	if can_maneuver:
		for side: float in [-0.045, 0.0, 0.045]:
			var nozzle := placement * PackedVector2Array([Vector2(-0.47, side - 0.017),
					Vector2(-0.55, side - 0.02), Vector2(-0.55, side + 0.02), Vector2(-0.47, side + 0.017)])
			draw_colored_polygon(nozzle, _color(&"warning") if is_burning else METAL)
	var points := placement * outline
	draw_colored_polygon(points, color)
	points.append(points[0])
	# From far away these lines would cover the whole hull, and with it the color of its side.
	draw_polyline(points, METAL.darkened(0.4), clampf(size * 0.012, 0.4, 1.5), true)
	if size > 60.0:
		draw_line(placement * Vector2(-0.3, 0.0), placement * Vector2(0.3, 0.0), METAL, size * 0.03, true)


## Marks what is chosen. Sides differ by shape as well as color: brackets for the player, a diamond
## for enemies.
func _draw_marker(middle: Vector2, reach: float, is_enemy: bool) -> void:
	if is_enemy:
		draw_polyline(PackedVector2Array([middle + Vector2(0, -reach), middle + Vector2(reach, 0),
				middle + Vector2(0, reach), middle + Vector2(-reach, 0), middle + Vector2(0, -reach)]),
				_color(&"warning"), 1.5, true)
		return
	for corner: Vector2 in [Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1)]:
		var at := middle + corner * reach * 0.8
		draw_polyline(PackedVector2Array([at - Vector2(corner.x * 7, 0), at,
				at - Vector2(0, corner.y * 7)]), _color(&"text"), 1.5, true)


func _dashed_circle(middle: Vector2, radius: float, color: Color, dashes: int) -> void:
	for i in dashes:
		var start := TAU * i / dashes
		draw_arc(middle, radius, start, start + TAU / dashes * 0.55, 6, color, 1.2, true)
