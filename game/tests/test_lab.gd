extends SceneTree
## Loads the real data through LabSimulation, starts a Session and does a short titration.
## Run: tools/godot.sh --headless --path game -s res://tests/test_lab.gd

const FOLDER := "res://data"

var failures: int = 0


func check(right: bool, what: String) -> void:
	if not right:
		failures += 1
		printerr("FAILED: ", what)


func read_data(folder: String, prefix: String, files: Dictionary) -> void:
	for file: String in DirAccess.get_files_at(folder):
		if file.ends_with(".json"):
			files[prefix + file] = FileAccess.get_file_as_string(folder.path_join(file))
	for inner: String in DirAccess.get_directories_at(folder):
		read_data(folder.path_join(inner), prefix + inner + "/", files)


func done(result: Dictionary) -> Dictionary:
	check(result.get("ok", false), str(result.get("message", "no answer")))
	return result


func wait(lab: LabSimulation, seconds: float) -> void:
	for i: int in roundi(seconds * 60.0):
		lab.advance(1.0 / 60.0)


func _initialize() -> void:
	var lab := LabSimulation.new()
	check(not lab.start_session({}).ok, "a Session needs data")
	check(lab.load_data({"sources.json": "{"}) != "", "broken data is reported")
	var files: Dictionary = {}
	read_data(FOLDER, "", files)
	var started: int = Time.get_ticks_msec()
	var problem: String = lab.load_data(files)
	print("data loaded in ", Time.get_ticks_msec() - started, " ms")
	check(problem == "", problem)
	check(lab.elements().size() == 118, "118 Elements")
	check(lab.elements()[25].symbol == "Fe", "the Element 26 is iron")
	check(lab.reagents()[0] is Dictionary and lab.reagents()[0].color is Color, "Reagents")
	check(lab.apparatus().size() > 30, "Apparatus")
	done(lab.start_session({"seed": 7, "guided": "", "ambient_C": 25.0, "pressure_kPa": 101.325}))

	# 0.5105 g of KHP (204.22 g/mol) is 2.500 mmol: 25 mL of NaOH within its 5 %.
	var flask: int = lab.place("flask_250")
	var burette: int = lab.place("burette_50")
	var thermometer: int = lab.place("thermometer")
	check(flask > 0 and burette > flask and thermometer > burette, "ids")
	done(lab.set_position(flask, Vector3(0.1, 0.9, 0.2), false))
	done(lab.add_reagent(flask, "khp", 0.5105))
	var added: Dictionary = done(lab.add_reagent(flask, "water", 50.0))
	check(absf(added.added - 50.0) < 1e-6, "50 mL added")
	done(lab.add_reagent(flask, "phenolphthalein", 0.1))
	done(lab.add_reagent(burette, "naoh_0_1m", 53.0))
	done(lab.insert_probe(thermometer, flask))
	done(lab.stir(flask, 0.6))
	done(lab.set_time_scale(60))
	check(lab.time_scale() == 60, "time scale")
	wait(lab, 15.0)
	done(lab.set_time_scale(1))
	check(absf(lab.clock() - 900.0) < 0.2, "clock")
	var full: float = lab.state(burette).volume_mL
	done(lab.set_flow(burette, flask, 0.4))
	wait(lab, 50.0)
	done(lab.set_flow(burette, 0, 0.0))
	lab.take_events()
	var before: int = lab.revision(flask)
	var pink: bool = false
	for i: int in 150:
		done(lab.release_drop(burette, flask))
		wait(lab, 1.0)
		var liquid: Dictionary = lab.state(flask).liquids[0]
		if liquid.color.a > 0.02:
			pink = true
			break
	var used: float = full - lab.state(burette).volume_mL
	for i: int in 5: # the first pink is too faint for an event
		done(lab.release_drop(burette, flask))
		wait(lab, 1.0)
	print("end point after %.2f mL" % used)
	check(pink, "the indicator turns")
	check(used > 23.6 and used < 26.6, "the end point is within the spread of the label")
	check(lab.revision(flask) > before, "revision")
	check(lab.state(flask).revision == lab.revision(flask), "revision in state")
	var changed: bool = false
	for event: Dictionary in lab.take_events():
		changed = changed or (event.type == "color_changed" and event.apparatus == flask)
	check(changed, "color_changed")
	var reading: Dictionary = done(lab.read(thermometer))
	check(reading.unit == "°C" and reading.text.is_valid_float(), "thermometer")

	var refused: Dictionary = lab.pour(flask, 99, 5.0)
	check(not refused.ok and refused.message != "", "an unknown id is refused")
	check(lab.state(99).is_empty(), "no state for an unknown id")
	done(lab.record_reading("burette", used, "mL"))
	done(lab.write_note("Rosa → Endpunkt, 25 °C"))
	var log_lines: PackedStringArray = lab.experiment_log().strip_edges().split("\n")
	for line: String in log_lines:
		check(JSON.parse_string(line) is Dictionary, "log line: " + line)
	check(JSON.parse_string(log_lines[-1]).text == "Rosa → Endpunkt, 25 °C", "text survives")
	print("test_lab: ", "passed" if failures == 0 else "%d failures" % failures)
	quit(0 if failures == 0 else 1)
