extends SceneTree
## Plays the eyewash, the fume hood's sash and fans, the spatula, the hot plate, the stopper, the
## cabinet and wiping up with keys and mouse.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/play_safety.gd [-- --shots=/abs/folder]

func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	var d := LabDriver.new(self)
	await d.open()
	var lab := d.lab
	var session := lab.session
	var hand := lab.hand

	# The cabinet: the wheel chooses, a click takes, a click puts away.
	await d.walk_to(3.0, 0.0)
	await d.walk_to(3.7, -1.9)
	await d.aim_at(Vector3(4.0, 1.3, -2.87))
	var first: String = hand.options[&"use"].text
	await d.tap(&"adjust_down")
	d.check(hand.options[&"use"].text != first, "the wheel chooses: %s, %s" % [first, hand.options[&"use"].text])
	await d.tap(&"use")
	d.check(hand.held != null, "something is in the hand")
	await d.tap(&"use")
	d.check(hand.held == null, "and back in the cabinet")

	for item: String in ["goggles", "gloves", "lab_coat"]:
		session.wear(item, true)
	await d.walk_to(1.9, 1.8)
	await d.walk_to(0.35, 1.25)

	# Solid with the spatula, from a bottle on the bench.
	var beaker := await d.bring("apparatus", "beaker_250", Vector3(0.3, 0.9, 0.5))
	var salt := await d.bring("reagent", "nacl", Vector3(0.05, 0.9, 0.5))
	hand.take("apparatus", "spatula")
	await d.look(salt)
	await d.tap(&"adjust_up")
	await d.tap(&"use")
	await d.look(beaker)
	await d.picture("spatula")
	await d.tap(&"use")
	d.check(beaker.solid_g() > 0.1 and beaker.solid_g() < 0.6, "a spatula of salt: %.3f g" % beaker.solid_g())
	hand.put_back()

	# Hot plate.
	hand.take("reagent", "water")
	await d.look(beaker)
	await d.pour_until(func() -> bool: return beaker.liquid_mL() > 60.0, 90.0)
	hand.put_back()
	var plate := await d.bring("apparatus", "hot_plate", Vector3(0.65, 0.9, 0.5))
	await d.pick_up(beaker)
	await d.put_into(plate, 0.1)
	await d.aim_at(plate.global_transform * Vector3(0.0, 0.05, 0.12))
	await d.tap(&"switch")
	for i: int in 3:
		await d.tap(&"adjust_up")
	d.check(plate.is_on() and plate.state.level > 0.7, "the hot plate is on at %.1f" % plate.state.level)
	var cold: float = beaker.state.temperature_C
	session.simulation.set_time_scale(10)
	await d.wait(20.0)
	session.simulation.set_time_scale(1)
	d.check(beaker.state.temperature_C > cold + 3.0, "it warms the beaker: %.1f to %.1f °C" % [cold, beaker.state.temperature_C])
	await d.tap(&"switch")

	# A stopper goes in and out.
	var flask := await d.bring("apparatus", "flask_125", Vector3(-0.2, 0.9, 0.5))
	await d.look(flask)
	await d.tap(&"switch")
	d.check(flask.state.stoppered, "the stopper is in")
	await d.tap(&"switch")
	d.check(not flask.state.stoppered, "the stopper is out")

	# Too much runs over and is wiped up.
	var small := await d.bring("apparatus", "cylinder_10", Vector3(0.05, 0.9, 0.7))
	hand.take("reagent", "water")
	await d.look(small)
	await d.pour_until(func() -> bool: return not session.spills.is_empty(), 60.0)
	hand.put_back()
	var spill := session.spills[0]
	var edge := spill.global_position + Vector3(0.0, 0.002, 0.03)
	await d.aim_at(edge)
	await d.picture("spill")
	if d.check(hand.target == spill, "the spill is in view"):
		await d.tap(&"switch")
		d.check(session.spills.is_empty(), "it is wiped up")

	# Acid poured far too fast splashes. The eyewash answers it.
	hand.take("reagent", "hcl_6m")
	await d.look(flask, 0.06)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 400.0))
	var splashed := await d.until(func() -> bool: return not (session.safety.active as Array).is_empty(), 4.0)
	d.send(&"use", false)
	await d.wait(0.1)
	d.check(splashed, "a careless pour splashes")
	d.check(session.running, "with goggles it is not the end")
	await d.picture("splash")
	hand.put_back()
	await d.walk_to(1.9, 1.8)
	await d.walk_to(3.4, 2.3)
	await d.aim_at(Vector3(4.2, 0.95, 2.65))
	var before := (session.safety.active as Array).size()
	await d.tap(&"use")
	d.check(await d.until(func() -> bool: return (session.safety.active as Array).size() < before, 25.0), "the eyewash ends the danger")

	# The fume hood.
	await d.walk_to(3.0, 2.0)
	await d.walk_to(-2.6, 2.0)
	await d.walk_to(-2.7, -1.6)
	await d.aim_at(Vector3(-3.65, 2.15, -1.62))
	await d.tap(&"use")
	d.check(not lab.stock.sash_open, "the sash is closed")
	await d.picture("sash")
	await d.tap(&"use")
	await d.tap(&"switch")
	d.check(lab.prompt.message() == "The air is clear.", "the fans answer: %s" % lab.prompt.message())
	var dish := await d.bring("apparatus", "beaker_100", Vector3(-3.95, 0.9, -1.42))
	await d.wait(0.3)
	d.check(dish.state.in_fume_hood, "a beaker stands in the fume hood")
	print("  Safety Score ", session.safety.score)

	# A new Session clears the lab, also with something in the hand.
	hand.take("reagent", "nacl")
	d.check(lab.start_session({"seed": 3, "guided": "", "ambient_C": 25.0, "pressure_kPa": 101.325}).ok, "a second Session starts")
	await d.wait(0.5)
	d.check(session.items.size() == 4 and session.bottles.is_empty() and hand.held == null, "only the fixed Apparatus is left: %d" % session.items.size())
	d.check(session.safety.score == 100.0, "the Safety Score starts again")

	# Calibrate a pH meter in the buffer, and stir with the rod.
	await d.walk_to(1.9, 1.8)
	await d.walk_to(0.35, 1.25)
	var cup := await d.bring("apparatus", "beaker_100", Vector3(0.3, 0.9, 0.5))
	hand.take("reagent", "buffer_7")
	await d.look(cup)
	await d.pour_until(func() -> bool: return cup.liquid_mL() > 60.0, 60.0)
	hand.put_back()
	hand.take("apparatus", "stirring_rod")
	await d.look(cup)
	d.send(&"stir", true)
	await d.wait(0.5)
	d.check(hand._stirred == cup, "the rod stirs")
	d.send(&"stir", false)
	hand.put_back()
	var meter := await d.bring("apparatus", "ph_meter", Vector3(0.6, 0.9, 0.5))
	await d.pick_up(meter.electrode)
	await d.put_into(cup)
	session.simulation.set_time_scale(10)
	await d.wait(12.0)
	session.simulation.set_time_scale(1)
	await d.look(meter, 0.03)
	await d.tap(&"switch")
	d.check(lab.prompt.message().begins_with("Calibrated with 1"), "calibration: %s" % lab.prompt.message())
	await d.finish()
