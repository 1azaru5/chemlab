extends SceneTree
## Not a playtest: works out why the concentration of sulfate is marked down after right work. It
## calls the simulation directly and compares one 25 mL pipetting with the many small steps a hand makes.
## Run: .tools/godot --headless --path game -s res://tests/playtest_diagnose.gd

func _initialize() -> void:
	for steps: Array in [[25.0, 25.0], [0.46667, 0.082833]]:
		for volume: float in [0.0250, 0.0234, 0.0266]:
			_try(steps[0], steps[1], volume)
	quit()


func _try(draw: float, run: float, litres: float) -> void:
	var sim := LabSimulation.new()
	var files := {}
	for folder: String in ["", "experiments/"]:
		for file: String in DirAccess.get_files_at("res://data/" + folder):
			if file.ends_with(".json"):
				files[folder + file] = FileAccess.get_file_as_string("res://data/" + folder + file)
	var problem := sim.load_data(files)
	if problem != "":
		print(problem)
		return
	sim.start_session({"seed": 7, "guided": "gravimetric", "ambient_C": 25.0, "pressure_kPa": 101.325})
	for one: String in ["goggles", "gloves", "lab_coat"]:
		sim.wear(one, true)
	var balance := sim.place("balance")
	var paper := sim.place("filter_paper")
	sim.place_on(paper, balance)
	sim.advance(6.0)
	var empty: float = sim.read(balance).value
	sim.record_reading("paper", empty, "g")
	sim.place_on(paper, 0)
	var sample := sim.place("beaker_100")
	sim.add_reagent(sample, "sulfate_unknown", 40.0)
	var pipette := sim.place("pipette_25")
	var beaker := sim.place("beaker_250")
	var drawn := 0.0
	while drawn < 25.0 - 1e-6:
		var result := sim.draw_up(pipette, sample, minf(draw, 25.0 - drawn))
		if not result.ok:
			print("draw ", result.message)
			break
		drawn += result.drawn_mL
		sim.advance(0.1)
	var out := 0.0
	for i: int in 500:
		var result := sim.dispense(pipette, beaker, run)
		if not result.ok:
			break
		out += result.dispensed_mL
		sim.advance(0.1)
	sim.add_reagent(beaker, "bacl2_0_1m", 30.0)
	sim.stir(beaker, 0.8)
	sim.advance(30.0)
	var funnel := sim.place("filter_funnel")
	var catcher := sim.place("beaker_600")
	sim.fit_filter_paper(paper, funnel)
	sim.set_drain(funnel, catcher)
	for i: int in 30:
		sim.pour(beaker, funnel, 10.0)
		sim.advance(60.0)
	sim.fit_filter_paper(paper, 0)
	sim.place_on(paper, balance)
	sim.advance(8.0)
	var solid: float = sim.read(balance).value - empty
	sim.record_reading("solid", solid + empty, "g")
	sim.submit_answer("solid", solid)
	sim.submit_answer("concentration", solid / 233.38 / litres)
	var grade := sim.finish_guided()
	print("draw %.3f, run %.3f: drawn %.3f, out %.3f mL, solid %.3f g, answered for %.1f mL: mass %.1f of 25, concentration %.1f of 35" % [
			draw, run, drawn, out, solid, litres * 1000.0, grade.parts[0].score, grade.parts[1].score])
