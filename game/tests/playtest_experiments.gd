extends SceneTree
## Playtest of one Guided Experiment from the menu to the saved report, with what a student has.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/playtest_experiments.gd -- --only=titration [--shots=/abs/folder]
## titration, calorimetry, gravimetric, gas, or careless (calorimetry with typical mistakes).
## Other ways a student may go: --hold (solids by holding the button), --sink (gas tube filled at the
## tap), --at-once (calorimetry, the second solution poured as fast as the hand can tilt).

const Student := preload("res://tests/playtest_student.gd")
var d: Student
var lab: LabGame
var session: LabSession


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	d = Student.new(self)
	var only := "titration"
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--only="):
			only = argument.trim_prefix("--only=")
	await d.begin(ProjectSettings.globalize_path("user://reports_playtest"))
	if await d.go("calorimetry" if only == "careless" else only):
		lab = d.lab
		session = lab.session
		await call("_" + only)
	await d.end()


func _way(name_of: String) -> bool:
	return OS.get_cmdline_user_args().has("--" + name_of)


func _to_balance() -> void:
	await d.walk_to(1.0, 2.0)
	await d.walk_to(-3.4, 2.0)
	await d.walk_to(-3.75, 2.45)


func _weigh_solid(reagent: String, words: String, enough_g: float) -> LabItem:
	await _to_balance()
	var balance := d.fixed("balance")
	var boat := await d.fetch("weighing boat", "weighing_boat")
	await d.put_into(balance, 0.066)
	await d.wait(5.0)
	await d.look(boat, 0.01)
	d.offers("boat on the balance")
	await d.tap(&"switch")
	await d.wait(1.0)
	if reagent == "khp":
		# As the hint says: with the spatula, from a bottle on the table.
		var bottle := await d.fetch(words, reagent)
		await d.set_down(Vector3(-3.83, 0.8, 2.95))
		await d.fetch("spatula", "spatula")
		for i: int in 4:
			await d.look(bottle)
			if i == 0:
				d.offers("spatula at the bottle")
			await d.tap(&"use")
			await d.look(boat, 0.01)
			await d.tap(&"use")
			await d.wait(3.0)
			if i == 0:
				await d.picture("boat_spatula")
			if session.simulation.read(balance.id).value > enough_g:
				break
		await d.put_away()
		await d.pick_up(bottle)
		await d.put_away()
	else:
		await d.fetch(words, reagent)
		await d.look(boat, 0.01)
		d.offers("bottle over the boat")
		if _way("hold"):
			await d.pour_until(func() -> bool: return session.simulation.read(balance.id).value > enough_g, 0.0)
			await d.wait(5.0)
			print("  held until the display passed %.3f g, it settles at %s" % [enough_g, session.simulation.read(balance.id).text])
		# The display lags behind, so the student taps and waits.
		for i: int in 12:
			if session.simulation.read(balance.id).value > enough_g:
				break
			await d.tap(&"use")
			await d.wait(2.5)
			print("  after tap %d the display shows %s" % [i + 1, session.simulation.read(balance.id).text])
		await d.put_away()
	await d.read_display(balance, boat, 0.01)
	await d.picture("weighed")
	print("  really on the boat %.4f g" % boat.solid_g())
	return boat


func _titration() -> void:
	await d.dress()
	d.progress("dressed")
	var boat := await _weigh_solid("khp", "khp", 0.4)
	var grams := d.noted("g")
	await d.pick_up(boat, 0.01)
	await d.walk_to(-3.2, 2.0)
	await d.walk_to(-0.75, 1.3)
	await d.set_down(Vector3(-0.35, 0.9, 0.45))
	await d.fetch("burette stand", "burette_stand")
	var stand := await d.set_down(Vector3(-0.75, 0.9, 0.42))
	var burette := await d.fetch("50 ml burette", "burette_50")
	await d.put_into(stand, 0.008)
	var flask := await d.fetch("250 ml erl", "flask_250")
	await d.put_into(stand, 0.008)
	await d.pick_up(boat, 0.01)
	await d.look(flask, 0.05)
	d.offers("boat over the flask")
	await d.pour_until(func() -> bool: return boat.solid_g() < 0.0005, 200.0)
	print("  left on the boat %.4f g" % boat.solid_g())
	await d.set_down(Vector3(-0.35, 0.9, 0.45))
	var cylinder := await d.fetch("100 ml grad", "cylinder_100")
	await d.set_down(Vector3(-0.2, 0.9, 0.6))
	await d.fetch("deionized", "water")
	await d.fill_to(cylinder, 50.0)
	await d.put_away()
	await d.pick_up(cylinder)
	await d.look(flask, 0.05)
	await d.pour_until(func() -> bool: return cylinder.liquid_mL() < 0.6, 60.0)
	await d.set_down(Vector3(-0.2, 0.9, 0.6))
	await d.fetch("phenolphthalein", "phenolphthalein")
	await d.look(flask, 0.05)
	await d.tap(&"use")
	await d.tap(&"use")
	await d.put_away()
	d.progress("before swirling")
	await d.look(flask, 0.05)
	var began := session.simulation.clock()
	d.send(&"stir", true)
	await d.speed(10)
	d.check(await d.until(func() -> bool: return flask.solid_g() < 0.0005, 150.0), "the KHP dissolves")
	d.send(&"stir", false)
	await d.speed(1)
	print("  dissolving took %.0f s of lab time" % (session.simulation.clock() - began))
	await d.fetch("0.1 m sodium hydroxide", "naoh_0_1m")
	await d.look(burette, 0.4)
	await d.pour_until(func() -> bool: return burette.liquid_mL() > 49.0, 60.0)
	await d.put_away()
	await d.picture("bench")
	await d.look(burette, 0.4)
	await d.tap(&"close_up")
	await d.wait(0.8)
	await d.picture("burette_closeup")
	d.mouse(Vector2(0.0, lab.close_up.rise() / 0.0002))
	await d.wait(0.3)
	await d.picture("burette_level")
	var start := d.eyes(burette, 0.05)
	d.offers("burette close-up")
	await d.tap(&"close_up")
	await d.write_down("Burette, start", "%.2f" % start, "mL")
	d.progress("filled")
	await d.look(burette, 0.4)
	await d.tap(&"close_up")
	await d.wait(0.5)
	await d.tap(&"next_focus")
	await d.wait(0.6)
	d.offers("stopcock")
	d.send(&"stir", true)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 240.0))
	await d.wait(0.3)
	d.send(&"use", false)
	# Fast to 90 % of what the label "about 0.1 M" promises, watching the scale.
	var about := grams / 204.22 / 0.1 * 1000.0
	await d.until(func() -> bool: return d.eyes(burette, 0.1) - start > about * 0.9, 150.0)
	await d.picture("running")
	await d.tap(&"switch")
	await d.wait(1.5)
	var pink := func() -> bool: return flask.state.liquids[0].color.a > 0.02
	d.check(not pink.call(), "colorless before the end point")
	var drops := 0
	while not pink.call() and drops < 160:
		await d.tap(&"use")
		await d.wait(0.6)
		drops += 1
	await d.wait(3.0)
	d.send(&"stir", false)
	print("  pink stays %s after %d drops" % [pink.call(), drops])
	await d.picture("end_point")
	await d.tap(&"close_up")
	var end := d.eyes(burette, 0.05)
	await d.write_down("Burette, end", "%.2f" % end, "mL")
	await d.picture("end_point_room")
	var volume := end - start
	d.progress("before the answers")
	await d.hand_in([["khp_mass", "%.3f" % grams], ["volume", "%.2f" % volume], ["concentration", "%.5f" % (grams / 204.22 / volume * 1000.0)]], "titration")


func _calorimetry() -> void:
	await d.dress()
	await d.walk_to(1.9, 1.9)
	await d.walk_to(0.35, 1.9)
	await d.walk_to(0.35, 1.25)
	var cup := await d.fetch("calorimeter", "calorimeter")
	await d.set_down(Vector3(0.35, 0.9, 0.5))
	var acid := await d.fetch("100 ml grad", "cylinder_100")
	await d.set_down(Vector3(0.1, 0.9, 0.5))
	var base := await d.fetch("100 ml grad", "cylinder_100")
	await d.set_down(Vector3(0.6, 0.9, 0.5))
	await d.fetch("hydrochloric acid, 1 m", "hcl_1m")
	await d.fill_to(acid, 49.0)
	await d.put_away()
	await d.fetch("sodium hydroxide, 1 m", "naoh_1m")
	await d.fill_to(base, 49.0)
	await d.put_away()
	await d.look(acid, 0.1)
	await d.tap(&"close_up")
	await d.wait(0.8)
	d.mouse(Vector2(0.0, lab.close_up.rise() / 0.0002))
	await d.wait(0.3)
	await d.picture("cylinder")
	await d.tap(&"close_up")
	var acid_mL := d.eyes(acid, 0.5)
	var base_mL := d.eyes(base, 0.5)
	await d.write_down("HCl", "%.1f" % acid_mL, "mL")
	await d.write_down("NaOH", "%.1f" % base_mL, "mL")
	await d.pick_up(acid)
	await d.look(cup)
	await d.pour_until(func() -> bool: return acid.liquid_mL() < 0.6, 60.0)
	await d.set_down(Vector3(0.1, 0.9, 0.5))
	var thermometer := await d.fetch("thermometer", "thermometer")
	await d.put_into(cup, 0.08)
	await d.wait(8.0)
	d.progress("first in")
	var cold := await d.read_display(thermometer, thermometer, 0.2)
	await d.picture("thermometer")
	await d.pick_up(base)
	await d.look(cup, 0.04)
	d.offers("base over the cup with the thermometer in it")
	await d.pour_until(func() -> bool: return base.liquid_mL() < 0.6 or not session.running, 400.0 if _way("at-once") else 110.0)
	print("  safety after the pour: ", session.safety)
	await d.picture("poured")
	if not session.running:
		await d.snap("ended")
		return
	await d.set_down(Vector3(0.6, 0.9, 0.5))
	await d.look(cup, 0.04)
	d.send(&"stir", true)
	await d.wait(15.0)
	d.send(&"stir", false)
	await d.picture("stirred")
	var hot := await d.read_display(thermometer, thermometer, 0.2)
	var rise := hot - cold
	var heat := ((acid_mL + base_mL) * 4.18 + 7.8) * rise / 1000.0
	print("  rise %.1f, heat %.3f" % [rise, heat])
	d.progress("before the answers")
	await d.hand_in([["rise", "%.1f" % rise], ["heat", "%.3f" % heat], ["enthalpy", "%.2f" % (-heat / (minf(acid_mL, base_mL) / 1000.0))]], "calorimetry")


## No goggles, straight from the bottles, no patience, no stirring, joules for kilojoules, wrong sign.
func _careless() -> void:
	await d.walk_to(1.9, 1.9)
	await d.walk_to(0.35, 1.9)
	await d.walk_to(0.35, 1.25)
	var cup := await d.fetch("calorimeter", "calorimeter")
	await d.set_down(Vector3(0.35, 0.9, 0.5))
	await d.fetch("sodium hydroxide, 1 m", "naoh_1m")
	await d.fill_to(cup, 50.0, 60.0)
	await d.picture("no_goggles")
	await d.put_away()
	var thermometer := await d.fetch("thermometer", "thermometer")
	await d.put_into(cup, 0.08)
	await d.look(thermometer, 0.2)
	await d.tap(&"note_reading")
	print("  noted at once ", session.notebook)
	await d.fetch("hydrochloric acid, 1 m", "hcl_1m")
	await d.look(cup, 0.04)
	d.offers("acid over the cup")
	# Tilts far too much, looks away, and overfills by half.
	await d.pour_until(func() -> bool: return cup.liquid_mL() > 125.0 or not session.running, 330.0)
	await d.picture("careless_pour")
	print("  safety ", session.safety)
	if not session.running:
		print("  the Session has ended: ", app_front())
		await d.snap("careless_end")
		return
	await d.wait(1.0)
	if not (session.safety.active as Array).is_empty():
		await d.picture("careless_banner")
		await d.key(KEY_2)
		await d.wait(16.0)
		await d.picture("careless_after")
	if lab.hand.held != null:
		await d.put_away()
	await d.look(thermometer, 0.2)
	await d.tap(&"note_reading")
	print("  noted without stirring ", session.notebook[-1])
	d.progress("careless")
	var rise := d.noted("°C") - (session.notebook[0].value as String).to_float()
	await d.hand_in([["rise", "%.1f" % rise], ["heat", "%.0f" % (100.0 * 4.18 * rise)], ["enthalpy", "%.1f" % (100.0 * 4.18 * rise / 1000.0 / 0.05)]], "careless")


func app_front() -> Control:
	return d.app.front()


func _gravimetric() -> void:
	await d.dress()
	await _to_balance()
	var balance := d.fixed("balance")
	var paper := await d.fetch("filter paper", "filter_paper")
	await d.put_into(balance, 0.066)
	await d.wait(5.0)
	var empty := await d.read_display(balance, paper)
	await d.pick_up(paper)
	await d.walk_to(-1.0, 2.1)
	await d.walk_to(-0.75, 2.4)
	await d.set_down(Vector3(-0.2, 0.9, 2.95))
	var beaker := await d.fetch("250 ml beaker", "beaker_250")
	await d.set_down(Vector3(-0.5, 0.9, 2.95))
	var sample := await d.fetch("100 ml beaker", "beaker_100")
	await d.set_down(Vector3(-0.75, 0.9, 2.95))
	var catcher := await d.fetch("600 ml beaker", "beaker_600")
	await d.set_down(Vector3(-1.05, 0.9, 2.95))
	var funnel := await d.fetch("filter funnel", "filter_funnel")
	await d.put_into(catcher, 0.08)
	await d.pick_up(paper)
	await d.put_into(funnel, 0.18)
	await d.fetch("sulfate sample", "sulfate_unknown")
	await d.fill_to(sample, 40.0)
	await d.put_away()
	var pipette := await d.fetch("25 ml pipette", "pipette_25")
	if pipette == null:
		d.put_away()
		pipette = await d.fetch("pipette", "pipette_25")
	await d.look(sample)
	d.offers("pipette at the sample")
	d.send(&"switch", true)
	await d.wait(9.0)
	d.send(&"switch", false)
	print("  pipette ", d.lab.prompt.message())
	await d.look(beaker)
	await d.tap(&"use")
	await d.wait(2.0)
	await d.picture("pipette")
	await d.until(func() -> bool: return pipette.liquid_mL() < 0.02, 60.0)
	await d.put_away()
	d.progress("sample in")
	var cylinder := await d.fetch("100 ml grad", "cylinder_100")
	await d.set_down(Vector3(-0.35, 0.9, 2.75))
	await d.fetch("barium chloride", "bacl2_0_1m")
	await d.fill_to(cylinder, 30.0)
	await d.put_away()
	await d.pick_up(cylinder)
	await d.look(beaker)
	d.offers("cylinder over the beaker")
	d.send(&"stir", true)
	await d.pour_until(func() -> bool: return cylinder.liquid_mL() < 0.6, 40.0)
	d.send(&"stir", false)
	await d.picture("precipitate")
	await d.set_down(Vector3(-0.35, 0.9, 2.75))
	d.progress("precipitated")
	await d.speed(10)
	for round_of: int in 4:
		await d.pick_up(beaker)
		await d.look(funnel, 0.19)
		if round_of == 0:
			d.offers("beaker over the funnel")
		for portion: int in 6:
			if beaker.liquid_mL() < 0.3:
				break
			d.send(&"stir", true)
			await d.wait(0.6)
			await d.pour_until(func() -> bool: return paper.liquid_mL() > 18.0 or beaker.liquid_mL() < 0.3, 60.0)
			d.send(&"stir", false)
			if round_of == 0 and portion == 1:
				await d.picture("filtering")
			await d.until(func() -> bool: return paper.liquid_mL() < 3.0, 60.0)
		await d.set_down(Vector3(-0.5, 0.9, 2.95))
		if round_of < 3:
			await d.fetch("deionized", "water")
			await d.fill_to(beaker, beaker.liquid_mL() + 15.0)
			await d.put_away()
	await d.wait(3.0)
	d.progress("washed")
	var oven := d.fixed("drying_oven")
	await d.walk_to(-1.7, 2.1)
	await d.aim_at(oven.global_transform * Vector3(0.1, 0.65, 0.275))
	d.offers("oven panel")
	await d.tap(&"switch")
	await d.aim_at(oven.global_transform * Vector3(0.0, 0.3, 0.275))
	d.offers("oven door")
	await d.tap(&"switch")
	await d.wait(0.8)
	await d.look(funnel, 0.19)
	d.offers("funnel with paper")
	await d.tap(&"use")
	await d.aim_at(oven.global_transform * Vector3(0.0, 0.333, 0.05))
	d.offers("paper at the oven")
	await d.tap(&"use")
	d.check(paper.host == oven, "the paper is in the oven (%s)" % lab.prompt.message())
	await d.picture("oven_open")
	await d.aim_at(oven.global_transform * Vector3(-0.2, 0.05, 0.275))
	await d.tap(&"switch")
	await d.wait(0.8)
	await d.speed(60)
	await d.wait(90.0)
	await d.speed(1)
	var full := 0.0
	for round_of: int in 5:
		await d.aim_at(oven.global_transform * Vector3(0.0, 0.3, 0.275))
		await d.tap(&"switch")
		await d.wait(0.8)
		await d.pick_up(paper)
		await d.walk_to(-3.4, 2.0)
		await d.walk_to(-3.75, 2.45)
		await d.put_into(balance, 0.066)
		await d.speed(10)
		await d.wait(60.0)
		await d.speed(1)
		var now := await d.read_display(balance, paper)
		d.progress("weighing %d" % (round_of + 1))
		var same := absf(now - full) <= 0.0015
		full = now
		if same:
			break
		await d.pick_up(paper)
		await d.walk_to(-3.4, 2.0)
		await d.walk_to(-1.7, 2.1)
		await d.aim_at(oven.global_transform * Vector3(0.0, 0.333, 0.05))
		await d.tap(&"use")
		d.check(paper.host == oven, "back in the oven (%s)" % lab.prompt.message())
		await d.aim_at(oven.global_transform * Vector3(-0.2, 0.05, 0.275))
		await d.tap(&"switch")
		await d.wait(0.8)
		await d.speed(60)
		await d.wait(30.0)
		await d.speed(1)
	await d.picture("weighed_solid")
	d.progress("before the answers")
	var solid := full - empty
	await d.hand_in([["solid", "%.3f" % solid], ["concentration", "%.5f" % (solid / 233.38 / 0.025)]], "gravimetric")
	_log_of("pipette")


func _gas() -> void:
	await d.dress()
	var boat := await _weigh_solid("mg_ribbon", "magnesium", 0.036)
	var grams := d.noted("g")
	var barometer := d.fixed("barometer")
	await d.look(barometer, 0.0)
	d.offers("barometer")
	await d.tap(&"note_reading")
	await d.picture("barometer")
	print("  barometer noted ", session.notebook[-1])
	await d.pick_up(boat, 0.01)
	await d.walk_to(-2.5, 1.9)
	await d.walk_to(1.8, 1.8)
	await d.walk_to(1.9, -1.9)
	await d.walk_to(1.3, -2.3)
	await d.set_down(Vector3(1.0, 0.9, -2.95))
	var trough := await d.fetch("trough", "water_trough")
	await d.aim_at(Vector3(1.36, 0.9, -3.0))
	d.offers("trough at the sink")
	d.send(&"switch", true)
	await d.wait(18.0)
	d.send(&"switch", false)
	print("  trough %.0f mL" % trough.liquid_mL())
	await d.walk_to(0.4, -2.3)
	await d.set_down(Vector3(0.45, 0.9, -3.0))
	var tube := await d.fetch("gas", "gas_tube_50")
	if tube == null:
		return
	if _way("sink"):
		await d.walk_to(1.3, -2.3)
		await d.aim_at(Vector3(1.36, 0.9, -3.0))
		d.offers("tube at the sink")
		d.send(&"switch", true)
		await d.wait(12.0)
		d.send(&"switch", false)
		print("  tube at the sink: %s" % lab.prompt.message())
		await d.walk_to(0.4, -2.3)
	await d.look(trough, 0.09)
	d.offers("tube at the trough")
	if not _way("sink"):
		await d.tap(&"switch")
	await d.tap(&"use")
	d.check(tube.is_inverted(), "the tube stands in the trough (%s)" % lab.prompt.message())
	await d.picture("tube_in_trough")
	var flask := await d.fetch("125 ml erl", "flask_125")
	await d.set_down(Vector3(0.1, 0.9, -2.95))
	var cylinder := await d.fetch("100 ml grad", "cylinder_100")
	await d.set_down(Vector3(-0.1, 0.9, -2.95))
	await d.fetch("hydrochloric acid, 1 m", "hcl_1m")
	await d.fill_to(cylinder, 49.0)
	await d.put_away()
	await d.pick_up(cylinder)
	await d.look(flask)
	await d.pour_until(func() -> bool: return cylinder.liquid_mL() < 0.6, 60.0)
	await d.set_down(Vector3(-0.1, 0.9, -2.95))
	d.progress("acid in")
	await d.pick_up(boat, 0.01)
	await d.look(flask, 0.06)
	await d.pour_until(func() -> bool: return boat.solid_g() < 0.0005, 260.0)
	await d.set_down(Vector3(-0.4, 0.9, -2.95))
	await d.fetch("delivery", "stopper_tube")
	await d.put_into(flask, 0.06)
	await d.picture("gas_running")
	d.progress("joined")
	await d.speed(10)
	await d.wait(30.0)
	await d.speed(1)
	await d.picture("gas_done")
	var thermometer := await d.fetch("thermometer", "thermometer")
	# At the end of the trough that is free of the tube.
	await d.aim_at(trough.global_position + Vector3(-0.1, 0.03, 0.09))
	d.offers("thermometer at the trough")
	await d.tap(&"use")
	print("  thermometer: held %s, %s" % [lab.hand.held, lab.prompt.message()])
	if lab.hand.held == null:
		await d.read_display(thermometer, thermometer, 0.2)
	else:
		await d.set_down(Vector3(-0.35, 0.9, -3.1))
		await d.read_display(thermometer, thermometer, 0.02)
	await d.look(tube, 0.0)
	d.offers("tube")
	await d.tap(&"close_up")
	await d.wait(0.8)
	await d.picture("tube_closeup")
	d.mouse(Vector2(0.0, lab.close_up.rise() / 0.0002))
	await d.wait(0.3)
	await d.picture("tube_level")
	# Eyes: the drawn level of the gas in the tube, to 0.1 mL.
	var volume := snappedf(tube.state.gas_volume_mL, 0.1)
	await d.tap(&"close_up")
	await d.write_down("Gas", "%.1f" % volume, "mL")
	d.progress("before the answers")
	var kelvin := d.noted("°C") + 273.15
	var pressure := d.noted("kPa")
	var vapor := 0.61094 * exp(17.625 * (kelvin - 273.15) / (kelvin - 273.15 + 243.04))
	var moles := grams / 24.305
	print("  T %.2f K, p %.2f kPa, vapor %.2f kPa, volume %.1f mL" % [kelvin, pressure, vapor, volume])
	await d.hand_in([["moles", "%.6f" % moles], ["volume", "%.1f" % volume], ["molar_volume", "%.2f" % (volume / 1000.0 * (pressure - vapor) / pressure / moles)]], "gas")
	_log_of("tube")


## Only after the grade, to explain what the grade said: what the Experiment Log kept.
func _log_of(what: String) -> void:
	for line: String in session.simulation.experiment_log().split("\n"):
		if line.contains(what) or line.contains("dispense") or line.contains("draw_up") or line.contains("gas_tube"):
			print("  LOG ", line.left(300))
