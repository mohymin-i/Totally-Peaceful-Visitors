class_name ShipArt
extends RefCounted
## What ships look like from above. Every class has several hull designs of one family: long, blocky
## hulls with chisel bows and stepped sides. Looks change nothing about how a ship fights.
##
## A design is drawn from the bow at x = 0.5 to the stern at x = -0.5, as shares of ship length.
## `half` is one side of the outline, and the other mirrors it. `decks` are raised blocks, `turrets`
## are gun mounts, and both are mirrored unless they lie on the center line. `engines` are nozzles.

## Relics: many steps, layered decks and several turrets.
const HEAVY_CRUISER: Array[Dictionary] = [
	{  # Three gun decks along a widening hull.
		half = [Vector2(0.50, 0.018), Vector2(0.43, 0.036), Vector2(0.25, 0.042), Vector2(0.23, 0.056),
			Vector2(0.09, 0.056), Vector2(0.06, 0.076), Vector2(-0.13, 0.076), Vector2(-0.15, 0.062),
			Vector2(-0.36, 0.062), Vector2(-0.38, 0.048), Vector2(-0.48, 0.048)],
		decks = [Rect2(-0.34, -0.026, 0.20, 0.052), Rect2(-0.30, -0.016, 0.12, 0.032)],
		turrets = [Vector2(-0.08, 0), Vector2(0.01, 0), Vector2(0.14, 0), Vector2(0.22, 0)],
		engines = [-0.026, 0.026]},
	{  # A split bow, with the hull hanging back between two prongs.
		half = [Vector2(0.33, 0.012), Vector2(0.35, 0.022), Vector2(0.50, 0.030), Vector2(0.47, 0.054),
			Vector2(0.28, 0.066), Vector2(0.20, 0.066), Vector2(0.17, 0.048), Vector2(-0.02, 0.048),
			Vector2(-0.05, 0.074), Vector2(-0.30, 0.074), Vector2(-0.33, 0.056), Vector2(-0.48, 0.056)],
		decks = [Rect2(-0.26, -0.030, 0.18, 0.060), Rect2(0.22, 0.030, 0.14, 0.020)],
		turrets = [Vector2(0.03, 0), Vector2(0.12, 0), Vector2(0.21, 0), Vector2(-0.38, 0)],
		engines = [-0.036, 0.0, 0.036]},
	{  # A long thin spine in front of a heavy stern castle.
		half = [Vector2(0.50, 0.014), Vector2(0.45, 0.028), Vector2(0.34, 0.028), Vector2(0.32, 0.040),
			Vector2(0.24, 0.040), Vector2(0.22, 0.030), Vector2(0.02, 0.030), Vector2(-0.01, 0.052),
			Vector2(-0.12, 0.052), Vector2(-0.15, 0.088), Vector2(-0.38, 0.088), Vector2(-0.41, 0.064),
			Vector2(-0.48, 0.064)],
		decks = [Rect2(-0.37, -0.046, 0.20, 0.092), Rect2(-0.33, -0.026, 0.12, 0.052)],
		turrets = [Vector2(-0.06, 0), Vector2(0.07, 0), Vector2(0.16, 0), Vector2(0.28, 0)],
		engines = [-0.044, -0.015, 0.015, 0.044]},
	{  # Armored shoulders behind the bow, a narrow waist and wide engines.
		half = [Vector2(0.50, 0.026), Vector2(0.42, 0.050), Vector2(0.36, 0.050), Vector2(0.33, 0.084),
			Vector2(0.12, 0.084), Vector2(0.09, 0.044), Vector2(-0.14, 0.044), Vector2(-0.17, 0.060),
			Vector2(-0.28, 0.060), Vector2(-0.31, 0.078), Vector2(-0.48, 0.078)],
		decks = [Rect2(-0.12, -0.024, 0.20, 0.048), Rect2(0.15, 0.048, 0.15, 0.024)],
		turrets = [Vector2(0.17, 0), Vector2(0.27, 0), Vector2(0.37, 0), Vector2(-0.22, 0)],
		engines = [-0.056, 0.0, 0.056]},
	{  # Gun galleries that stand off the hull on both sides.
		half = [Vector2(0.50, 0.020), Vector2(0.40, 0.046), Vector2(0.18, 0.046), Vector2(0.18, 0.062),
			Vector2(0.24, 0.072), Vector2(0.22, 0.092), Vector2(-0.18, 0.092), Vector2(-0.22, 0.072),
			Vector2(-0.16, 0.062), Vector2(-0.16, 0.050), Vector2(-0.40, 0.050), Vector2(-0.42, 0.036),
			Vector2(-0.48, 0.036)],
		decks = [Rect2(-0.38, -0.028, 0.16, 0.056), Rect2(-0.12, 0.066, 0.28, 0.016)],
		turrets = [Vector2(-0.12, 0), Vector2(-0.02, 0), Vector2(0.08, 0), Vector2(0.28, 0)],
		engines = [-0.018, 0.018]},
]

## Modern: fewer angles, thicker plates and one turret.
const LIGHT_FRIGATE: Array[Dictionary] = [
	{  # The plain copy of an old hull.
		half = [Vector2(0.50, 0.032), Vector2(0.36, 0.060), Vector2(0.06, 0.068), Vector2(0.03, 0.090),
			Vector2(-0.30, 0.090), Vector2(-0.33, 0.066), Vector2(-0.48, 0.066)],
		decks = [Rect2(-0.28, -0.036, 0.24, 0.072)], turrets = [Vector2(0.14, 0)],
		engines = [-0.034, 0.034]},
	{  # A heavy bow on a narrow body.
		half = [Vector2(0.50, 0.050), Vector2(0.44, 0.092), Vector2(0.20, 0.092), Vector2(0.16, 0.052),
			Vector2(-0.32, 0.052), Vector2(-0.35, 0.074), Vector2(-0.48, 0.074)],
		decks = [Rect2(-0.24, -0.028, 0.20, 0.056)], turrets = [Vector2(0.30, 0)],
		engines = [-0.040, 0.040]},
	{  # All engine: a slim bow and a broad stern.
		half = [Vector2(0.50, 0.026), Vector2(0.40, 0.042), Vector2(0.02, 0.046), Vector2(-0.04, 0.078),
			Vector2(-0.20, 0.078), Vector2(-0.24, 0.110), Vector2(-0.48, 0.110)],
		decks = [Rect2(-0.18, -0.034, 0.16, 0.068)], turrets = [Vector2(0.16, 0)],
		engines = [-0.076, 0.0, 0.076]},
	{  # Two short prongs around a boarding hatch.
		half = [Vector2(0.36, 0.018), Vector2(0.38, 0.034), Vector2(0.50, 0.042), Vector2(0.46, 0.078),
			Vector2(0.14, 0.084), Vector2(0.10, 0.060), Vector2(-0.34, 0.060), Vector2(-0.36, 0.080),
			Vector2(-0.48, 0.080)],
		decks = [Rect2(-0.30, -0.030, 0.22, 0.060)], turrets = [Vector2(0.08, 0)],
		engines = [-0.044, 0.044]},
	{  # Cargo blocks bolted to the middle of a slender hull.
		half = [Vector2(0.50, 0.028), Vector2(0.38, 0.050), Vector2(0.20, 0.050), Vector2(0.20, 0.104),
			Vector2(-0.02, 0.104), Vector2(-0.02, 0.050), Vector2(-0.40, 0.050), Vector2(-0.48, 0.040)],
		decks = [Rect2(-0.32, -0.030, 0.20, 0.060), Rect2(0.02, 0.060, 0.14, 0.032)],
		turrets = [Vector2(0.28, 0)], engines = [0.0]},
	{  # A short, thick hull that steps down twice toward the bow.
		half = [Vector2(0.50, 0.040), Vector2(0.45, 0.056), Vector2(0.28, 0.056), Vector2(0.25, 0.080),
			Vector2(0.04, 0.080), Vector2(0.01, 0.106), Vector2(-0.36, 0.106), Vector2(-0.48, 0.076)],
		decks = [Rect2(-0.32, -0.046, 0.18, 0.092)], turrets = [Vector2(0.12, 0)],
		engines = [-0.040, 0.040]},
]

## Stations have no bow, so they look the same from both ends.
const STATION: Array[Dictionary] = [
	{  # A cross of docks.
		half = [Vector2(0.50, 0.10), Vector2(0.22, 0.10), Vector2(0.22, 0.26), Vector2(0.10, 0.26),
			Vector2(0.10, 0.46), Vector2(-0.10, 0.46), Vector2(-0.10, 0.26), Vector2(-0.22, 0.26),
			Vector2(-0.22, 0.10), Vector2(-0.50, 0.10)],
		decks = [Rect2(-0.14, -0.14, 0.28, 0.28)], turrets = [], engines = []},
	{  # Two long warehouses joined by a hub.
		half = [Vector2(0.16, 0.12), Vector2(0.16, 0.22), Vector2(0.46, 0.22), Vector2(0.50, 0.26),
			Vector2(0.50, 0.38), Vector2(0.44, 0.42), Vector2(-0.44, 0.42), Vector2(-0.50, 0.38),
			Vector2(-0.50, 0.26), Vector2(-0.46, 0.22), Vector2(-0.16, 0.22), Vector2(-0.16, 0.12)],
		decks = [Rect2(-0.08, -0.08, 0.16, 0.16), Rect2(-0.36, 0.28, 0.72, 0.08)], turrets = [],
		engines = []},
	{  # A fortified block with piers at its corners.
		half = [Vector2(0.50, 0.08), Vector2(0.34, 0.08), Vector2(0.34, 0.20), Vector2(0.44, 0.30),
			Vector2(0.34, 0.42), Vector2(0.22, 0.32), Vector2(-0.22, 0.32), Vector2(-0.34, 0.42),
			Vector2(-0.44, 0.30), Vector2(-0.34, 0.20), Vector2(-0.34, 0.08), Vector2(-0.50, 0.08)],
		decks = [Rect2(-0.20, -0.16, 0.40, 0.32)], turrets = [], engines = []},
]


static func designs(ship_class: String) -> Array[Dictionary]:
	match ship_class:
		"heavy_cruiser":
			return HEAVY_CRUISER
		"light_frigate":
			return LIGHT_FRIGATE
	return STATION


## A ship keeps its looks from battle to battle and under any owner, so they depend on its name.
static func design_of(ship: Dictionary) -> Dictionary:
	var choices := designs(ship["class"])
	return choices[String(ship.name).hash() % choices.size()]


## Where a painted band goes, so that even ships of one design differ.
static func stripe_of(ship: Dictionary) -> float:
	return 0.30 - 0.04 * (String(ship.name).hash() / 97 % 5)


## The whole hull as a closed shape.
static func outline(design: Dictionary) -> PackedVector2Array:
	var points := PackedVector2Array(design.half)
	for i in range(design.half.size() - 1, -1, -1):
		points.append(Vector2(design.half[i].x, -design.half[i].y))
	return points


## How far the hull reaches to each side of its center line.
static func half_width(design: Dictionary) -> float:
	var widest := 0.0
	for point: Vector2 in design.half:
		widest = maxf(widest, point.y)
	return widest


## Half the width of the hull at one place along it.
static func half_width_at(design: Dictionary, x: float) -> float:
	var narrowest := INF
	for i: int in design.half.size() - 1:
		var a: Vector2 = design.half[i]
		var b: Vector2 = design.half[i + 1]
		if x <= maxf(a.x, b.x) and x >= minf(a.x, b.x) and a.x != b.x:
			narrowest = minf(narrowest, lerpf(a.y, b.y, (x - a.x) / (b.x - a.x)))
	return 0.0 if narrowest == INF else narrowest
