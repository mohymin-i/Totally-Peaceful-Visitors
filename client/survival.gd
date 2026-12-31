class_name SurvivalView
extends Node
## Runs survival around its battles: the menu, the lulls between waves, and saving. Like BattleView it
## holds no game rules. A lull is a window and not a screen of its own, so that everything about
## windows, such as large text and the keyboard, works here too.

const SAVE := "run.json"
## Best results are kept with those of the challenges, as the number of waves survived.
const RECORD := "survival"
const FATES: Dictionary = {safe = "still with you", recovered = "out of action, but towed home",
		lost = "lost", prize = "seized", salvaged = "sold for scrap", escaped = "went home"}

var battle: BattleView
var hud: Hud
## Null while no run is open.
var sim: SurvivalSim
## Whether a wave is on screen.
var fighting := false
var state: Dictionary = {}
## Where to save. Tests replace it, so that they never touch a player's run.
var save_dir := "user://survival"

## Whether the player knows that every visitor of this wave is beaten.
var _is_told := false
## Which button of the window was used last, so that the next one can go on from there.
var _chosen := 0


## Runs before the panels start, and they need this.
func _enter_tree() -> void:
	battle = get_parent()
	hud = $"../Layer/Hud"


# --- Menu and saving ---

func show_menu() -> void:
	close()
	battle.close_battle()
	var text := "You look after a station, and visitors keep turning up. Nobody invited them. Hold out " \
			+ "for as many waves as you can."
	var saved := _saved()
	if saved != null:
		text += " Whoever starts a new run gives up the one that can be continued."
	hud.show_window("Survival", text, [["How it works", show_help.bind(show_menu)], ["Back", hud.show_menu]])
	if saved != null:
		var run := saved.get_state()
		hud.add_choice("Continue", resume)
		_add_note("Wave %d at %s, on %s." % [run.wave, run.place, _level_name(run.difficulty)])
	var levels := battle.difficulties
	for place: Dictionary in SurvivalSim.new().list_places(battle.data_dir):
		hud.add_choice(place.name, begin.bind(place.id)).accessibility_description = place.note
		_add_note(place.note)
	var level := hud.add_options("Difficulty of a new run", levels.map(
			func(entry: Dictionary) -> String: return entry.name))
	level.select(maxi(0, levels.find(battle.difficulty)))
	level.item_selected.connect(func(index: int) -> void:
		battle.settings.change(&"difficulty", levels[index].id)
		battle.difficulty = levels[index])
	var best := best_results()
	if best != "":
		_add_note(best)
	hud.focus_window()


## The waves survived at each level that was tried, or "".
func best_results() -> String:
	var parts: Array[String] = []
	for level: Dictionary in battle.difficulties:
		var best := battle.settings.best_score(RECORD, level.id)
		if not is_nan(best):
			parts.append("%s on %s" % [_waves(roundi(best)), level.name])
	return "" if parts.is_empty() else "Your best: %s." % ", ".join(parts)


func show_help(back: Callable) -> void:
	hud.show_window("How survival works", "\n\n".join([
			"Every wave is a battle beside your station. It ends when visiting hours are over and whoever "
			+ "is left goes home, or earlier once every visitor is out of action. The run ends when the "
			+ "station falls, or when nobody is left to defend it.",
			"Between two waves there is a lull. Damage stays, except for what the crews can patch up "
			+ "themselves. Each wave you survive pays Materiel, and so does every wreck. Spend it on repairs, "
			+ "new ships and whatever the workshop has to offer that day.",
			"Usually two parties are at the door, and only one gets in. Read who they are and where they "
			+ "come from, and choose the one your ships can handle. Every fifth time it is the landlord, who does "
			+ "not wait to be chosen.",
			"Board a visitor who is out of action to seize the ship. It can join you, or be sold for more "
			+ "than its scrap. That is the only way to get another cruiser. Once every visitor is beaten, you may "
			+ "take your time over it until visiting hours end.",
			"The run is saved in every lull. A wave you leave halfway starts over."]),
			[["Back", back]])


func begin(place: String) -> void:
	var fresh := SurvivalSim.new()
	var error := fresh.start(battle.data_dir, place, int(Time.get_unix_time_from_system() * 1000.0),
			battle.difficulty.id)
	if error != "":
		hud.show_error(error)
		return
	_open(fresh)
	show_lull(_save())


func resume() -> void:
	var saved := SurvivalSim.new()
	var error := saved.load(battle.data_dir, FileAccess.get_file_as_string(save_dir.path_join(SAVE)))
	if error != "":
		hud.show_error(error)
		return
	_open(saved)
	show_lull()


func _open(opened: SurvivalSim) -> void:
	sim = opened
	fighting = false
	state = sim.get_state()


## Puts the run away. It was saved when the lull began and after every order since.
func close() -> void:
	sim = null
	fighting = false
	state = {}


## The run that can be continued, or null.
func _saved() -> SurvivalSim:
	var path := save_dir.path_join(SAVE)
	if not FileAccess.file_exists(path):
		return null
	var saved := SurvivalSim.new()
	return saved if saved.load(battle.data_dir, FileAccess.get_file_as_string(path)) == "" else null


## Returns what the player should know about it, which is usually nothing.
func _save() -> String:
	return "" if SafeFile.write(save_dir.path_join(SAVE), sim.save()) \
			else "The run could not be saved. Is the disk full?"


# --- Lulls ---

## `message` says what the last order did.
func show_lull(message := "") -> void:
	fighting = false
	battle.close_battle()
	hud.hide_panels()
	var parts: Array[String] = []
	if message != "":
		parts.append(message)
	parts.append("You have %d Materiel." % floori(state.materiel))
	if state.parties.size() > 1:
		parts.append("Whoever you let in, the others go home.")
	hud.show_window("Before wave %d" % state.wave, " ".join(parts), [
			["Save and leave", hud.show_menu], ["How it works", show_help.bind(show_lull)],
			["Settings", hud.show_settings.bind(show_lull)]])

	_add_heading("At the door")
	for i: int in state.parties.size():
		var party: Dictionary = state.parties[i]
		var button := hud.add_choice("Let in: %s" % party.name, receive.bind(i))
		button.accessibility_description = "%s %s" % [party.note, describe_party(party)]
		_add_note("%s\n%s" % [party.note, describe_party(party)])

	if not state.prizes.is_empty():
		_add_heading("Seized")
		for i: int in state.prizes.size():
			var prize: Dictionary = state.prizes[i]
			_add_note(describe_ship(prize))
			_add_button("Keep %s" % prize.name, func() -> void:
				_order(sim.keep_prize(i), "%s is yours now." % prize.name, show_lull))
			_add_button("Sell %s for %d Materiel" % [prize.name, floori(prize.sale_price)], func() -> void:
				_order(sim.sell_prize(i), "%s is sold." % prize.name, show_lull))
		_add_note("Whatever is still here when you open the door is sold.")

	_add_heading("Your ships")
	var repairs := 0.0
	for ship: Dictionary in state.ships:
		repairs += ship.repair_price
	if repairs >= 0.5:
		_add_button("Repair everything for %d Materiel" % ceili(repairs), _repair_everything)
	for i: int in state.ships.size():
		var ship: Dictionary = state.ships[i]
		_add_button("%s: %s, %d of %d points" % [ship.name, _class_name(ship["class"]),
				roundi(ship.points), roundi(ship.max_points)], show_ship.bind(i),
				"Repair it, equip it or sell it.")
	if state.ships.size() <= state.most_ships:
		_add_button("Hire a %s for %d Materiel" % [_class_name(state.hire_class), ceili(state.hire_price)],
				func() -> void: _order(sim.hire(), "Somebody has answered the advertisement.", show_lull))
	hud.focus_window()


## Repairs, equipment and the sale of one ship. The station comes first.
func show_ship(index: int, message := "") -> void:
	var ship: Dictionary = state.ships[index]
	var parts: Array[String] = []
	if message != "":
		parts.append(message)
	parts.append("You have %d Materiel." % floori(state.materiel))
	parts.append("\n\n" + describe_ship(ship))
	hud.show_window(ship.name, " ".join(parts), [["Back", show_lull]])
	var again := func(text: String) -> void: show_ship(index, text)
	if ship.repair_price >= 0.5:
		_add_button("Repair for %d Materiel" % ceili(ship.repair_price), func() -> void:
			_order(sim.repair(index), "The crews get to work.", again))
	_add_heading("In the workshop today")
	_add_note("%d of %d fittings aboard." % [ship.fittings.size(), state.most_fittings])
	for i: int in state.offers.size():
		var offer: Dictionary = state.offers[i]
		_add_button("%s for %d Materiel" % [offer.name, ceili(offer.prices[index])], func() -> void:
			_order(sim.fit(i, index), "%s: done." % offer.name, again), offer.description)
		_add_note(offer.description)
	if state.offers.is_empty():
		_add_note("Everything is sold. There will be more after the next wave.")
	if index > 0:
		_add_heading("Farewell")
		_add_button("Sell %s for %d Materiel" % [ship.name, floori(ship.sale_price)],
				func() -> void: ask_sale(index))
	hud.focus_window()


## Asks first, because nobody sells it back.
func ask_sale(index: int) -> void:
	var ship: Dictionary = state.ships[index]
	hud.show_window("Sell %s?" % ship.name, "It leaves for good, with all its fittings, and you get %d Materiel."
			% floori(ship.sale_price), [
			["Sell", func() -> void: _order(sim.sell_ship(index), "%s is sold." % ship.name, show_lull)],
			["Back", show_ship.bind(index)]])


func _repair_everything() -> void:
	var refusal := ""
	for i: int in state.ships.size():
		if refusal == "" and state.ships[i].repair_price >= 0.01:
			refusal = sim.repair(i)
	_order(refusal, "The crews get to work.", show_lull)


## Reports what became of an order and shows the window again, where the player left it.
func _order(refusal: String, done: String, again: Callable) -> void:
	var message := done
	if refusal != "":
		message = refusal + "."
	state = sim.get_state()
	var trouble := _save()
	var scrolled := hud.window_scroll()
	again.call(message if trouble == "" else "%s %s" % [message, trouble])
	hud.return_to(_chosen, scrolled)


func _add_heading(text: String) -> void:
	hud.add_label(hud.window_content, 18).text = text


func _add_note(text: String) -> void:
	var note := hud.add_label(hud.window_content, 14)
	note.text = text
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART


## Unlike a choice, it leaves the window open.
func _add_button(text: String, action: Callable, help := "") -> void:
	var index := hud.window_buttons().size()
	hud.window_content.add_child(hud.make_button(text, func() -> void:
		_chosen = index
		action.call(), help))


# --- Waves ---

func receive(party: int) -> void:
	var refusal := sim.receive(party)
	if refusal != "":
		show_lull(refusal + ".")
		return
	state = sim.get_state()
	fighting = true
	_is_told = false
	battle.new_battle(0)


## Whether the visitors are beaten while there is still time to board their ships.
func is_cleared() -> bool:
	return fighting and battle.state.get("visit", "") == "cleared" and not battle.state.finished


## The same, but only the first time in each wave.
func just_cleared() -> bool:
	var is_news := is_cleared() and not _is_told
	_is_told = _is_told or is_news
	return is_news


## The top bar during a wave.
func wave_text() -> String:
	if battle.state.visit == "cleared":
		return "%s. All beaten, %s left to board them" % [battle.setup.title, _time(battle.state.visit_seconds)]
	var left := battle.ships.filter(func(ship: Dictionary) -> bool:
		return ship.enemy and ship.status in ["active", "not_arrived"]).size()
	return "%s. %d left, visiting hours end in %s" % [battle.setup.title, left,
			_time(battle.state.visit_seconds)]


## Ends the wave and says what became of everyone.
func finish_battle() -> void:
	var report := battle.sim.conclude_survival(sim)
	if report.is_empty():
		return
	state = sim.get_state()
	var survived: int = state.wave - 1
	if survived > 0:
		# The settings keep nothing above 100.
		battle.settings.record_score(RECORD, state.difficulty, minf(survived, 100.0))
	var lines: Array[String] = []
	for ship: Dictionary in report.ships:
		lines.append("%s%s: %s" % ["◆ " if ship.enemy else "", ship.name, FATES[ship.fate]])
	if report.survived:
		var trouble := _save()
		lines.append("\nMateriel: %d for your trouble, and %d from wrecks." % [roundi(report.wage),
				roundi(report.salvage)])
		if trouble != "":
			lines.append(trouble)
		hud.show_window("Wave %d survived" % survived, "\n".join(lines),
				[["Continue", show_lull], ["Main menu", hud.show_menu]])
		return
	SafeFile.remove(save_dir.path_join(SAVE))
	var tally: Dictionary = state.tally
	lines.push_front(("%s has fallen." % state.place if battle.ships[0].status != "active"
			or battle.ships[0].air_lost else "Nobody is left to defend %s." % state.place)
			+ " You survived %s and beat %d visitors, of whom %d were seized. %s\n" % [_waves(survived),
			tally.beaten, tally.seized, best_results()])
	hud.show_window("The visitors are staying", "\n".join(lines),
			[["New run", show_menu], ["Main menu", hud.show_menu]])


# --- Words ---

func describe_ship(ship: Dictionary) -> String:
	var text := "%s: %s, hull %d%%, crew %d%%, %d of %d fighters, %d of %d points." % [ship.name,
			_class_name(ship["class"]), ceili(100.0 * ship.hull), ceili(100.0 * ship.crew),
			roundi(ship.fighters), roundi(ship.max_fighters), roundi(ship.points), roundi(ship.max_points)]
	return text if ship.fittings.is_empty() else "%s Fitted with %s." % [text,
			_list(ship.fittings.map(func(name: String) -> String: return name.to_lower()))]


## Who comes, from where, and what they are after.
func describe_party(party: Dictionary) -> String:
	var counts: Dictionary = {}
	for ship: Dictionary in party.ships:
		counts[ship["class"]] = counts.get(ship["class"], 0) + 1
	var ships: Array = counts.keys().map(func(type: String) -> String:
		return "%d %s%s" % [counts[type], _class_name(type), "" if counts[type] == 1 else "s"])
	var text := "%s, worth %d points, %s. %s" % [_list(ships), roundi(party.points), _arrivals(party),
			"They are after the station." if party.for_station else "They are after your ships."]
	if not is_equal_approx(party.pay, 1.0):
		text += " They pay %s." % ("%d%% more" % roundi(100.0 * (party.pay - 1.0)) if party.pay > 1.0
				else "%d%% less" % roundi(100.0 * (1.0 - party.pay)))
	return text


func _arrivals(party: Dictionary) -> String:
	var sides: Array = party.groups.map(func(group: Dictionary) -> String:
		return "the " + Hud.compass(group.angle))
	var gap: float = party.groups[1].seconds if sides.size() > 1 else 0.0
	if gap > 0.0:
		return "first from %s and then %s from %s" % [sides[0],
				("every " if sides.size() > 2 else "after ") + _time(gap), _sides(sides.slice(1))]
	return "from " + _sides(sides)


## Names each side once.
func _sides(sides: Array) -> String:
	var different: Array = []
	for side: String in sides:
		if side not in different:
			different.append(side)
	return "every side" if different.size() > 4 else _list(different)


func _list(words: Array) -> String:
	return words[0] if words.size() == 1 else "%s and %s" % [", ".join(words.slice(0, -1)), words[-1]]


func _waves(count: int) -> String:
	return "1 wave" if count == 1 else "%d waves" % count


func _class_name(id: String) -> String:
	return id.replace("_", " ")


func _time(seconds: float) -> String:
	return Hud.time_text(maxf(0.0, seconds))


func _level_name(id: String) -> String:
	for level: Dictionary in battle.difficulties:
		if level.id == id:
			return level.name
	return id
