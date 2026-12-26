extends SceneTree
## What the second playtest found, as short checks of the hand and the drawing.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/play_polish.gd [-- --shots=/abs/folder]


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	var d := LabDriver.new(self)
	await d.open()
	var lab := d.lab
	var hand := lab.hand
	var session := lab.session
	await d.walk_to(0.0, 1.9)
	await d.walk_to(0.2, 1.3)

	# A burner goes under the tripod by pointing at the bench between its legs.
	var tripod := await d.bring("apparatus", "tripod", Vector3(0.45, 0.9, 0.45))
	hand.take("apparatus", "bunsen_burner")
	var burner := hand.held
	await d.aim_at(tripod.global_position + Vector3(0.0, 0.0, 0.02))
	await d.wait(0.3)
	d.check(hand.options.get(&"use", {}).get("text", "") == "Put it under the tripod", "the bench under the tripod takes a burner")
	await d.tap(&"use")
	d.check(burner.host == tripod and burner.slot == "base", "the burner stands under the tripod")

	# With a pipette at the electrode in a beaker, E draws up.
	var beaker := await d.bring("apparatus", "beaker_250", Vector3(0.1, 0.9, 0.45))
	session.simulation.add_reagent(beaker.id, "water", 120.0)
	session.refresh(beaker)
	var meter := await d.bring("apparatus", "ph_meter", Vector3(-0.55, 0.9, 0.45))
	await d.look(meter, 0.05)
	d.check(hand.prompt().begins_with("pH meter"), "pH keeps its small p: %s" % hand.prompt().get_slice("\n", 0))
	session.detach(meter.electrode)
	session.attach(meter.electrode, beaker, "probe")
	hand.take("apparatus", "pipette_25")
	await d.look(meter.electrode, 0.12)
	d.check(hand.options.get(&"switch", {}).get("text", "") == "Hold to draw up", "E draws up at the electrode: %s" % hand.options.get(&"switch", {}).get("text", ""))
	hand.put_back()

	# Holding the button and letting go at the wanted mass on the display is not far off.
	var balance: LabItem = null
	for id: int in session.items:
		if session.items[id].shape == "balance":
			balance = session.items[id]
			break
	for one: Array in [["mg_ribbon", 0.036, 0.045], ["khp", 0.5, 0.6]]:
		var boat := session.add_apparatus("weighing_boat")
		session.attach(boat, balance, "pan")
		await d.wait(6.0)
		session.simulation.tare(balance.id)
		await d.wait(1.0)
		# Straight to the hand's own steps, wherever the student stands.
		hand.take("reagent", one[0])
		hand.target = boat
		hand.options.clear()
		hand._offer_pour(boat)
		hand._doing = hand.options[&"use"].duplicate()
		hand._doing["action"] = &"use"
		hand.tilt = LabHand.GENTLE_SOLID
		hand._begin_pour(boat)
		var begun := session.simulation.clock()
		await d.until(func() -> bool: return session.simulation.read(balance.id).value >= one[1], 60.0)
		var took := session.simulation.clock() - begun
		hand._stop()
		await d.wait(5.0)
		var there: float = session.simulation.read(balance.id).value
		d.check(there >= one[1] - 0.002 and there <= one[2], "%s: let go at %.3f g, it is %.3f g after %.0f s" % [one[0], one[1], there, took])
		print("  %s: let go at %.3f g after %.0f s, it settles at %.3f g" % [one[0], one[1], took, there])
		hand.put_back()
		session.detach(boat)
		session.put_away(boat)

	# Close-up on a gas tube whose level is below the rim of the trough.
	var trough := await d.bring("apparatus", "water_trough", Vector3(-0.1, 0.9, 0.62))
	session.simulation.add_reagent(trough.id, "water", 3000.0)
	session.refresh(trough)
	var tube := session.add_apparatus("gas_tube_50")
	session.simulation.add_reagent(tube.id, "water", 8.0)
	session.refresh(tube)
	d.check(session.attach(tube, trough, "trough").ok, "the tube stands in the trough")
	await d.wait(1.0)
	lab.close_up.enter(tube)
	await d.wait(1.5)
	await d.picture("tube_in_trough")
	d.check(not trough.view.visible, "the trough's wall is out of the way")
	lab.close_up.leave()
	await d.wait(0.6)
	d.check(trough.view.visible, "the trough is back")
	await d.finish()
