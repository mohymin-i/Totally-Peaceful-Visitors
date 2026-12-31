class_name CampaignPanels
extends Control
## Panels and windows of the campaign. Windows and widgets come from Hud, so that both halves of the
## game look and behave the same.

const LOG_LINES := 5
const AID: Array[int] = [10, 25, 50]

var campaign: CampaignView
var hud: Hud

var _column: VBoxContainer
var _top: PanelContainer
var _advance: Button
var _save: Button
var _status: Label
var _task: Label
var _middle: HBoxContainer
var _left: ScrollContainer
var _right: ScrollContainer
var _fleets: VBoxContainer
var _details: VBoxContainer
var _log_panel: PanelContainer
var _log: Label
var _latest: Label
var _hide: Button
var _lines: Array[String] = []
## What each column shows now, so that it is only rebuilt when that changes.
var _shown: Dictionary = {}


## Called by Hud once it can make widgets.
func build(owner_: Hud) -> void:
	hud = owner_
	_column = VBoxContainer.new()
	_column.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT, Control.PRESET_MODE_MINSIZE, 12)
	_column.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_column.add_theme_constant_override("separation", 8)
	add_child(_column)
	_build_top_bar()
	_middle = HBoxContainer.new()
	_middle.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_middle.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_column.add_child(_middle)
	_left = hud.make_scroll(_middle)
	_left.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	var left := VBoxContainer.new()
	left.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_left.add_child(left)
	_fleets = VBoxContainer.new()
	hud.make_panel(_fleets, left)
	_build_map_buttons(left)
	var gap := Control.new()
	gap.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	gap.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_middle.add_child(gap)
	_right = hud.make_scroll(_middle)
	_right.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	_details = VBoxContainer.new()
	hud.make_panel(_details, _right).size_flags_horizontal = Control.SIZE_EXPAND_FILL
	var news := VBoxContainer.new()
	_log_panel = hud.make_panel(news, _column)
	_log_panel.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
	_log = _text(news, "", 14)
	_log.add_theme_color_override("font_color", campaign.battle.settings.color(&"dim"))
	_latest = _text(news, "", 15)
	_latest.set(&"accessibility_live", Hud.LIVE_POLITE)
	_log_panel.hide()  # Until there is something to read.
	hide()


func _build_top_bar() -> void:
	var row := HFlowContainer.new()
	row.add_theme_constant_override("h_separation", 12)
	_top = hud.make_panel(row, _column)
	_advance = hud.make_button("Advance", campaign.toggle_running)
	hud.add_tip(_advance, "pause", "let days pass until something needs you, or stop.")
	row.add_child(_advance)
	row.add_child(hud.make_button("One day", func() -> void: campaign.advance_day(),
			"Advance the date by one day."))
	for entry: Array in [
			["News", "messages", show_news, "read everything you have heard, with dates."],
			["Report", "report", show_report, "read the whole situation in words."],
			["Help", "help", show_help, "read how the campaign works."]]:
		var button := hud.make_button(entry[0], entry[2])
		hud.add_tip(button, entry[1], entry[3])
		row.add_child(button)
	row.add_child(hud.make_button("Systems", show_systems, "Choose a system from a list."))
	row.add_child(hud.make_button("Powers", show_powers,
			"Everyone in the arm: opinions, letters, prisoners and lost ships."))
	_save = hud.make_button("Save or load", show_saves, "Only relaxed campaigns can be saved freely.")
	row.add_child(_save)
	row.add_child(hud.make_button("Settings", func() -> void: hud.show_settings(),
			"Escape: text size, contrast, motion, controls and more."))
	_hide = hud.make_button("Hide panels", toggle)
	hud.add_tip(_hide, "hide_panels", "show more of the map, or bring the panels back.")
	row.add_child(_hide)
	_status = hud.add_label(row, 15)
	_task = hud.add_label(row, 15)


## Everything the map needs, for players who use only one mouse button and no keyboard.
func _build_map_buttons(parent: Control) -> void:
	var row := HFlowContainer.new()
	hud.make_panel(row, parent)
	var map := campaign.map
	var middle := func() -> Vector2: return free_area().get_center()
	for entry: Array in [
			["Left", "pan_left", func() -> void: map.pan(Vector2(Hud.PAN_STEP, 0))],
			["Right", "pan_right", func() -> void: map.pan(Vector2(-Hud.PAN_STEP, 0))],
			["Up", "pan_up", func() -> void: map.pan(Vector2(0, Hud.PAN_STEP))],
			["Down", "pan_down", func() -> void: map.pan(Vector2(0, -Hud.PAN_STEP))],
			["Zoom in", "zoom_in", func() -> void: map.zoom_at(middle.call(), Hud.BUTTON_ZOOM)],
			["Zoom out", "zoom_out", func() -> void: map.zoom_at(middle.call(), 1.0 / Hud.BUTTON_ZOOM)],
			["Show all", "reset_view", func() -> void: map.reset()]]:
		var button := hud.make_button(entry[0], entry[2])
		hud.add_tip(button, entry[1], "%s." % Settings.ACTIONS[entry[1]][0].to_lower())
		row.add_child(button)


# --- Layout ---

func apply_settings() -> void:
	theme = hud.theme
	_log.add_theme_color_override("font_color", campaign.battle.settings.color(&"dim"))
	_shown.clear()


## Tab must not wander behind an open window.
func set_blocked(blocked: bool) -> void:
	focus_behavior_recursive = Control.FOCUS_BEHAVIOR_DISABLED if blocked \
			else Control.FOCUS_BEHAVIOR_INHERITED


func focus_first() -> void:
	_advance.grab_focus()


func toggle() -> void:
	_middle.visible = not _middle.visible
	_log_panel.visible = _middle.visible and not _lines.is_empty()
	_hide.text = "Hide panels" if _middle.visible else "Show panels"


func side_panels() -> Array[Rect2]:
	var result: Array[Rect2] = []
	for panel: Control in [_left, _right, _log_panel]:
		if panel.is_visible_in_tree():
			result.append(panel.get_global_rect())
	return result


## The part of the window that no panel covers.
func free_area() -> Rect2:
	var view := get_viewport_rect().size
	var side := hud.side_width() + 24.0 if _middle.visible else 0.0
	var top := maxf(60.0, _top.get_global_rect().end.y)
	return Rect2(side, top, view.x - 2.0 * side, view.y - top - 20.0)


func _lay_out() -> void:
	var view := get_viewport_rect().size
	var side := hud.side_width()
	_log_panel.custom_minimum_size.x = minf(560.0 * campaign.battle.settings.text_scale, view.x - 24.0)
	var room := view.y - _top.size.y - _log_panel.get_combined_minimum_size().y - 48.0
	hud.fit(_left, side, room)
	hud.fit(_right, side, room)


## Called every frame while the map is shown.
func update() -> void:
	var state := campaign.state
	_advance.text = "Stop" if campaign.running else "Advance"
	_advance.custom_minimum_size.x = hud.scaled(90)
	_save.visible = state.relaxed
	_status.text = "Day %d    Materiel %d (%+d a month)    Manpower %d (%+.1f)    Intel %d" % [state.day,
			floori(state.materiel), roundi(state.monthly_materiel), floori(state.manpower),
			state.monthly_manpower, floori(state.intel)]
	_task.text = _task_text()
	_task.visible = _task.text != ""
	_rebuild("fleets", _fleets, _fleet_entries())
	_rebuild("details", _details, _system_entries())
	_lay_out()


func _task_text() -> String:
	if campaign.state.peace_offered:
		return "Peace is on offer: see Powers"
	var key: Dictionary = campaign.state.key_battle
	if campaign.state.hope == "last_stand":
		return "Last stand: their squadron is hunting you"
	return "" if key.is_empty() else "Next: %s, at %s" % [key.title, campaign.systems[key.at].name]


## Fills a column with entries, each a text as [size, text] or a button as
## [name, explanation, action, whether it is chosen]. Keeps the keyboard where it was.
func _rebuild(key: String, column: VBoxContainer, entries: Array) -> void:
	var content := entries.map(func(entry: Array) -> Array:
		return [entry[0], entry[1], entry[3] if entry.size() > 3 else false])
	if _shown.get(key) == content:
		return
	_shown[key] = content
	var focus := get_viewport().gui_get_focus_owner()
	var at := column.get_children().find(focus) if focus != null else -1
	for child in column.get_children():
		column.remove_child(child)
		child.queue_free()
	for entry: Array in entries:
		if entry[0] is int:
			_text(column, entry[1], entry[0])
			continue
		var button := hud.make_button(entry[0], entry[2], entry[1])
		button.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		button.alignment = HORIZONTAL_ALIGNMENT_LEFT
		button.toggle_mode = entry.size() > 3
		button.set_pressed_no_signal(entry.size() > 3 and entry[3])
		column.add_child(button)
	if at < 0:
		return
	# The nearest button to the one that had the keyboard.
	var buttons := column.get_children().filter(func(child: Node) -> bool: return child is Button)
	buttons.sort_custom(func(a: Node, b: Node) -> bool:
		return absi(a.get_index() - at) < absi(b.get_index() - at))
	if not buttons.is_empty():
		buttons[0].grab_focus()


func _text(parent: Control, text: String, size: int) -> Label:
	var label := hud.add_label(parent, size)
	label.text = text
	label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	return label


# --- Messages ---

func log_line(line: String) -> void:
	_lines.append(line)
	if _lines.size() > Hud.MAX_MESSAGES:
		_lines.pop_front()
	var shown := maxi(2, floori(LOG_LINES / campaign.battle.settings.text_scale))
	_log.text = "\n".join(_lines.slice(-shown, -1))
	_log.visible = _log.text != ""
	_latest.text = line
	_log_panel.visible = _middle.visible


## Another campaign has news of its own.
func forget_messages() -> void:
	_lines.clear()
	_latest.text = ""
	_log_panel.hide()


func announce(text: String) -> void:
	log_line(text)


# --- Fleets ---

func _fleet_entries() -> Array:
	var entries: Array = [[17, "Fleets"]]
	if campaign.fleets.is_empty():
		entries.append([14, "You have no ships left. A system you hold will fit out a new one in time."])
	elif not campaign.fleets.any(func(info: Dictionary) -> bool: return info.has_admiral):
		entries.append([14, "%s has no flagship. Choose one under Ships and repairs." % _admiral()])
	for info: Dictionary in campaign.fleets:
		entries.append(["%s\n%s" % [campaign.fleet_name(info), campaign.fleet_place(info)],
				"Choose this fleet.", campaign.select_fleet.bind(info.id), info.id == campaign.fleet])
	var chosen := campaign.fleet_info()
	if chosen.is_empty():
		return entries
	entries.append([16, campaign.fleet_name(chosen)])
	if chosen.has_admiral:
		entries.append([14, "%s is aboard." % _admiral()])
	for ship: Dictionary in chosen.ships:
		entries.append([14, _ship_text(ship)])
	entries.append(["Ships and repairs...", "Repair, divide or join ships, and choose the flagship.",
			show_ships])
	return entries


func _admiral() -> String:
	return "Admiral %s" % campaign.state.admiral


func _ship_text(ship: Dictionary) -> String:
	var text := "%s, %s. Hull %d%%" % [ship.name, NewsText.ship_class(ship["class"]), ship.hull]
	if ship.dock_until > campaign.state.day:
		text += ", in dock for %s" % NewsText.days(ship.dock_until - campaign.state.day)
	elif ship.points <= 0.0:
		text += ", cannot fight"
	return text


func ask_send() -> void:
	var info := campaign.fleet_info()
	var to: Dictionary = campaign.systems[campaign.system]
	if info.is_empty():
		announce("You have no fleet to send.")
		return
	var route := campaign.planned_route()
	if route.is_empty():
		announce("%s is already %s." % [campaign.fleet_name(info), campaign.fleet_place(info)])
		return
	var id: int = info.id
	var name := campaign.fleet_name(info)
	var at: int = info.at
	var delay: int = campaign.sim.courier_days(at) if not info.has_admiral and at >= 0 else 0
	var text := "The journey takes %s in good weather, and up to a quarter more in bad." \
			% NewsText.days(_journey(info))
	if route.size() > 2:
		text += " It passes %s." % ", ".join(route.slice(1, -1).map(
				func(stop: int) -> String: return campaign.systems[stop].name))
	text += " Once under way, a fleet can only turn at the next system."
	if delay > 0:
		text += "\n\nA courier needs %s to reach the fleet first.%s" % [NewsText.days(delay),
				campaign.courier_risk(at)]
	campaign.running = false
	hud.show_window("Send %s to %s?" % [name, to.name], text, [
			["Send", func() -> void:
				campaign.give(campaign.sim.move_fleet(id, campaign.system),
						"%s is ordered to %s" % [name, to.name], -1 if delay == 0 else at)],
			["Back", func() -> void: pass]])


func _journey(info: Dictionary) -> int:
	var from: int = info.next if info.next >= 0 else info.at
	var wait: int = info.arrives_day - campaign.state.day if info.next >= 0 else 0
	return wait + campaign.sim.travel_days(from, campaign.system)


## Everything that can be done with the ships of the chosen fleet.
func show_ships() -> void:
	campaign.running = false
	var info := campaign.fleet_info()
	if info.is_empty():
		return
	hud.show_window(campaign.fleet_name(info), "%s. %s" % [
			NewsText.capitalized(campaign.fleet_place(info)),
			"Ships have to be in port, and repairs need a system of yours or of an ally."],
			[["Close", campaign.continue_queue]])
	var again := func(refusal: String, done: String) -> void:
		campaign.give(refusal, done, -1 if info.has_admiral else info.at)
		if refusal == "":
			show_ships()
		else:
			hud.set_window_text("Not possible: %s." % refusal)
	for ship: Dictionary in info.ships:
		_text(hud.window_content, _ship_text(ship) + (". Flagship" if ship.flagship else ""), 16)
		var row := HFlowContainer.new()
		hud.window_content.add_child(row)
		var number: int = ship.number
		var name: String = ship.name
		if ship.hull < 100 or (not ship.repairs.is_empty() and ship.repairs.days > 0):
			var cost: Dictionary = ship.repairs
			var text := "Repair" if cost.is_empty() else "Repair: %d Materiel, %s" \
					% [ceili(cost.materiel), NewsText.days(cost.days)]
			_action(row, text, name, func() -> void:
				again.call(campaign.sim.repair_ship(number, 1.0), "%s goes into dock" % name))
			_action(row, "Repair half", name, func() -> void:
				again.call(campaign.sim.repair_ship(number, 0.5), "%s goes into dock" % name))
		if not ship.flagship:
			_action(row, "Make flagship", name, func() -> void:
				again.call(campaign.sim.name_flagship(number), "%s is now the flagship" % name))
		if info.ships.size() > 1:
			_action(row, "Send off on its own", name, func() -> void:
				again.call(campaign.sim.transfer_ship(number, -1), "%s forms a fleet of its own" % name))
		for other: Dictionary in campaign.fleets_at(info.at):
			if other.id != info.id:
				var id: int = other.id
				_action(row, "Join %s" % campaign.fleet_name(other), name, func() -> void:
					again.call(campaign.sim.transfer_ship(number, id), "%s has joined another fleet" % name))
		_action(row, "Scrap...", name, func() -> void:
			_ask("Scrap %s?" % name, "The ship is broken up for parts, for good. Its crew goes back to "
					+ "Manpower.", "Scrap", func() -> void:
				campaign.give(campaign.sim.scrap_ship(number), "%s is being broken up" % name)))
	hud.focus_window()


func _action(row: Control, text: String, about: String, action: Callable) -> void:
	var button := hud.make_button(text, action)
	button.accessibility_name = "%s: %s" % [text, about]
	row.add_child(button)


func _ask(title: String, text: String, yes: String, action: Callable,
		back := campaign.continue_queue) -> void:
	campaign.running = false
	hud.show_window(title, text, [[yes, action], ["Back", back]])


# --- Systems ---

func describe_system(index: int) -> String:
	var system: Dictionary = campaign.systems[index]
	var age: int = campaign.state.day - system.day
	var text := "%s: %s%s." % [system.name, NewsText.holder(campaign, system.owner),
			"" if age == 0 else ", %s ago" % NewsText.days(age)]
	for info: Dictionary in campaign.fleets_at(index):
		text += " Your fleet %s is there." % campaign.fleet_name(info)
	for fleet: Dictionary in system.fleets:
		text += " %s: %s." % [NewsText.capitalized(NewsText.party_name(campaign, fleet.owner)),
				_strength(fleet)]
	return text


func _strength(fleet: Dictionary) -> String:
	return "%d ship%s worth %d points" % [fleet.ships.size(), "" if fleet.ships.size() == 1 else "s",
			roundi(fleet.points)]


func _system_entries() -> Array:
	if campaign.system < 0:
		return []
	var index := campaign.system
	var system: Dictionary = campaign.systems[index]
	var owner: int = system.owner
	var party: Dictionary = campaign.parties[owner]
	var age: int = campaign.state.day - system.day
	var entries: Array = [[18, system.name],
			[14, "%s. %s, %s." % [system.planet, NewsText.capitalized(" and ".join(system.star_types)),
				system.world]],
			[14, system.note],
			[15, "News from here is %s." % ("fresh" if age == 0 else NewsText.days(age) + " old")],
			[15, "%s%s." % [NewsText.capitalized(NewsText.holder(campaign, owner)),
				" (at war with you)" if party.at_war else " (your ally)" if party.ally else ""]]]
	if system.ruler != "" and owner != 0:
		entries.append([14, "Ruler: %s" % system.ruler])
	entries.append([14, "Yields %d Materiel and %.1f Manpower a month.%s" % [roundi(system.materiel),
			system.manpower, " Has a shipyard." if system.shipyard else ""]])
	if owner != 0:
		entries.append([14, "%d of 100 people would rather join you." % roundi(system.support)])
	if system.in_revolt:
		entries.append([15, "In open revolt."])
	for fleet: Dictionary in system.fleets:
		entries.append([14, "%s: %s. %s" % [NewsText.capitalized(NewsText.party_name(campaign, fleet.owner)),
				_strength(fleet), ", ".join(fleet.ships.map(
					func(ship: Dictionary) -> String: return ship.name))]])
	for work: Dictionary in system.building:
		entries.append([14, "In the shipyard: %s, for %s more." % [work.name,
				NewsText.days(maxi(0, work.ready_day - campaign.state.day))]])
	return entries + _system_actions(index, system)


func _system_actions(index: int, system: Dictionary) -> Array:
	var actions: Array = []
	var info := campaign.fleet_info()
	var sim := campaign.sim
	var owner: int = system.owner
	var place: String = system.name
	if not info.is_empty() and info.at != index and not campaign.planned_route().is_empty():
		actions.append(["Send %s here: %s" % [campaign.fleet_name(info), NewsText.days(_journey(info))],
				"%s: asks before anything happens." % campaign.battle.settings.input_name("set_course"),
				ask_send])
	if info.get("at", -1) == index:
		actions += _fleet_actions(index, system, info)
	if owner == 0:
		if system.shipyard:
			for price: Dictionary in sim.get_prices():
				actions.append(["Build a %s: %d Materiel, %d Manpower, %s" % [
						NewsText.ship_class(price["class"]), price.materiel, price.manpower,
						NewsText.days(price.days)], "Upkeep is %.1f Materiel a month." % price.upkeep,
						ask_build.bind(index, price["class"])])
		actions.append(["Give away...", "Hand this system to somebody else.", ask_cede.bind(index)])
		return actions
	actions.append(["Send aid...", "Materiel for its people, so that they like you more. Their ruler "
			+ "will not.", ask_aid.bind(index)])
	if campaign.parties[owner].kind == "faction":
		actions.append(["Call a revolt: takes %d of 100" % roundi(campaign.state.revolt_support),
				"Its ruler has a while to put it down. Ships of yours there can prevent that.",
				func() -> void: campaign.give(sim.call_revolt(index),
						"The people of %s are asked to rise" % place, index)])
	elif campaign.parties[owner].kind in ["independent", "pirates"]:
		actions.append(["Write to %s..." % place, "Offer an alliance, a treaty, money or a vote.",
				show_party.bind(owner)])
	return actions


## What a fleet can do to whoever else is in the same system.
func _fleet_actions(index: int, system: Dictionary, info: Dictionary) -> Array:
	var actions: Array = []
	var sim := campaign.sim
	var id: int = info.id
	var at: int = -1 if info.has_admiral else index
	for fleet: Dictionary in system.fleets:
		var target: int = fleet.id
		var enemy := NewsText.party_name(campaign, fleet.owner)
		actions.append(_attack("Attack %s: %s against your %d" % [enemy, _strength(fleet),
				roundi(info.points)], fleet.owner, func() -> void:
			campaign.give(sim.attack(id, target), "The attack on %s begins" % enemy, at)))
	if info.has_admiral:
		for band: int in campaign.parties.size():
			if campaign.parties[band].kind == "band" and campaign.parties[band].lair == index:
				actions.append(_attack("Search the lair of %s" % NewsText.party_name(campaign, band), band,
						func() -> void: campaign.give(sim.attack_lair(id, band), "The search begins")))
	if system.owner != 0:
		actions.append(_attack("Raid %s" % system.name, system.owner, func() -> void:
			campaign.give(sim.raid(id), "%s is being robbed" % system.name, at)))
		actions.append(_attack("Take %s by force" % system.name, system.owner, func() -> void:
			campaign.give(sim.conquer(id), "%s is being taken" % system.name, at)))
	return actions


## A hostile act. Asks first if it would start a war.
func _attack(text: String, party: int, action: Callable) -> Array:
	var about: Dictionary = campaign.parties[party]
	if about.at_war:
		return [text, "You are already at war with them.", action]
	var name := NewsText.party_name(campaign, party)
	return [text + "...", "This starts a war.", func() -> void:
		_ask("Start a war with %s?" % name, ("They are your ally, and everyone will hear of the betrayal."
				if about.ally else "They are not at war with you. They will think much less of you, and "
				+ "so will others."), text, action)]


func ask_build(system: int, ship_class: String) -> void:
	campaign.running = false
	hud.show_window("Build a %s" % NewsText.ship_class(ship_class), "What shall it be called?", [
			["Build", func() -> void: pass], ["Back", func() -> void: pass]])
	var name := hud.add_input("Name of the ship", "")
	name.max_length = 40
	hud.replace_button("Build", func() -> void:
		if name.text.strip_edges() == "":
			hud.set_window_text("It needs a name first.")
			return
		var refusal: String = campaign.sim.build_ship(system, ship_class, name.text.strip_edges())
		if refusal != "":
			hud.set_window_text("Not possible: %s." % refusal)
			return
		hud.close_window()
		campaign.give("", "The shipyard at %s has its orders" % campaign.systems[system].name, system))
	name.grab_focus()


func ask_aid(system: int) -> void:
	campaign.running = false
	var about: Dictionary = campaign.systems[system]
	var buttons: Array = []
	for amount in AID:
		buttons.append(["%d Materiel" % amount, func() -> void:
			campaign.give(campaign.sim.send_aid(system, amount), "Aid is on its way to %s" % about.name,
					system)])
	buttons.append(["Back", func() -> void: pass])
	hud.show_window("Aid for %s" % about.name, ("%d of 100 people there would rather join you. Each 10 "
			+ "Materiel adds about %d. You have %d. Their ruler does not like it.") % [
			roundi(about.support), roundi(10.0 * campaign.state.support_per_materiel),
			floori(campaign.state.materiel)], buttons)


func ask_cede(system: int) -> void:
	campaign.running = false
	var about: Dictionary = campaign.systems[system]
	hud.show_window("Give %s away" % about.name, "You get nothing in return but goodwill, if that. "
			+ "Choose who gets it.", [["Back", func() -> void: pass]])
	for party: int in range(1, campaign.parties.size()):
		if campaign.parties[party].kind == "faction":
			var name := NewsText.party_name(campaign, party)
			hud.add_choice(NewsText.capitalized(name), func() -> void:
				_ask("Give %s to %s?" % [about.name, name], "Its people were not asked.", "Give it away",
						func() -> void:
					campaign.give(campaign.sim.cede_system(system, party), "%s goes to %s" % [about.name, name],
							system)))
	hud.focus_window()


func show_systems() -> void:
	campaign.running = false
	hud.show_window("Systems", "Choose one to see it on the map.", [["Close", func() -> void: pass]])
	var order := range(campaign.systems.size())
	order.sort_custom(func(a: int, b: int) -> bool:
		var owners := [campaign.systems[a].owner, campaign.systems[b].owner]
		return owners[0] < owners[1] if owners[0] != owners[1] else a < b)
	for index: int in order:
		var button := hud.add_choice(describe_system(index), campaign.select_system.bind(index))
		button.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		button.alignment = HORIZONTAL_ALIGNMENT_LEFT
	hud.focus_window()


# --- Powers ---

func _party_summary(index: int) -> String:
	var party: Dictionary = campaign.parties[index]
	var parts: Array[String] = []
	if party.kind == "band":
		parts.append(party.about)
		parts.append("Their lair is at %s." % campaign.systems[party.lair].name if party.lair >= 0
				else "Nobody knows where they hide.")
	else:
		parts.append("At war with you." if party.at_war else "Your ally." if party.ally
				else "At peace with you.")
		var age: int = campaign.state.day - party.opinion_day
		if party.opinion != null:
			parts.append("Opinion of you: %+d%s." % [roundi(party.opinion),
					"" if age == 0 else ", %s ago" % NewsText.days(age)])
	var favor: Dictionary = party.favor
	if not favor.is_empty():
		parts.append("Asks you to %s by day %d." % [NewsText.favor_text(campaign, favor), favor.until_day])
	if party.prisoners_held >= 1.0:
		parts.append("You hold %d of their people." % roundi(party.prisoners_held))
	if party.prisoners_holding >= 1.0:
		parts.append("They hold %d of your people." % roundi(party.prisoners_holding))
	for ship: Dictionary in party.lost_ships:
		parts.append("They have your ship %s." % ship.name)
	return " ".join(parts)


func show_powers() -> void:
	campaign.running = false
	var buttons: Array = [["Close", func() -> void: pass]]
	if campaign.state.peace_offered:
		buttons.push_front(["Read the peace treaty", show_peace])
	hud.show_window("Powers", "Choose one to write to it or deal with it. Independent worlds are listed "
			+ "after the factions and the bands.", buttons)
	for index: int in range(1, campaign.parties.size()):
		if campaign.systems.any(func(system: Dictionary) -> bool: return system.owner == index) \
				or campaign.parties[index].kind in ["faction", "band"]:
			hud.add_choice(campaign.parties[index].name, show_party.bind(index))
			_text(hud.window_content, _party_summary(index), 14)
	hud.focus_window()


## Every order that concerns one party.
func show_party(index: int) -> void:
	campaign.running = false
	var party: Dictionary = campaign.parties[index]
	var state := campaign.state
	var home: int = party.lair
	hud.show_window(party.name, _party_summary(index), [["Powers", show_powers],
			["Close", campaign.continue_queue]])
	var deal := func(text: String, about: String, what: String, done: String) -> void:
		hud.add_choice(text, func() -> void:
			campaign.give(campaign.sim.deal(what, index), done, home if what not in ["release", "press",
					"locate"] else -1))
		_text(hud.window_content, about, 14)
	if not party.favor.is_empty() and party.favor.band < 0:
		deal.call("Send the supplies: %d Materiel" % roundi(party.favor.materiel),
				"They will think better of you.", "favor", "The supplies are on their way")
	if party.kind in ["independent", "pirates"]:
		if not party.ally:
			deal.call("Offer an alliance", "They stay independent, and open their docks to you. Takes an "
					+ "opinion of %d." % roundi(state.alliance_opinion), "alliance", "The letter is on its way")
		deal.call("Offer a treaty", ("They join you, for protection. Takes an opinion of %d, and %d points "
				+ "of your ships nearby. You have %d there.") % [roundi(state.treaty_opinion),
				roundi(state.treaty_points), roundi(party.protection)], "treaty", "The letter is on its way")
		deal.call("Buy it: %d Materiel" % ceili(party.price), "Takes an opinion of %d."
				% roundi(state.purchase_opinion), "purchase", "The offer is on its way")
		deal.call("Ask for a referendum", ("Its people vote on joining you, and %d of 100 would now. Takes "
				+ "an opinion of %d.") % [roundi(campaign.systems[home].support), roundi(state.vote_opinion)],
				"referendum", "The question is on its way")
	if party.kind == "band" and party.lair < 0:
		deal.call("Find their lair: 1 Intel", "You have %d." % floori(state.intel), "locate",
				"Your informants have been busy")
	if party.prisoners_held >= 1.0:
		deal.call("Release their prisoners", "Everyone will think better of you.", "release",
				"The prisoners are released")
		deal.call("Ransom their prisoners", "Offers them back for Materiel.", "ransom",
				"The offer is on its way")
		deal.call("Press their prisoners into the Holds", "Gives Manpower. Everyone will think less of "
				+ "you, and they will be right.", "press", "The prisoners are taken below")
	if party.prisoners_holding >= 1.0:
		deal.call("Buy your people back: %d Materiel" % ceili(party.prisoners_price), "They may refuse.",
				"buy_prisoners", "The offer is on its way")
	for ship: Dictionary in party.lost_ships:
		var number: int = ship.number
		hud.add_choice("Buy back %s: %d Materiel" % [ship.name, ceili(ship.price)], func() -> void:
			campaign.give(campaign.sim.buy_back_ship(number), "The offer is on its way", home))
	hud.focus_window()


# --- Windows that come with the news ---

func show_welcome() -> void:
	hud.show_window("Kind Regards", ("You command the heavy cruiser Kind Regards, of the League of Free "
			+ "Worlds, and one frigate. Your orders are to keep Rathe Stead quiet until its election has been "
			+ "dealt with.\n\nGive orders, then choose Advance, or press %s. Days pass until something needs "
			+ "you. %s explains the rest.") % [campaign.battle.settings.input_name("pause"),
			campaign.battle.settings.input_name("help")],
			[["Begin", campaign.continue_queue], ["How it works", show_help]])


func show_event(event: Dictionary) -> void:
	var on: Array = ["Continue", campaign.continue_queue]
	match event.kind:
		"act_began":
			hud.show_window(event.title, event.text, [on])
		"key_battle_near":
			var show_place := func() -> void:
				campaign.select_system(event.battle_at)
				campaign.continue_queue()
			var key: Dictionary = campaign.state.key_battle
			var text: String = event.text
			if not key.is_empty() and key.comes_to_you:
				text += "\n\nThey will come to %s. Be there with every ship that can fight." \
						% campaign.systems[event.battle_at].name
			else:
				text += "\n\nThey wait at %s. Go there and attack when you are ready." \
						% campaign.systems[event.battle_at].name
			hud.show_window(event.title, text, [["Show me", show_place], on])
		"key_battle_won":
			hud.show_window("%s: won" % event.title, event.text, [on])
		"key_battle_lost":
			hud.show_window("%s: lost" % event.title, event.text + "\n\nThis is a setback, not the end. "
					+ "Repair, rebuild, and try again. They will be stronger.", [on])
		"peace_offered":
			show_peace()
		"peace_signed":
			show_victory()


func show_peace() -> void:
	hud.show_window("The peace", "%s\n\n%s" % [campaign.state.peace, "\n".join(campaign.state.terms.map(
			func(term: String) -> String: return "- " + term))], [
			["Sign", func() -> void: campaign.give(campaign.sim.sign_peace(), "You have signed")],
			["Not yet", campaign.continue_queue]])


func show_victory() -> void:
	var counts: Dictionary = {}
	for system: Dictionary in campaign.systems:
		counts[system.owner] = counts.get(system.owner, 0) + 1
	var lines: Array[String] = ["The arm is at peace on day %d. Nobody got everything they wanted, which "
			% campaign.state.day + "is how you can tell. %s went to Rathe Stead for the election, and stood in "
			% _admiral() + "line like everyone else, with %s crew." % _pronoun(2), "",
			"You hold %d systems." % counts.get(0, 0)]
	for party: int in range(1, campaign.parties.size()):
		if campaign.parties[party].kind == "faction":
			lines.append("%s: %d." % [campaign.parties[party].name, counts.get(party, 0)])
	hud.show_window("Free and fair", "\n".join(lines), [["Main menu", hud.show_menu],
			["Close", campaign.continue_queue]])


## The player cannot win anymore, and chooses how to go on.
func show_hopeless() -> void:
	var state := campaign.state
	var text := ("Your captains have done the sums twice. With the ships and the Materiel you have, and "
			+ "all you could earn in a year, there is no way left to win this war. Defeat is inevitable.\n\n"
			+ "Fight to the bitter end: their squadron comes for you, and does not stop. Once your last "
			+ "world has fallen, the next battle you lose against it is the end. But people will "
			+ "remember, and you can begin your next campaign with a better reputation. Should you beat "
			+ "it after all, the war goes on.")
	var buttons: Array = [["Fight to the bitter end", campaign.fight_on]]
	if not campaign.list_points().is_empty():
		text += "\n\nGo back: return to a day when things looked better. What came after never happened."
		buttons.append(["Go back", show_points])
	text += "\n\nStart over: begin again on the first day, as the same admiral."
	buttons.append(["Start over", func() -> void:
		_ask("Start over?", "The campaign you are in ends here, on day %d." % state.day, "Start over",
				campaign.restart, show_hopeless)])
	hud.show_window("No way to win", text, buttons)


func show_points() -> void:
	hud.show_window("Go back", "Each of these days was saved before a key battle, or at the start.",
			[["Back", show_hopeless]])
	for point: Array in campaign.list_points():
		hud.add_choice("Day %d" % point[1], campaign.go_back.bind(point[0]))
	hud.focus_window()


func show_loss() -> void:
	var text := ("The flagship is gone, and so is the last world that would have hidden it. Nobody knows "
			+ "what became of %s. There is a reward for %s, and the colonies keep taking the posters "
			+ "down.") % [_admiral(), _pronoun(1)]
	if campaign.state.fought_on:
		text += ("\n\nThey also tell the story of the last stand, and it gets better every time. Your next "
				+ "campaign can begin with that reputation.")
	hud.show_window("The end of the Free Fleet", text,
			[["Main menu", hud.show_menu], ["New campaign", func() -> void:
				hud.show_menu()
				show_creation()]])


## 0 is the subject, 1 the object and 2 the possessive.
func _pronoun(form: int) -> String:
	var words: PackedStringArray = campaign.state.pronouns
	return words[form] if words.size() > form else CampaignView.PRONOUNS[0][form]


func show_battle(waiting: Dictionary) -> void:
	var at: String = campaign.systems[waiting.at].name
	var names := func(ships: Array) -> String:
		return ", ".join(ships.map(func(ship: Dictionary) -> String:
			return "%s (%s)" % [ship.name, NewsText.ship_class(ship["class"])]))
	var text := "You %s %s at %s.\n\n%s\n\nYour ships: %s.\nTheir ships: %s." % [
			"attack" if waiting.is_attack else "are attacked by",
			NewsText.party_name(campaign, waiting.enemy), at,
			waiting.briefing, names.call(waiting.own_ships), names.call(waiting.enemy_ships)]
	var buttons: Array = [["Take command", campaign.command_battle]]
	if waiting.is_key:
		text += "\n\nToo much depends on this one to leave it to anybody else."
	else:
		buttons.append(["Leave it to your captains", campaign.delegate_battle])
	buttons.append(["Main menu", hud.show_menu])
	hud.show_window("Battle: %s" % waiting.title, text, buttons)


# --- Reading ---

func show_news() -> void:
	campaign.running = false
	var lines: Array = campaign.sim.get_log().map(
			func(event: Dictionary) -> String: return NewsText.line(campaign, event))
	lines.reverse()
	hud.show_window("News", "\n".join(lines) if not lines.is_empty() else "Nothing has reached you yet.",
			[["Close", func() -> void: pass]])


## The whole situation in words, for anyone who cannot read it off the map.
func show_report() -> void:
	campaign.running = false
	var lines: Array[String] = [_status.text.replace("    ", ". ") + "."]
	var key: Dictionary = campaign.state.key_battle
	if not key.is_empty():
		lines.append("%s: %s At %s." % [key.title, key.briefing, campaign.systems[key.at].name])
	lines.append("\nYour fleets")
	for info: Dictionary in campaign.fleets:
		lines.append("%s, %s, worth %d points." % [campaign.fleet_name(info), campaign.fleet_place(info),
				roundi(info.points)])
		for ship: Dictionary in info.ships:
			lines.append("- %s." % _ship_text(ship))
	lines.append("\nYour systems")
	for index in campaign.systems.size():
		if campaign.systems[index].owner == 0:
			lines.append("- " + describe_system(index))
	lines.append("\nFleets seen elsewhere")
	for index in campaign.systems.size():
		if campaign.systems[index].owner != 0 and not campaign.systems[index].fleets.is_empty():
			lines.append("- " + describe_system(index))
	hud.show_window("Report", "\n".join(lines), [["Close", func() -> void: pass]])


func show_help() -> void:
	campaign.running = false
	var key := campaign.battle.settings.input_name
	hud.show_window("Help: the campaign", ("%s lets days pass until something needs you, and stops "
			+ "them again. Give your orders in between, for as long as you like.\n\n"
			+ "%s chooses a system on the map, and %s sends the chosen fleet there. %s and %s step through "
			+ "the systems, the number keys choose a fleet, and %s sends it. Tab moves through the panels. %s, "
			+ "%s, %s and %s move the pointer, and %s chooses what is under it. %s and %s zoom.\n\n"
			+ "Nothing travels faster than a ship, and that includes news. The map shows each system as you "
			+ "last heard of it, with the age in days behind its name. Orders for distant fleets "
			+ "travel by courier, and enemy fleets on the way may catch them. You give them from the flagship, "
			+ "and between systems you hear nothing at all.\n\n"
			+ "On the map, a disc is yours. A square is the League, a hexagon the Purples and a triangle the "
			+ "Concern. Independent worlds are rings, and pirates a cross. An arrowhead on the right is a "
			+ "fleet of yours, and one on the left somebody else's. Four corners mark the next battle of the "
			+ "story.\n\n"
			+ "Materiel pays for upkeep, repairs, ships and aid. Manpower crews them. Intel finds pirate "
			+ "lairs, and comes from boarding.\n\n"
			+ "Systems join you by revolt, treaty, conquest, purchase or vote. Powers is where you write letters, "
			+ "answer envoys and settle what happens to prisoners. Losing a battle is rarely the "
			+ "end. You are only beaten once the flagship and your last system are both gone.") % [
			key.call("pause"), key.call("map_select"), key.call("map_order"), key.call("previous_target"),
			key.call("next_target"), key.call("set_course"), key.call("pointer_up"), key.call("pointer_down"),
			key.call("pointer_left"), key.call("pointer_right"), key.call("pointer_select"),
			key.call("zoom_in"), key.call("zoom_out")],
			[["Controls", hud.show_controls.bind(show_help)], ["Close", campaign.continue_queue]])


# --- Menus ---

func show_menu() -> void:
	if not campaign.has_autosave() and campaign.list_saves().is_empty():
		show_creation()
		return
	var buttons: Array = [["Back", hud.show_menu]]
	hud.show_window("Campaign", "", buttons)
	if campaign.has_autosave():
		hud.add_choice("Continue", campaign.resume)
	hud.add_choice("New campaign", show_creation)
	if not campaign.list_saves().is_empty():
		hud.add_choice("Load", show_saves)
	hud.focus_window()


## Who the admiral is, and how the campaign is saved.
func show_creation() -> void:
	var warning := "\n\nThis replaces the campaign you can continue now, once you begin." \
			if campaign.has_autosave() else ""
	if campaign.has_legend():
		warning += "\n\nPeople still talk about your last stand. If you let them, everyone thinks better " \
				+ "of you from the first day."
	hud.show_window("Who commands the Kind Regards?", "The news will mention you, so it needs to know what "
			+ "to call you." + warning, [["Begin", func() -> void: pass],
			["Back", show_menu if campaign.has_autosave() or not campaign.list_saves().is_empty()
				else hud.show_menu]])
	var name := hud.add_input("Name", "Quill")
	name.max_length = 30
	var pronouns := hud.add_options("Pronouns", ["they, them, their", "she, her, her", "he, him, his",
			"Other"])
	var words: Array[LineEdit] = []
	for form: String in ["Subject, such as they", "Object, such as them", "Possessive, such as their"]:
		var field := hud.add_input(form, "")
		field.max_length = 15
		words.append(field)
	var show_words := func(choice: int) -> void:
		for field in words:
			field.get_parent().visible = choice == CampaignView.PRONOUNS.size()
	show_words.call(0)
	pronouns.item_selected.connect(show_words)
	var levels := campaign.battle.difficulties
	var level := hud.add_options("Difficulty of battles", levels.map(
			func(entry: Dictionary) -> String: return entry.name))
	level.select(maxi(0, levels.find(campaign.battle.difficulty)))
	var saving := hud.add_options("Saving", ["One continuous save", "Relaxed: save and load freely"])
	var legend: OptionButton = null
	if campaign.has_legend():
		legend = hud.add_options("Reputation", ["Remember my last stand",
				"Start without it, and keep it for later"])
	hud.replace_button("Begin", func() -> void:
		var chosen: Array = words.map(func(field: LineEdit) -> String: return field.text.strip_edges()) \
				if pronouns.selected == CampaignView.PRONOUNS.size() \
				else CampaignView.PRONOUNS[pronouns.selected]
		if name.text.strip_edges() == "" or "" in chosen:
			hud.set_window_text("Please fill in every field first.")
			return
		campaign.battle.settings.change(&"difficulty", levels[level.selected].id)
		hud.close_window()
		var known := legend != null and legend.selected == 0
		campaign.begin(name.text.strip_edges(), PackedStringArray(chosen), saving.selected == 1, known)
		if known and campaign.active:
			campaign.use_legend())
	name.grab_focus()
	name.select_all()


## Free saving, for relaxed campaigns. Also reached from the menu, where there is nothing to save.
func show_saves() -> void:
	campaign.running = false
	var buttons: Array = []
	if campaign.active:
		buttons.append(["Save now", func() -> void:
			if campaign.save_as_new():
				announce("Saved.")
			show_saves()])
	buttons.append(["Close", campaign.continue_queue] if campaign.active else ["Back", show_menu])
	var saves := campaign.list_saves()
	hud.show_window("Save or load" if campaign.active else "Load",
			"There are no saves yet." if saves.is_empty() else "Loading leaves the campaign you are in."
			if campaign.active else "", buttons)
	for file: String in saves:
		var parts := file.get_basename().split("_")
		var when := Time.get_datetime_string_from_unix_time(int(parts[1]) / 10
				+ int(Time.get_time_zone_from_system().bias) * 60, true)
		var title := "Day %s, saved %s" % [parts[-1], when]
		var row := HFlowContainer.new()
		hud.window_content.add_child(row)
		_action(row, "Load day %s" % parts[-1], title, func() -> void:
			hud.close_window()
			campaign.resume(file))
		_action(row, "Delete", title, func() -> void:
			_ask("Delete this save?", title, "Delete", func() -> void:
				campaign.delete_save(file)
				show_saves()))
		_text(hud.window_content, "Saved %s" % when, 14)
	hud.focus_window()
