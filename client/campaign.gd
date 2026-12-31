class_name CampaignView
extends Node
## Runs the campaign between battles and turns input into orders. Like BattleView it holds no game
## rules, and it only ever sees what the player knows.

const DAYS_PER_SECOND := 10.0
## Events about the player that do not stop the date: the story has windows of its own for some, and
## the player already knows how a battle went that they commanded.
const BATTLE_EVENTS: Array[String] = ["battle", "ship_lost", "ship_captured", "ship_recovered",
		"prisoners_taken", "fleet_lost", "band_destroyed"]
const PRONOUNS: Array[Array] = [["they", "them", "their"], ["she", "her", "her"], ["he", "him", "his"]]
const AUTOSAVE := "autosave.json"
## Exists while a last stand is remembered, until a campaign begins with that reputation.
const LEGEND := "legend"
## Saves made before each key battle, for players who are told that there is no hope left. This many
## are kept, over all campaigns.
const MOST_POINTS := 60

var battle: BattleView
var map: StarMap
var panels: CampaignPanels

## Null while no campaign is open.
var sim: CampaignSim
## Whether the star map is on screen, and whether a battle of this campaign is.
var active := false
var fighting := false
## Whether the date is advancing.
var running := false
var state: Dictionary = {}
var systems: Array = []
var parties: Array = []
var fleets: Array = []
## The chosen system, and the number of the chosen fleet, or -1.
var system := -1
var fleet := -1
## Where to save. Tests replace it, so that they never touch a player's campaign.
var save_dir := "user://campaign"

var _due := 0.0
## Battles that the player commanded, as [system, day].
var _commanded: Array = []
## Windows still to be shown, one after another.
var _windows: Array[Callable] = []
## Whether the end of this campaign has been dealt with.
var _ended := false


## Runs before the panels start, and they need all of these.
func _enter_tree() -> void:
	battle = get_parent()
	map = $"../StarMap"
	map.campaign = self
	map.battle = battle
	panels = $"../Layer/CampaignPanels"
	panels.campaign = self


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST and active:
		autosave()


# --- Starting and saving ---

## With `legend`, everyone remembers the last stand of an earlier campaign.
func begin(admiral: String, pronouns: PackedStringArray, relaxed: bool, legend := false) -> void:
	var fresh := CampaignSim.new()
	var error := fresh.start(battle.data_dir, int(Time.get_unix_time_from_system()))
	if error != "":
		battle.hud.show_error(error)
		return
	fresh.set_admiral(admiral, pronouns, relaxed, legend,
			int(Time.get_unix_time_from_system() * 1000.0))
	_open(fresh)
	autosave()
	_save_point()
	panels.show_welcome()


## Starts over as the same admiral, with the reputation they began with.
func restart() -> void:
	begin(state.admiral, state.pronouns, state.relaxed, state.legend)


func resume(file := AUTOSAVE) -> void:
	var saved := CampaignSim.new()
	var error := saved.load(battle.data_dir, FileAccess.get_file_as_string(save_dir.path_join(file)))
	if error != "":
		battle.hud.show_error(error)
		return
	_open(saved)
	if state.outcome == "lost":
		_windows.append(panels.show_loss)
	elif state.hope == "none":
		_windows.append(panels.show_hopeless)
	_next_window()


func _open(opened: CampaignSim) -> void:
	sim = opened
	fighting = false
	fleet = -1
	_commanded.clear()
	_windows.clear()
	refresh()
	_ended = state.outcome != "ongoing"
	system = state.seat
	_show_map()
	panels.forget_messages()
	# The panels have to find their places before the map can be fitted between them.
	await get_tree().process_frame
	if active:
		map.open_at(system)


func _show_map() -> void:
	battle.close_battle()
	battle.map.hide()
	battle.hud.hide_panels()
	active = true
	running = false
	map.show()
	refresh()
	panels.show()


## Saves and puts the campaign away. Safe at any time.
func close() -> void:
	if active:
		autosave()
	active = false
	fighting = false
	running = false
	sim = null
	systems = []
	fleets = []
	map.hide()
	panels.hide()
	battle.map.show()


func autosave() -> void:
	write_save(AUTOSAVE)


## Replaces the file in one step, so that a crash cannot leave half of one. Returns whether it worked.
func write_save(file: String) -> bool:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(save_dir))
	var path := save_dir.path_join(file)
	var written := FileAccess.open(path + ".new", FileAccess.WRITE)
	var stored := written != null and written.store_string(sim.save())
	if written != null:
		written.close()
	if not stored or DirAccess.rename_absolute(ProjectSettings.globalize_path(path + ".new"),
			ProjectSettings.globalize_path(path)) != OK:
		panels.announce("The campaign could not be saved. Is the disk full?")
		return false
	return true


func has_autosave() -> bool:
	return FileAccess.file_exists(save_dir.path_join(AUTOSAVE))


## Saves the player made in a relaxed campaign, newest first, as file names.
func list_saves() -> Array:
	var files := _files("save_")
	files.sort_custom(func(a: String, b: String) -> bool: return a.naturalnocasecmp_to(b) > 0)
	return files


func _files(prefix: String) -> Array:
	var files := Array(DirAccess.get_files_at(save_dir)) if DirAccess.dir_exists_absolute(
			ProjectSettings.globalize_path(save_dir)) else []
	return files.filter(func(file: String) -> bool:
		return file.begins_with(prefix) and file.get_extension() == "json")


func save_as_new() -> bool:
	return write_save("save_%d_day_%d.json" % [int(Time.get_unix_time_from_system() * 10.0), state.day])


func delete_save(file: String) -> void:
	if file in list_saves():
		DirAccess.remove_absolute(ProjectSettings.globalize_path(save_dir.path_join(file)))


## Remembers how things stand, unless they already look bad.
func _save_point() -> void:
	if state.hope != "some" or state.weak_since >= 0:
		return
	write_save("point_%d_%d.json" % [state.campaign, state.day])
	var points := _files("point_")
	points.sort_custom(func(a: String, b: String) -> bool: return a.naturalnocasecmp_to(b) > 0)
	for file: String in points.slice(MOST_POINTS):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(save_dir.path_join(file)))


## The save points of this campaign as [file, day], newest first.
func list_points() -> Array:
	var prefix := "point_%d_" % state.campaign
	var points: Array = _files(prefix).map(func(file: String) -> Array:
		return [file, int(file.trim_prefix(prefix))])
	points.sort_custom(func(a: Array, b: Array) -> bool: return a[1] > b[1])
	return points


## Goes back to a save point. What came after it never happened.
func go_back(file: String) -> void:
	resume(file)
	for point: Array in list_points():
		if point[1] > state.day:
			DirAccess.remove_absolute(ProjectSettings.globalize_path(save_dir.path_join(point[0])))
	autosave()


func fight_on() -> void:
	give(sim.fight_on(), "Your crews have voted to stay")


func has_legend() -> bool:
	return FileAccess.file_exists(save_dir.path_join(LEGEND))


func use_legend() -> void:
	DirAccess.remove_absolute(ProjectSettings.globalize_path(save_dir.path_join(LEGEND)))


## Whoever chose a last stand is remembered, however it ended.
func _note_end() -> void:
	if _ended or state.outcome == "ongoing":
		return
	_ended = true
	if state.fought_on:
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(save_dir))
		FileAccess.open(save_dir.path_join(LEGEND), FileAccess.WRITE)
	if state.outcome == "lost":
		_windows.append(panels.show_loss)


# --- Time ---

func _process(delta: float) -> void:
	if not active:
		return
	if running and battle.hud.is_blocking():
		running = false
	if running:
		_due += delta * DAYS_PER_SECOND
		while running and _due >= 1.0:
			_due -= 1.0
			advance_day()
	panels.update()


func toggle_running() -> void:
	if battle.hud.is_blocking():
		return
	running = not running
	_due = 0.0
	if not running:
		autosave()


## Advances by one day, and stops the date if anything needs the player.
func advance_day() -> void:
	sim.step()
	refresh()
	var stop := false
	for event: Dictionary in sim.get_news():
		panels.log_line(NewsText.line(self, event))
		if event.kind in NewsText.STORY:
			_windows.append(panels.show_event.bind(event))
			stop = true
			if event.kind == "key_battle_near":
				_save_point()
		elif (event.who == 0 or event.other == 0) and not (event.kind in BATTLE_EVENTS
				and [event.at, event.day] in _commanded):
			stop = true
	_note_end()
	if state.outcome == "ongoing" and state.hope == "none":
		_windows.append(panels.show_hopeless)
	if stop or not _windows.is_empty() or not sim.get_battle().is_empty():
		running = false
		autosave()
		_next_window()


## Shows whatever is still waiting for the player: windows first, and then a battle.
func _next_window() -> void:
	if not active:
		return
	if not _windows.is_empty():
		_windows.pop_front().call()
	elif not sim.get_battle().is_empty():
		panels.show_battle(sim.get_battle())


## Closes a window of the queue.
func continue_queue() -> void:
	_next_window()


func refresh() -> void:
	state = sim.get_state()
	systems = sim.get_systems()
	parties = sim.get_parties()
	fleets = sim.get_fleets()
	if fleet_info().is_empty():
		fleet = fleets[0].id if not fleets.is_empty() else -1


# --- Battles ---

## Hands the waiting battle over to BattleView.
func command_battle() -> void:
	active = false
	fighting = true
	map.hide()
	panels.hide()
	battle.map.show()
	battle.new_battle(0)


## Leaves it to the automatic commanders. The news comes home like any other.
func delegate_battle() -> void:
	var at: int = sim.get_battle().at
	sim.fight()
	refresh()
	autosave()
	panels.announce("Your captains command at %s, and the news needs %s." % [systems[at].name,
			NewsText.days(maxi(1, sim.courier_days(at)))])
	_next_window()


## Takes the result of a finished battle back to the map.
func finish_battle() -> void:
	_commanded.append([sim.get_battle().at, state.day])
	battle.sim.conclude(sim)
	fighting = false
	_show_map()
	_note_end()
	autosave()
	_next_window()


# --- What the player chooses ---

func fleet_info() -> Dictionary:
	for info: Dictionary in fleets:
		if info.id == fleet:
			return info
	return {}


## Own fleets that were last seen in a system.
func fleets_at(index: int) -> Array:
	return fleets.filter(func(info: Dictionary) -> bool: return info.at == index)


## The number and name of a fleet: its flagship, or else its first ship.
func fleet_name(info: Dictionary) -> String:
	if info.ships.is_empty():
		return "A fleet"
	var lead: Dictionary = info.ships[0]
	for ship: Dictionary in info.ships:
		if ship.flagship:
			lead = ship
	return lead.name if info.ships.size() == 1 else "%s and %d more" % [lead.name, info.ships.size() - 1]


func fleet_place(info: Dictionary) -> String:
	if info.next >= 0:
		return "%s from %s" % [NewsText.days(info.arrives_day - state.day), systems[info.next].name]
	if info.at >= 0:
		var age: int = state.day - info.seen_day
		return "at %s%s" % [systems[info.at].name, "" if age == 0 else ", %s ago" % NewsText.days(age)]
	return "sent to %s on day %d" % [systems[info.sent_to].name, info.sent_day] if info.sent_to >= 0 \
			else "on its way"


func color_of(party: int) -> Color:
	return battle.settings.color(&"player" if party == 0
			else &"enemy" if parties[party].at_war else &"dim")


func select_system(index: int) -> void:
	if index < 0 or index >= systems.size():
		return
	system = index
	map.bring_into_view(index)


func cycle_system(direction: int) -> void:
	select_system(posmod(system + direction, systems.size()))
	panels.announce(panels.describe_system(system))


func select_fleet(id: int) -> void:
	fleet = id
	var info := fleet_info()
	if info.get("at", -1) >= 0:
		select_system(info.at)


## The systems on the way from the chosen fleet to the chosen system.
func planned_route() -> Array:
	var info := fleet_info()
	if info.is_empty() or system < 0:
		return []
	var from: int = info.next if info.next >= 0 else info.at
	return [] if from < 0 or from == system else [from] + sim.find_route(from, system)


## Reports what became of an order, and shows its effects. `at` is where it has to be carried out.
func give(refusal: String, done: String, at := -1) -> void:
	if refusal != "":
		panels.announce("Not possible: %s." % refusal)
		return
	refresh()
	_note_end()
	var delay := sim.courier_days(at) if at >= 0 else 0
	panels.announce(done + ("." if delay == 0 else ". The order needs %s to arrive.%s" % [
			NewsText.days(delay), courier_risk(at)]))
	autosave()
	_next_window()


## A warning if an order for a system may be caught on the way, as far as the player knows.
func courier_risk(at: int) -> String:
	var places: Array = sim.courier_dangers(at).map(
			func(stop: int) -> String: return systems[stop].name)
	return "" if places.is_empty() else " Enemies at %s may catch the courier." % " and ".join(places)


func _unhandled_input(event: InputEvent) -> void:
	if not active or battle.hud.is_blocking():
		return
	if event is InputEventMouseMotion:
		map.hide_pointer()
		if battle.settings.is_held("map_pan"):
			map.pan(event.relative)
	elif event is InputEventMouseButton and event.button_index in [MOUSE_BUTTON_WHEEL_UP,
			MOUSE_BUTTON_WHEEL_DOWN]:
		if event.pressed:
			map.zoom_at(event.position, BattleView.ZOOM_STEP if event.button_index == MOUSE_BUTTON_WHEEL_UP
					else 1.0 / BattleView.ZOOM_STEP)
	elif (event is InputEventMouseButton or event is InputEventKey) and event.is_pressed() \
			and not event.is_echo():
		_on_action(battle.settings.action_for(event), event)


func _on_action(action: String, event: InputEvent) -> void:
	var at: Vector2 = event.position if event is InputEventMouseButton else map.pointer()
	match action:
		"map_select", "pointer_select":
			var hit := map.system_at(at)
			if hit >= 0:
				select_system(hit)
				if action == "pointer_select":
					panels.announce(panels.describe_system(hit))
		"map_order":
			var hit := map.system_at(at)
			if hit >= 0:
				select_system(hit)
				panels.ask_send()
		"set_course":
			panels.ask_send()
		"pause":
			toggle_running()
		"next_target":
			cycle_system(1)
		"previous_target":
			cycle_system(-1)
		"report":
			panels.show_report()
		"help":
			panels.show_help()
		"messages":
			panels.show_news()
		"hide_panels":
			panels.toggle()
		"reset_view":
			map.reset()
		"zoom_in":
			map.zoom_at(at, BattleView.ZOOM_STEP)
		"zoom_out":
			map.zoom_at(at, 1.0 / BattleView.ZOOM_STEP)
		_:
			if action.begins_with("ship_"):
				var number := int(action.trim_prefix("ship_")) - 1
				if number < fleets.size():
					select_fleet(fleets[number].id)
					panels.announce("%s, %s." % [fleet_name(fleets[number]), fleet_place(fleets[number])])
