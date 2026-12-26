extends SceneTree
## Playtest, second round: other ways through the lab, and what the repairs of round 1 may have broken.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/playtest_round2.gd -- --only=ph [--shots=/abs/folder]
## ph (titration with a pH meter), glass (how glass looks), heat (tripod, boiling, hot glass),
## odd (mixed handling), acid (water into concentrated acid, bare hands on broken glass).

const Student := preload("res://tests/playtest_student.gd")
var d: Student
var lab: LabGame
var session: LabSession


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	d = Student.new(self)
	var only := "ph"
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--only="):
			only = argument.trim_prefix("--only=")
	await d.begin(ProjectSettings.globalize_path("user://reports_playtest"))
	if await d.go("titration" if only == "ph" else ""):
		lab = d.lab
		session = lab.session
		await call("_" + only)
	await d.end()


func _to_bench() -> void:
	await d.walk_to(1.9, 1.9)
	await d.walk_to(0.35, 1.9)
	await d.walk_to(0.35, 1.25)


func _tell(note: String) -> void:
	print("  -- %s: score %s, running %s, speed %d, active %s | %s" % [note, session.safety.score, session.running, session.simulation.time_scale(),
			(session.safety.active as Array).map(func(h: Dictionary) -> String: return "%s/%s: %s" % [h.kind, h.severity, h.text]), lab.prompt.message()])


func _shows(meter: LabItem) -> String:
	return session.simulation.read(meter.id).text


## Titration in a beaker with a pH meter: the other way that step 4 offers.
func _ph() -> void:
	await d.dress()
	await d.walk_to(1.0, 2.0)
	await d.walk_to(-3.4, 2.0)
	await d.walk_to(-3.75, 2.45)
	var balance := d.fixed("balance")
	var boat := await d.fetch("weighing boat", "weighing_boat")
	await d.put_into(balance, 0.066)
	await d.wait(5.0)
	await d.look(boat, 0.01)
	await d.tap(&"switch")
	await d.wait(1.0)
	await d.fetch("khp", "khp")
	await d.look(boat, 0.01)
	d.offers("KHP bottle over the boat")
	await d.pour_until(func() -> bool: return session.simulation.read(balance.id).value > 0.5, 0.0, 60.0)
	await d.wait(5.0)
	print("  held until the display passed 0.500 g, it settles at ", _shows(balance))
	await d.put_away()
	var grams := await d.read_display(balance, boat, 0.01)
	await d.pick_up(boat, 0.01)
	await d.walk_to(-3.2, 2.0)
	await d.walk_to(-0.75, 1.3)
	await d.set_down(Vector3(-0.3, 0.9, 0.45))
	await d.fetch("burette stand", "burette_stand")
	var stand := await d.set_down(Vector3(-0.75, 0.9, 0.42))
	var burette := await d.fetch("50 ml burette", "burette_50")
	await d.put_into(stand, 0.008)
	var beaker := await d.fetch("250 ml beaker", "beaker_250")
	await d.put_into(stand, 0.008)
	await d.pick_up(boat, 0.01)
	await d.look(beaker, 0.05)
	await d.pour_until(func() -> bool: return boat.solid_g() < 0.0005, 200.0)
	await d.set_down(Vector3(-0.3, 0.9, 0.45))
	await d.fetch("deionized", "water")
	await d.look(beaker, 0.05)
	await d.pour_until(func() -> bool: return beaker.liquid_mL() > 95.0, 400.0)
	_tell("water as fast as it goes")
	await d.put_away()
	var meter := await d.fetch("ph meter", "ph_meter")
	await d.set_down(Vector3(-0.45, 0.9, 0.6))
	await d.look(meter, 0.05)
	d.offers("pH meter")
	await d.tap(&"switch")
	await d.wait(1.0)
	print("  calibrated: ", lab.prompt.message())
	await d.tap(&"adjust_down")
	d.offers("pH meter, after the wheel")
	await d.tap(&"switch")
	await d.wait(1.0)
	print("  calibrated again: ", lab.prompt.message())
	await d.pick_up(meter.electrode)
	await d.look(beaker, 0.05)
	d.offers("electrode at the beaker")
	await d.tap(&"use")
	d.check(meter.electrode.host == beaker, "the electrode stands in the beaker (%s)" % lab.prompt.message())
	await d.picture("ph_bench")
	await d.look(beaker, 0.03)
	d.offers("beaker with the electrode")
	var began := session.simulation.clock()
	d.send(&"stir", true)
	await d.speed(60)
	d.check(await d.until(func() -> bool: return beaker.solid_g() < 0.0005, 60.0), "the KHP dissolves")
	d.send(&"stir", false)
	await d.speed(1)
	print("  dissolved after %.0f s of lab time, pH shows %s" % [session.simulation.clock() - began, _shows(meter)])
	d.progress("dissolved")
	await d.fetch("0.1 m sodium hydroxide", "naoh_0_1m")
	await d.look(burette, 0.4)
	await d.pour_until(func() -> bool: return burette.liquid_mL() > 48.0, 400.0)
	_tell("burette filled as fast as it goes")
	await d.put_away()
	var start := d.eyes(burette, 0.05)
	await d.write_down("Burette, start", "%.2f" % start, "mL")
	await d.look(burette, 0.4)
	await d.tap(&"close_up")
	await d.wait(0.5)
	await d.tap(&"next_focus")
	await d.wait(0.6)
	d.send(&"stir", true)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 240.0))
	await d.wait(0.3)
	d.send(&"use", false)
	var about := grams / 204.22 / 0.1 * 1000.0
	var next := 0.0
	while d.eyes(burette, 0.1) - start < about * 0.9:
		if d.eyes(burette, 0.1) - start > next:
			print("    %.1f mL  pH %s" % [d.eyes(burette, 0.1) - start, _shows(meter)])
			next += 4.0
		await d.wait(0.2)
	await d.picture("ph_running")
	await d.tap(&"switch")
	await d.wait(3.0)
	# Drop by drop: the end point is where one drop raises the pH the most.
	var last := _shows(meter).to_float()
	var best := 0.0
	var end := 0.0
	for i: int in 130:
		await d.tap(&"use")
		await d.wait(2.5)
		var now := _shows(meter).to_float()
		if now - last > best:
			best = now - last
			end = d.eyes(burette, 0.05)
		last = now
		if now > 10.3:
			break
	print("  steepest at %.2f mL, %.2f per drop, last pH %.2f" % [end, best, last])
	d.send(&"stir", false)
	await d.picture("ph_end")
	await d.tap(&"close_up")
	await d.write_down("Burette, end", "%.2f" % end, "mL")
	d.progress("before the answers")
	var volume := end - start
	await d.hand_in([["khp_mass", "%.3f" % grams], ["volume", "%.2f" % volume], ["concentration", "%.5f" % (grams / 204.22 / volume * 1000.0)]], "ph")


## Every kind of glass, empty and with water, on the dark bench, from standing distance and closer.
func _glass() -> void:
	await _to_bench()
	var x := -0.35
	for one: Array in [["100 ml beaker", "beaker_100"], ["250 ml beaker", "beaker_250"], ["125 ml erl", "flask_125"], ["250 ml erl", "flask_250"], ["100 ml grad", "cylinder_100"], ["filter funnel", "filter_funnel"], ["test tube", "test_tube"]]:
		if await d.fetch(one[0], one[1]) == null:
			await d.key(KEY_ESCAPE)
			continue
		await d.set_down(Vector3(x, 0.9, 0.35))
		x += 0.2
	x = -0.3
	for one: Array in [["100 ml beaker", "beaker_100"], ["250 ml erl", "flask_250"], ["100 ml grad", "cylinder_100"]]:
		var item := await d.fetch(one[0], one[1])
		await d.set_down(Vector3(x, 0.9, 0.62))
		await d.fetch("deionized", "water")
		await d.fill_to(item, 60.0)
		await d.put_away()
		x += 0.25
	await d.aim_at(Vector3(0.25, 0.92, 0.75))
	await d.picture("glass_standing")
	await d.walk_to(0.35, 2.2)
	await d.aim_at(Vector3(0.25, 0.9, 0.8))
	await d.picture("glass_two_metres")
	await d.walk_to(0.35, 1.25)
	d.send(&"crouch", true)
	await d.wait(0.6)
	await d.aim_at(Vector3(0.2, 0.98, 0.5))
	await d.picture("glass_crouched")
	d.send(&"crouch", false)
	await d.walk_to(1.9, 1.9)
	await d.walk_to(3.4, 2.4)
	await d.aim_at((lab.stock.get_node("Spot_extinguisher_") as Node3D).global_position)
	await d.picture("extinguisher_wall")
	await d.tap(&"use")
	await d.wait(0.6)
	await d.aim_at(Vector3(2.0, 1.2, 0.0))
	await d.picture("extinguisher_held")


## Water boiled over a burner, hot glass, the hot plate.
func _heat() -> void:
	await d.dress()
	await _to_bench()
	var tripod := await d.fetch("tripod", "tripod")
	if tripod == null:
		return
	await d.set_down(Vector3(0.35, 0.9, 0.45))
	var beaker := await d.fetch("250 ml beaker", "beaker_250")
	await d.put_into(tripod, tripod.height - 0.004)
	await d.fetch("deionized", "water")
	await d.fill_to(beaker, 100.0)
	await d.put_away()
	var burner := await d.fetch("bunsen", "bunsen_burner")
	# First as anyone would: at the bench between the legs. Then at a leg.
	await d.aim_at(tripod.global_position + Vector3(0.0, 0.002, 0.02))
	d.offers("burner at the bench under the tripod")
	await d.picture("under_the_tripod")
	for offset: Vector3 in [Vector3(0.0, 0.15, 0.06), Vector3(-0.06, 0.1, 0.03), Vector3(0.06, 0.1, 0.03), Vector3(-0.07, 0.03, 0.04), Vector3(0.07, 0.03, 0.04), Vector3(0.0, tripod.height - 0.004, 0.06), Vector3(-0.06, tripod.height - 0.004, 0.0)]:
		await d.aim_at(tripod.global_position + offset)
		d.offers("burner, crosshair on %s" % lab.hand.target)
		if lab.hand.target == tripod and d.offer(&"use") != "":
			break
	await d.tap(&"use")
	d.check(burner.host == tripod, "the burner stands under the tripod (%s)" % lab.prompt.message())
	if burner.host != tripod:
		return
	await d.look(burner, 0.05)
	d.offers("burner under the tripod")
	await d.tap(&"switch")
	var thermometer := await d.fetch("thermometer", "thermometer")
	await d.put_into(beaker)
	await d.wait(1.0)
	await d.picture("heating")
	await d.speed(10)
	for i: int in 20:
		await d.wait(5.0)
		print("    %.0f s of lab time: %s, boiling %s, %.0f mL" % [session.simulation.clock(), _shows(thermometer), beaker.state.get("boiling", 0.0), beaker.liquid_mL()])
		if _shows(thermometer).to_float() > 99.0:
			break
	await d.wait(2.0)
	await d.picture("boiling")
	await d.speed(1)
	await d.look(burner, 0.05)
	await d.tap(&"switch")
	_tell("burner off")
	# Straight into the hand, still at 100 degrees.
	await d.pick_up(thermometer, 0.2)
	await d.put_away()
	await d.look(beaker)
	d.offers("hot beaker")
	await d.tap(&"use")
	await d.wait(1.0)
	_tell("hot beaker in the hand %s" % [lab.hand.held])
	await d.set_down(Vector3(0.0, 0.9, 0.5))
	var plate := await d.fetch("hot plate", "hot_plate")
	await d.set_down(Vector3(0.75, 0.9, 0.5))
	var flask := await d.fetch("250 ml erl", "flask_250")
	await d.put_into(plate)
	await d.look(plate, 0.03)
	await d.tap(&"switch")
	d.offers("hot plate on")
	await d.speed(10)
	await d.wait(40.0)
	await d.speed(1)
	await d.picture("empty_on_hot_plate")
	await d.fetch("deionized", "water")
	await d.fill_to(flask, 60.0)
	await d.wait(1.5)
	_tell("cold water into the hot, dry flask, broken %s" % flask.broken)
	await d.picture("thermal_shock")


## Handling: the trough thermometer, the pipette at an electrode, screens during a pour.
func _odd() -> void:
	await d.dress()
	await _to_bench()
	# Screens and Escape in the middle of a pour.
	var beaker := await d.fetch("250 ml beaker", "beaker_250")
	await d.set_down(Vector3(0.35, 0.9, 0.45))
	await d.fetch("deionized", "water")
	await d.look(beaker, 0.04)
	d.send(&"use", true)
	await d.wait(1.5)
	await d.key(KEY_TAB)
	var then := beaker.liquid_mL()
	await d.wait(1.0)
	d.send(&"use", false)
	await d.key(KEY_ESCAPE)
	await d.wait(1.0)
	print("  Tab during a pour: %.1f mL then, %.1f mL after; doing %s" % [then, beaker.liquid_mL(), lab.hand.is_busy()])
	await d.key(KEY_B)
	await d.write("beaker")
	await d.key(KEY_ENTER)
	await d.key(KEY_ENTER)
	await d.wait(0.2)
	print("  catalog with a full hand: ", lab.hand.held, " | ", lab.prompt.message(), " | screen ", d.app.front())
	await d.snap("full_hand")
	while d.app.front() != null:
		await d.key(KEY_ESCAPE)
	if lab.hand.held != null:
		await d.fill_to(beaker, 100.0)
		await d.put_away()
	# Pipette aimed at an electrode that stands in the beaker.
	var meter := await d.fetch("ph meter", "ph_meter")
	await d.set_down(Vector3(0.7, 0.9, 0.5))
	await d.pick_up(meter.electrode)
	await d.put_into(beaker, 0.05)
	var pipette := await d.fetch("25 ml pipette", "pipette_25")
	await d.look(meter.electrode, 0.12)
	d.offers("pipette at the electrode in the beaker")
	d.send(&"switch", true)
	await d.wait(3.0)
	d.send(&"switch", false)
	print("  E there: pipette %.1f mL, message '%s'" % [pipette.liquid_mL(), lab.prompt.message()])
	await d.look(beaker, 0.03)
	d.offers("pipette at the beaker")
	d.send(&"switch", true)
	await d.wait(8.0)
	d.send(&"switch", false)
	print("  E at the beaker: pipette %.1f mL" % pipette.liquid_mL())
	await d.aim_at(Vector3(0.0, 0.9, 0.5))
	d.offers("full pipette at the bench")
	await d.tap(&"put_away")
	print("  X with a full pipette: held %s, %s" % [lab.hand.held, lab.prompt.message()])
	if lab.hand.held != null:
		await d.look(beaker, 0.03)
		await d.tap(&"use")
		await d.wait(3.0)
		await d.tap(&"use")
		await d.until(func() -> bool: return pipette.liquid_mL() < 0.05, 40.0)
		await d.put_away()
	# Trough with a thermometer in it.
	await d.fetch("trough", "water_trough")
	await d.set_down(Vector3(-0.1, 0.9, 0.5))
	var trough := lab.hand.target as LabItem
	await d.fetch("deionized", "water")
	await d.look(trough, 0.03)
	await d.pour_until(func() -> bool: return trough.liquid_mL() > 1500.0, 400.0, 60.0)
	_tell("trough filled from the bottle")
	await d.put_away()
	var thermometer := await d.fetch("thermometer", "thermometer")
	await d.look(trough, 0.03)
	d.offers("thermometer at the trough")
	await d.tap(&"use")
	await d.wait(2.0)
	await d.picture("trough_thermometer")
	await d.look(trough, 0.03)
	d.offers("trough with the thermometer")
	await d.look(thermometer, 0.2)
	d.offers("thermometer in the trough")
	await d.tap(&"use")
	print("  taken out again: ", lab.hand.held)
	await d.put_away()
	# A splash of a harmful liquid with goggles on: the message for T.
	var target := await d.fetch("250 ml beaker", "beaker_250")
	await d.set_down(Vector3(0.35, 0.9, 0.72))
	await d.fetch("hydrochloric acid, 1 m", "hcl_1m")
	await d.look(target, 0.04)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 400.0))
	await d.wait(2.5)
	d.send(&"use", false)
	await d.wait(0.4)
	_tell("1 M acid as fast as it goes, with goggles")
	await d.picture("splash_goggles")
	await d.key(KEY_T)
	await d.wait(0.2)
	_tell("T")
	await d.picture("speed_refused")
	for digit: Key in [KEY_1, KEY_3, KEY_2]:
		await d.key(digit)
		await d.wait(0.3)
		_tell("answer %d" % (digit - KEY_0))
	await d.wait(16.0)
	_tell("later")
	await d.key(KEY_T)
	await d.wait(0.2)
	_tell("T again")


## Water into concentrated sulfuric acid, broken glass with bare hands.
func _acid() -> void:
	await d.dress(["lab_coat", "goggles"])
	await _to_bench()
	await d.fetch("100 ml beaker", "beaker_100")
	await d.walk_to(0.35, 2.0)
	await d.aim_at(Vector3(0.35, 0.6, 1.6))
	await d.tap(&"let_go")
	await d.wait(1.0)
	var pieces: LabItem = null
	for id: int in session.items:
		if session.items[id].broken:
			pieces = session.items[id]
	await d.aim_at(Vector3(0.6, 0.0, 1.2))
	await d.picture("pieces_floor")
	if d.check(pieces != null, "the beaker breaks"):
		await d.look(pieces, 0.01)
		await d.picture("pieces")
		await d.tap(&"use")
		await d.wait(4.0)
		_tell("picked up by hand without gloves")
		await d.snap("pieces_by_hand")
	if not session.running:
		if d.app.front() is IncidentScreen:
			await d.click((d.app.front() as IncidentScreen).again)
			await d.wait(1.0)
		await d.dress()
	else:
		await d.dress(["gloves"])
	await _to_bench()
	var beaker := await d.fetch("250 ml beaker", "beaker_250")
	await d.set_down(Vector3(0.35, 0.9, 0.5))
	if await d.fetch("sulfuric acid, conc", "h2so4_conc") == null:
		print("  no such bottle; in the hand ", lab.hand.held)
		return
	await d.fill_to(beaker, 40.0)
	await d.put_away()
	await d.fetch("deionized", "water")
	await d.look(beaker, 0.04)
	await d.pour_until(func() -> bool: return beaker.liquid_mL() > 60.0 or not session.running, 60.0)
	await d.wait(2.0)
	_tell("water into the acid")
	await d.snap("water_into_acid")


## Does the crosshair find the fume hood from everywhere a student may stand? Also the spray of the extinguisher.
func _hood() -> void:
	await d.walk_to(1.9, 2.0)
	await d.walk_to(-2.6, 2.0)
	var found := 0
	var all := 0
	for place: Vector2 in [Vector2(-2.7, -1.6), Vector2(-2.9, -1.4), Vector2(-3.0, -1.9), Vector2(-2.6, -1.2), Vector2(-3.1, -1.6)]:
		await d.walk_to(place.x, place.y)
		var line := ""
		for z: float in [-2.2, -1.9, -1.62, -1.3, -1.0]:
			for y: float in [2.05, 2.15, 2.3]:
				await d.aim_at(Vector3(-3.65, y, z))
				all += 1
				var hit := d.offer(&"switch") == "Fans at full speed"
				found += int(hit)
				line += "+" if hit else "."
			line += " "
		print("  standing at %s: %s" % [lab.player.global_position, line])
	print("  the hood is offered in %d of %d looks at its front" % [found, all])


## Is the spray of the fire extinguisher seen?
func _spray() -> void:
	await d.dress(["lab_coat", "goggles"])
	await d.walk_to(3.4, 2.4)
	await d.aim_at((lab.stock.get_node("Spot_extinguisher_") as Node3D).global_position)
	await d.tap(&"use")
	await _to_bench()
	await d.aim_at(Vector3(0.35, 0.9, 0.4))
	await d.tap(&"use")
	for i: int in 4:
		await d.picture("spray_%d" % i)


## Calibrates the pH meter with two buffers and reads the first one again.
func _calibrate() -> void:
	await d.dress()
	await _to_bench()
	var meter := await d.fetch("ph meter", "ph_meter")
	await d.set_down(Vector3(0.75, 0.9, 0.5))
	var x := 0.4
	for one: Array in [["buffer 7", "buffer_7"], ["buffer 4", "buffer_4"]]:
		var beaker := await d.fetch("100 ml beaker", "beaker_100")
		await d.set_down(Vector3(x, 0.9, 0.5))
		await d.key(KEY_B)
		var catalog := d.app.front() as CatalogScreen
		await d.write("buffer")
		await d.click(catalog.rows["reagent:" + one[1]])
		await d.click(catalog.take_button)
		await d.fill_to(beaker, 70.0)
		await d.put_away()
		await d.pick_up(meter.electrode, 0.1)
		await d.put_into(beaker, 0.03)
		await d.look(meter, 0.05)
		if one[1] == "buffer_4":
			await d.tap(&"adjust_down")
			if not d.offer(&"switch").ends_with("4"):
				await d.tap(&"adjust_down")
		d.offers("meter with the electrode in " + one[0])
		for i: int in 60:
			await d.wait(1.0)
			await d.tap(&"switch")
			await d.wait(0.2)
			if lab.prompt.message().begins_with("Calibrated"):
				break
		print("  %s: '%s', the display shows %s" % [one[0], lab.prompt.message(), session.simulation.read(meter.id).text])
		x -= 0.3
	await d.wait(3.0)
	await d.picture("calibrated")
