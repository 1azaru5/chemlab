extends SceneTree
## Plays the general handling with keys and mouse: walking against a bench, pouring between beakers,
## a stand-off with a burner and a fire, a pH meter, letting glass fall and sweeping it up.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/play_beakers.gd [-- --shots=/abs/folder]

func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	var d := LabDriver.new(self)
	await d.open()
	var lab := d.lab
	var session := lab.session
	var sim := session.simulation
	for item: String in ["goggles", "gloves", "lab_coat"]:
		session.wear(item, true)

	# The student cannot walk through the island, can crouch, lean and stand up again.
	await d.walk_to(0.0, 1.9)
	await d.aim_at(Vector3(0.3, 1.62, -3.0))
	d.send(&"move_forward", true)
	await d.wait(2.5)
	d.check(lab.player.global_position.z > 0.9, "the island stops the student at %s" % lab.player.global_position)
	d.send(&"move_forward", false)
	d.send(&"crouch", true)
	await d.wait(1.0)
	d.check(absf(lab.player.camera.global_position.y - 1.02) < 0.03, "crouched")
	d.send(&"crouch", false)
	await d.wait(1.0)
	var upright := lab.player.camera.global_position
	d.check(absf(upright.y - 1.62) < 0.03, "standing")
	d.send(&"lean", true)
	await d.wait(1.0)
	d.check(upright.distance_to(lab.player.camera.global_position) > 0.3, "leaning over the bench")
	d.send(&"lean", false)
	await d.wait(1.0)

	# Two beakers.
	await d.walk_to(0.35, 1.25)
	var a := await d.bring("apparatus", "beaker_250", Vector3(0.15, 0.9, 0.5))
	var b := await d.bring("apparatus", "beaker_250", Vector3(0.45, 0.9, 0.5))
	d.check(absf(a.global_position.distance_to(b.global_position)) > a.radius + b.radius, "they stand side by side")
	lab.hand.take("reagent", "cuso4_0_1m")
	await d.look(a)
	await d.pour_until(func() -> bool: return a.liquid_mL() > 150.0, 120.0)
	lab.hand.put_back()
	await d.pick_up(a)
	await d.look(b)
	var whole := a.liquid_mL()
	d.send(&"use", true)
	await d.wait(0.3)
	d.mouse(Vector2(0.0, 40.0))
	await d.wait(1.0)
	var slow := b.liquid_mL()
	await d.picture("pour")
	d.mouse(Vector2(0.0, 80.0))
	await d.wait(1.0)
	d.check(b.liquid_mL() - slow > slow, "pulling the mouse down pours faster: %.1f then %.1f mL" % [slow, b.liquid_mL() - slow])
	d.send(&"use", false)
	await d.wait(0.6)
	var rest := b.liquid_mL()
	d.check(absf(a.liquid_mL() + rest - whole) < 0.01, "nothing is lost: %.2f + %.2f = %.2f mL" % [a.liquid_mL(), rest, whole])
	await d.wait(0.5)
	d.check(b.liquid_mL() == rest, "letting go stops the pour")
	await d.pour_until(func() -> bool: return b.liquid_mL() > 90.0, 60.0)
	await d.set_down(Vector3(0.15, 0.9, 0.5))
	await d.look(b)
	await d.tap(&"close_up")
	await d.wait(0.6)
	await d.picture("beaker_close")
	await d.tap(&"close_up")
	await d.wait(0.6)

	# A pH meter: electrode into the beaker, reading, back to the meter.
	var meter := await d.bring("apparatus", "ph_meter", Vector3(0.8, 0.9, 0.5))
	await d.pick_up(meter.electrode)
	await d.put_into(b)
	await d.wait(1.0)
	d.check(sim.read(meter.id).text != "----", "the pH meter reads %s" % sim.read(meter.id).text)
	await d.picture("ph")
	await d.pick_up(meter.electrode, 0.14)
	await d.look(meter, 0.03)
	await d.tap(&"use")
	d.check(meter.electrode.host == null and lab.hand.held == null, "the electrode is back")
	await d.pick_up(meter, 0.03)
	lab.hand.put_back()

	# A burner under a tripod heats a beaker of water.
	var tripod := await d.bring("apparatus", "tripod", Vector3(0.75, 0.9, 0.5))
	lab.hand.take("apparatus", "bunsen_burner")
	var burner := lab.hand.held
	await d.put_into(tripod, 0.205)
	d.check(burner.slot == "base", "the burner stands under the tripod")
	await d.pick_up(b)
	await d.put_into(tripod, 0.205)
	d.check(b.slot == "support", "the beaker stands on the tripod")
	await d.look(burner, 0.08)
	await d.tap(&"switch")
	d.check(burner.is_on(), "the burner is lit")
	var cold: float = b.state.temperature_C
	await d.wait(12.0)
	await d.picture("burner")
	d.check(b.state.temperature_C > cold + 1.0, "it warms up: %.1f to %.1f °C" % [cold, b.state.temperature_C])
	await d.tap(&"switch")
	d.check(not burner.is_on(), "the burner is off")

	# Burning ethanol is put out with the extinguisher.
	lab.hand.take("apparatus", "beaker_100")
	var dish := lab.hand.held
	await d.set_down(Vector3(-0.25, 0.9, 0.5))
	lab.hand.take("reagent", "ethanol")
	await d.look(dish, 0.05)
	await d.pour_until(func() -> bool: return dish.liquid_mL() > 20.0, 60.0)
	lab.hand.put_back()
	await d.pick_up(b)
	await d.set_down(Vector3(0.45, 0.9, 0.5))
	await d.pick_up(burner, 0.08)
	await d.tap(&"switch")
	await d.look(dish, 0.05)
	await d.tap(&"use")
	await d.wait(0.5)
	d.check(dish.state.burning > 0.0, "the ethanol burns")
	await d.tap(&"switch")
	d.check(not burner.view.is_animating(), "its flame is gone at once")
	await d.set_down(Vector3(0.75, 0.9, 0.35))
	await d.picture("fire")
	var spot := lab.stock.get_node("Spot_extinguisher_") as LabSpot
	await d.walk_to(1.8, 1.8)
	await d.walk_to(3.4, 2.6)
	await d.aim_at(spot.global_position)
	await d.tap(&"use")
	d.check(lab.hand.held != null and lab.hand.held.kind == "fire_extinguisher", "the extinguisher is in the hand")
	await d.walk_to(1.8, 1.8)
	await d.walk_to(0.0, 1.5)
	await d.aim_at(dish.global_position + Vector3(0.0, 0.05, 0.0))
	await d.tap(&"use")
	await d.wait(0.3)
	await d.picture("extinguisher")
	await d.wait(6.0)
	d.check(session.running and dish.state.burning == 0.0, "the fire is out")
	await d.tap(&"let_go")
	d.check(lab.hand.held == null, "the extinguisher is back on the wall")

	# Letting go of glass over the floor breaks it. The pieces are swept up.
	await d.walk_to(0.6, 1.8)
	lab.hand.take("apparatus", "flask_125")
	var flask := lab.hand.held
	await d.aim_at(Vector3(0.6, 0.0, 2.6))
	await d.wait(0.5)
	await d.tap(&"let_go")
	await d.wait(0.5)
	d.check(flask.broken, "it broke")
	await d.aim_at(flask.global_position + Vector3(0.0, 0.015, 0.0))
	await d.picture("broken")
	d.check(lab.hand.target == flask, "the pieces are in view")
	await d.tap(&"switch")
	var id := flask.id
	d.check(await d.until(func() -> bool: return not session.items.has(id), 15.0), "the pieces are gone")

	# Swinging something into standing glass knocks it over, and a tall cylinder breaks.
	await d.walk_to(0.3, 1.25)
	var cylinder := await d.bring("apparatus", "cylinder_100", Vector3(0.3, 0.9, 0.69))
	lab.hand.take("apparatus", "wash_bottle")
	d.send(&"lean", true)
	await d.wait(0.6)
	await d.aim_at(Vector3(-0.6, 0.95, 0.9))
	await d.wait(0.5)
	for i: int in 8:
		d.mouse(Vector2(110.0, 0.0))
		await physics_frame
	await d.wait(0.6)
	d.send(&"lean", false)
	d.check(cylinder.broken, "the cylinder is knocked over and breaks")
	await d.tap(&"put_away")
	if lab.hand.held != null:
		lab.hand.put_back()
	session.clean_up(cylinder.id)
	await d.wait(12.0)

	# The window in the background and a quiet lab draw fewer pictures.
	var saver := lab.frame_saver
	d.check(await d.until(func() -> bool: return saver.quiet, 60.0), "quiet after a while")
	d.check(Engine.max_fps == FrameSaver.QUIET_FPS, "fewer frames when nothing moves")
	d.mouse(Vector2(5.0, 0.0))
	await process_frame
	await process_frame
	d.check(Engine.max_fps == 0, "full speed as soon as the mouse moves")
	saver.notification(Node.NOTIFICATION_APPLICATION_FOCUS_OUT)
	d.check(Engine.max_fps == FrameSaver.BACKGROUND_FPS, "fewer frames in the background")
	saver.notification(Node.NOTIFICATION_APPLICATION_FOCUS_IN)
	d.check(Engine.max_fps == 0, "full speed in the foreground")
	print("  Safety Score ", session.safety.score)
	await d.finish()
