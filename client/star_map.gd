class_name StarMap
extends MapView
## Draws the arm of the galaxy as the player knows it. Every ruler has a shape as well as a color.

const PICK_PIXELS := 26.0
const SYMBOL := 9.0
## The shape of each ruler, by party id or else by kind. The help names them too.
const SHAPES: Dictionary = {player = "disc", greens = "square", purples = "hexagon",
		yellows = "triangle", independent = "ring", pirates = "cross"}

var campaign: CampaignView


func _init() -> void:
	_least_zoom = 1.5
	_most_zoom = 30.0


func reset() -> void:
	if campaign.systems.is_empty():
		return
	var area := Rect2(_place(0), Vector2.ZERO)
	for i in campaign.systems.size():
		area = area.expand(_place(i))
	_area = area
	var view := get_viewport_rect().size
	var free := campaign.panels.free_area()
	var margin := Vector2(90, 50)
	_zoom = clampf(minf((free.size.x - margin.x) / area.size.x, (free.size.y - margin.y) / area.size.y),
			_least_zoom, _most_zoom)
	# The panels leave more room on one side, so the middle of the map goes to the middle of that.
	var shift := (free.get_center() - view / 2.0) / _zoom
	_center = area.get_center() - Vector2(shift.x, -shift.y)


## The first view of a campaign: everything, or with large text only as much as names have room for.
func open_at(system: int) -> void:
	reset()
	var wanted := 2.6 * battle.settings.text_scale
	if _zoom < wanted:
		zoom_at(campaign.panels.free_area().get_center(), wanted / _zoom)
		pan(campaign.panels.free_area().get_center() - to_screen(_place(system)))


## Moves the view only if a system is hidden or behind a panel.
func bring_into_view(system: int) -> void:
	var at := to_screen(_place(system))
	var free := campaign.panels.free_area().grow(-30.0)
	if not free.has_point(at):
		pan(free.get_center() - at)


## Systems are listed with south below, and the view counts upward.
func _place(system: int) -> Vector2:
	var position_: Vector2 = campaign.systems[system].position
	return Vector2(position_.x, -position_.y)


## System under a screen position, or -1.
func system_at(screen: Vector2) -> int:
	var best := -1
	var best_distance := PICK_PIXELS
	for i in campaign.systems.size():
		var distance := to_screen(_place(i)).distance_to(screen)
		if distance < best_distance:
			best = i
			best_distance = distance
	return best


func shape_of(party: int) -> String:
	var about: Dictionary = campaign.parties[party]
	return SHAPES.get(about.id, SHAPES.get(about.kind, "ring"))


func _process(delta: float) -> void:
	if visible:
		_follow_keys(delta)
		queue_redraw()


func _panels_over() -> Array[Rect2]:
	return campaign.panels.side_panels()


func _draw() -> void:
	if battle == null or campaign == null or campaign.systems.is_empty():
		return
	_draw_stars()
	_draw_routes()
	for i in campaign.systems.size():
		_draw_system(i)
	for fleet: Dictionary in campaign.fleets:
		_draw_traveler(fleet)
	_draw_distances(_draw_names())
	_draw_labels()
	_draw_pointer()


func _draw_routes() -> void:
	var on_course: Array = campaign.planned_route()
	for i in campaign.systems.size():
		for route: Dictionary in campaign.systems[i].routes:
			var chosen: bool = campaign.system in [i, route.to]
			if i > route.to:
				continue
			var from := to_screen(_place(i))
			var to := to_screen(_place(route.to))
			var planned: bool = absi(on_course.find(i) - on_course.find(route.to)) == 1 \
					and i in on_course and route.to in on_course
			draw_line(from, to, Color(_color(&"text" if chosen else &"dim"), 0.8 if chosen else 0.3),
					2.0 if chosen else 1.0, true)
			if planned:
				draw_dashed_line(from, to, _color(&"warning"), 4.0, 10.0)


func _draw_system(index: int) -> void:
	var system: Dictionary = campaign.systems[index]
	var at := to_screen(_place(index))
	var size := SYMBOL * clampf(sqrt(_zoom / 3.0), 0.8, 1.8)
	draw_circle(at, size + 4.0, _color(&"space"))
	_draw_symbol(shape_of(system.owner), at, size, campaign.color_of(system.owner))
	if index == campaign.system:
		draw_circle(at, size + 7.0, _color(&"text"), false, 3.0, true)
	var key: Dictionary = campaign.state.key_battle
	if not key.is_empty() and key.at == index:
		# Four marks around it, so that it stands out without its color.
		for direction: Vector2 in [Vector2(1, 1), Vector2(-1, 1), Vector2(1, -1), Vector2(-1, -1)]:
			var corner := at + direction * (size + 9.0)
			draw_line(corner, corner - Vector2(direction.x * 9.0, 0), _color(&"warning"), 3.0)
			draw_line(corner, corner - Vector2(0, direction.y * 9.0), _color(&"warning"), 3.0)
	# Own fleets sit on the upper right, and others on the upper left.
	var own := campaign.fleets_at(index).size()
	if own > 0:
		_draw_fleet(at + Vector2(size + 9.0, -size - 5.0), _color(&"player"), true)
	if not system.fleets.is_empty():
		var hostile: bool = system.fleets.any(
				func(fleet: Dictionary) -> bool: return campaign.parties[fleet.owner].at_war)
		_draw_fleet(at + Vector2(-size - 9.0, -size - 5.0), _color(&"enemy" if hostile else &"dim"), false)


## A small arrowhead with a notch. Own fleets are filled and point right.
func _draw_fleet(at: Vector2, color: Color, own: bool) -> void:
	var side := 1.0 if own else -1.0
	var points := PackedVector2Array([at + Vector2(7 * side, 0), at + Vector2(-6 * side, 5),
			at + Vector2(-3 * side, 0), at + Vector2(-6 * side, -5)])
	if own:
		draw_colored_polygon(points, color)
	points.append(points[0])
	draw_polyline(points, color, 2.0, true)


## The admiral's own fleet between two systems. Nobody knows where any other is.
func _draw_traveler(fleet: Dictionary) -> void:
	if fleet.next < 0 or fleet.left < 0:
		return
	var days := maxi(1, campaign.sim.travel_days(fleet.left, fleet.next))
	var left: int = fleet.arrives_day - campaign.state.day
	var at := to_screen(_place(fleet.left)).lerp(to_screen(_place(fleet.next)),
			clampf(1.0 - float(left) / days, 0.1, 0.9))
	draw_circle(at, 11.0, _color(&"space"))
	_draw_fleet(at, _color(&"player"), true)
	_label(at + Vector2(0, 24), "%s to %s" % [NewsText.days(left), campaign.systems[fleet.next].name],
			_color(&"text"), 12)


func _draw_symbol(shape: String, at: Vector2, size: float, color: Color) -> void:
	var sides: Dictionary = {square = 4, hexagon = 6, triangle = 3}
	match shape:
		"disc":
			draw_circle(at, size, color)
			draw_circle(at, size * 0.35, _color(&"space"))
		"ring":
			draw_circle(at, size * 0.8, color, false, 3.0, true)
		"cross":
			draw_line(at - Vector2(size, size) * 0.8, at + Vector2(size, size) * 0.8, color, 4.0)
			draw_line(at - Vector2(size, -size) * 0.8, at + Vector2(size, -size) * 0.8, color, 4.0)
		_:
			var points := PackedVector2Array()
			var count: int = sides[shape]
			for i in count:
				points.append(at + Vector2.from_angle(TAU * i / count
						+ (PI / 4.0 if count == 4 else -PI / 2.0)) * size * (1.2 if count != 6 else 1.05))
			draw_colored_polygon(points, color)


## Names as many systems as fit, the most important first. The rest appear when zooming in, and every
## one is in the list of systems. Returns the places they take up.
func _draw_names() -> Array[Rect2]:
	var order: Array = range(campaign.systems.size())
	var weight: Dictionary = {}
	for i: int in order:
		var key: Dictionary = campaign.state.key_battle
		weight[i] = (8 if i == campaign.system else 0) + (4 if not key.is_empty() and key.at == i else 0) \
				+ (2 if not campaign.fleets_at(i).is_empty() else 0) \
				+ (1 if campaign.systems[i].owner == 0 else 0)
	order.sort_custom(func(a: int, b: int) -> bool:
		return weight[a] > weight[b] if weight[a] != weight[b] else a < b)
	var font := ThemeDB.fallback_font
	var size := roundi(13 * battle.settings.text_scale)
	var taken: Array[Rect2] = []
	for i: int in order:
		var text: String = campaign.systems[i].name
		var age: int = campaign.state.day - campaign.systems[i].day
		if age > 0:
			text += ", %dd" % age
		var area := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, size)
		var at := to_screen(_place(i)) + Vector2(-area.x / 2.0, 16.0)
		var place := Rect2(at, area)
		if weight[i] < 4 and taken.any(func(other: Rect2) -> bool: return other.intersects(place)):
			continue
		taken.append(place)
		var start := at + Vector2(0, font.get_ascent(size))
		draw_string_outline(font, start, text, HORIZONTAL_ALIGNMENT_LEFT, -1, size, 5, _color(&"space"))
		draw_string(font, start, text, HORIZONTAL_ALIGNMENT_LEFT, -1, size,
				_color(&"text" if weight[i] > 0 else &"dim"))
	return taken


## How many days away the neighbors of the chosen system are, wherever on the way there is room.
func _draw_distances(taken: Array[Rect2]) -> void:
	if campaign.system < 0:
		return
	var font := ThemeDB.fallback_font
	var size := roundi(12 * battle.settings.text_scale)
	var from := to_screen(_place(campaign.system))
	for route: Dictionary in campaign.systems[campaign.system].routes:
		var text := "%dd" % route.days
		var area := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, size)
		var place := Rect2()
		for share: float in [0.5, 0.4, 0.6, 0.7, 0.3, 0.5]:
			place = Rect2(from.lerp(to_screen(_place(route.to)), share) - area / 2.0, area)
			if not taken.any(func(other: Rect2) -> bool: return other.intersects(place)):
				break
		taken.append(place)
		var start := place.position + Vector2(0, font.get_ascent(size))
		draw_string_outline(font, start, text, HORIZONTAL_ALIGNMENT_LEFT, -1, size, 6, _color(&"space"))
		draw_string(font, start, text, HORIZONTAL_ALIGNMENT_LEFT, -1, size, _color(&"text"))
