extends SceneTree
## Playtest of the Sandbox and its Hazards, from the menu, with keys and mouse only.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/playtest_sandbox.gd -- --shots=/abs/folder

const Student := preload("res://tests/playtest_student.gd")
const BENCH := Vector3(0.35, 0.9, 0.5)
var d: Student
var lab: LabGame
var session: LabSession


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	d = Student.new(self)
	await d.begin(ProjectSettings.globalize_path("user://reports_playtest"))
	if await d.go(""):
		lab = d.lab
		session = lab.session
		if OS.get_cmdline_user_args().has("--fast"):
			await _fast_from_glass()
			await d.end()
			return
		if not OS.get_cmdline_user_args().has("--gas"):
			await _splash_of_water()
			if not session.running:
				await d.end()
				return
		await d.walk_to(1.9, 1.8)
		await d.dress()
		await _to_bench()
		if not OS.get_cmdline_user_args().has("--gas"):
			await _glass()
			await _fire()
		if not OS.get_cmdline_user_args().has("--bare"):
			await _gas()
		await _severe()
	await d.end()


func _to_bench() -> void:
	await d.walk_to(1.9, 1.9)
	await d.walk_to(0.35, 1.9)
	await d.walk_to(0.35, 1.25)


func _active() -> Array:
	return session.safety.get("active", [])


func _tell(note: String) -> void:
	print("  -- %s: score %s, running %s, clock %.1f, active %s" % [note, session.safety.score, session.running, session.simulation.clock(),
			_active().map(func(h: Dictionary) -> String: return "%s/%s: %s" % [h.kind, h.severity, h.text])])
	var words: Array[String] = []
	for one: Node in d.app.hud.banner.find_children("*", "Label", true, false):
		if (one as Label).is_visible_in_tree() and (one as Label).text != "":
			words.append((one as Label).text)
	if d.app.hud.banner.visible:
		print("     banner: ", " | ".join(words))


func _pour_fast(bottle: String, kind: String, into: LabItem, pull: float) -> bool:
	await d.fetch(bottle, kind)
	await d.look(into, 0.04)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, pull))
	var hit := await d.until(func() -> bool: return not _active().is_empty() or not session.running, 6.0)
	d.send(&"use", false)
	await d.wait(0.2)
	return hit


## Water poured far too fast, no goggles, then the eyewash on foot.
func _splash_of_water() -> void:
	await _to_bench()
	await d.picture("sandbox_start")
	var beaker := await d.fetch("250 ml beaker", "beaker_250")
	await d.set_down(BENCH)
	print("  water splashes: ", await _pour_fast("deionized", "water", beaker, 400.0))
	_tell("water")
	await d.picture("water_overflow")
	await d.put_away()
	var second := await d.fetch("250 ml beaker", "beaker_250")
	await d.set_down(BENCH + Vector3(-0.3, 0.0, 0.0))
	print("  acetic acid splashes: ", await _pour_fast("acetic", "acetic_1m", second, 400.0))
	_tell("splash")
	if not session.running:
		await d.wait(2.0)
		await d.snap("splash_end")
	await d.picture("splash")
	await d.put_away()
	await d.walk_to(1.9, 1.8)
	await d.walk_to(3.4, 2.3)
	await d.aim_at(Vector3(4.2, 0.95, 2.65))
	d.offers("eyewash")
	await d.tap(&"use")
	await d.wait(1.0)
	await d.picture("eyewash")
	await d.wait(16.0)
	_tell("after the eyewash")
	await d.picture("after_eyewash")


func _glass() -> void:
	await d.fetch("100 ml beaker", "beaker_100")
	await d.walk_to(0.35, 2.0)
	await d.aim_at(Vector3(0.35, 0.6, 1.6))
	await d.tap(&"let_go")
	await d.wait(1.0)
	_tell("glass dropped")
	await d.picture("broken")
	await d.aim_at(Vector3(0.35, 0.0, 1.55))
	await d.picture("broken_floor")
	var pieces: LabItem = null
	for id: int in session.items:
		if session.items[id].broken:
			pieces = session.items[id]
	if pieces == null:
		print("  nothing broke")
		return
	await d.look(pieces, 0.01)
	d.offers("pieces")
	await d.picture("pieces_under_the_crosshair")
	await d.tap(&"switch")
	await d.wait(12.0)
	_tell("swept up")
	await d.picture("swept")
	await _to_bench()


func _fire() -> void:
	var dish := await d.fetch("100 ml beaker", "beaker_100")
	await d.set_down(BENCH + Vector3(0.3, 0.0, 0.0))
	await d.fetch("ethanol", "ethanol")
	await d.fill_to(dish, 10.0)
	await d.put_away()
	var burner := await d.fetch("bunsen", "bunsen_burner")
	d.offers("burner in the hand")
	await d.tap(&"switch")
	await d.wait(0.3)
	await d.look(dish)
	d.offers("lit burner at the ethanol")
	await d.tap(&"use")
	await d.wait(1.0)
	_tell("fire")
	await d.picture("fire")
	var began := session.simulation.clock()
	await d.set_down(BENCH + Vector3(-0.4, 0.0, 0.0))
	await d.look(burner, 0.05)
	d.offers("burner on the bench")
	await d.tap(&"switch")
	await d.walk_to(1.9, 1.8)
	await d.walk_to(3.4, 2.6)
	await d.aim_at((lab.stock.get_node("Spot_extinguisher_") as Node3D).global_position)
	d.offers("extinguisher")
	await d.tap(&"use")
	await d.walk_to(1.9, 1.9)
	await _to_bench()
	print("  back with the extinguisher after %.1f s" % (session.simulation.clock() - began))
	if not session.running:
		await d.snap("fire_too_late")
		return
	await d.look(dish)
	d.offers("extinguisher at the fire")
	await d.picture("fire_before")
	await d.tap(&"use")
	await d.wait(1.0)
	await d.picture("spraying")
	await d.wait(7.0)
	_tell("after spraying")
	await d.picture("fire_out")
	await d.walk_to(1.9, 1.8)
	await d.walk_to(3.4, 2.6)
	await d.aim_at((lab.stock.get_node("Spot_extinguisher_") as Node3D).global_position)
	d.offers("back at the extinguisher's place")
	await d.tap(&"switch")
	await d.walk_to(1.9, 1.9)
	await _to_bench()


## Concentrated hydrochloric acid in the open at 60 times the speed.
func _gas() -> void:
	var beaker := await d.fetch("600 ml beaker", "beaker_600")
	await d.set_down(BENCH + Vector3(0.0, 0.0, 0.2))
	await d.key(KEY_B)
	await d.write("ammonia")
	var catalog := d.app.front() as CatalogScreen
	await d.click(catalog.rows["reagent:nh3_conc"])
	await d.snap("catalog_ammonia")
	await d.click(catalog.take_button)
	print("  in the hand: ", lab.hand.held)
	await d.look(beaker)
	await d.pour_until(func() -> bool: return beaker.liquid_mL() > 30.0 or not _active().is_empty(), 40.0)
	await d.put_away()
	await d.speed(60)
	var hit := await d.until(func() -> bool: return not _active().is_empty() or not session.running, 60.0)
	print("  toxic gas: %s, speed now %d" % [hit, session.simulation.time_scale()])
	_tell("toxic gas")
	await d.picture("toxic")
	if not session.running:
		await d.snap("toxic_end")
		return
	await d.key(KEY_T)
	_tell("T pressed while the Hazard is active, speed %d" % session.simulation.time_scale())
	if session.simulation.time_scale() != 1:
		await d.speed(1)
	# Beaker into the fume hood, then the fans.
	await d.pick_up(beaker)
	await d.walk_to(0.35, 1.9)
	await d.walk_to(-2.6, 2.0)
	await d.walk_to(-2.7, -1.6)
	await d.aim_at(Vector3(-3.95, 0.9, -1.42))
	await d.tap(&"use")
	print("  in the hood: ", lab.hand.held == null, " ", lab.prompt.message())
	await d.aim_at(Vector3(-3.65, 2.15, -1.62))
	d.offers("hood")
	await d.picture("hood")
	await d.tap(&"switch")
	await d.wait(8.0)
	_tell("fans on")
	await d.picture("fans")
	await d.wait(30.0)
	_tell("30 s later")
	await d.walk_to(-2.6, 2.0)


## Goggles back on the hook, 6 M acid poured carelessly.
func _severe() -> void:
	await d.walk_to(0.0, 2.0)
	await d.walk_to(1.75, 2.6)
	await d.aim_at((lab.stock.get_node("Spot_hook_goggles") as LabSpot).global_position)
	d.offers("goggles hook")
	await d.tap(&"use")
	if OS.get_cmdline_user_args().has("--bare"):
		for hook: String in ["gloves", "lab_coat"]:
			await d.aim_at((lab.stock.get_node("Spot_hook_" + hook) as LabSpot).global_position)
			await d.tap(&"use")
	await _to_bench()
	var flask := await d.fetch("250 ml erl", "flask_250")
	await d.set_down(BENCH + Vector3(-0.2, 0.0, 0.2))
	await _pour_fast("hydrochloric acid, 6", "hcl_6m", flask, 400.0)
	_tell("6 M acid")
	await d.wait(3.0)
	print("  front ", d.app.front())
	await d.snap("incident")
	if d.check(d.app.front() is IncidentScreen, "the Incident Report opens"):
		await d.click(d.button("Report"))
		await d.snap("incident_report")
		await d.key(KEY_ESCAPE)
		await d.click((d.app.front() as IncidentScreen).again)
		await d.wait(1.0)
		print("  new start: items %d, score %s, clock %.1f, speed %d, held %s, ppe %s" % [session.items.size(), session.safety.score,
				session.simulation.clock(), session.simulation.time_scale(), lab.hand.held, session.safety.ppe])
		await d.picture("new_start")


## The same careless pour, now from a beaker and not from a bottle, without goggles.
func _fast_from_glass() -> void:
	await _to_bench()
	var target := await d.fetch("600 ml beaker", "beaker_600")
	await d.set_down(BENCH)
	print("  1 M acid from the bottle, as fast as it goes, splashes: ", await _pour_fast("hydrochloric acid, 1 m", "hcl_1m", target, 400.0))
	print("  in the beaker now: %.0f mL" % target.liquid_mL())
	_tell("from the bottle")
	if not session.running:
		return
	await d.put_away()
	var source := await d.fetch("250 ml beaker", "beaker_250")
	await d.set_down(BENCH + Vector3(-0.3, 0.0, 0.0))
	await d.fetch("hydrochloric acid, 1 m", "hcl_1m")
	await d.fill_to(source, 200.0)
	await d.put_away()
	var empty := await d.fetch("600 ml beaker", "beaker_600")
	await d.set_down(BENCH + Vector3(-0.6, 0.0, 0.0))
	await d.pick_up(source)
	await d.look(empty, 0.04)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 400.0))
	var hit := await d.until(func() -> bool: return not session.running or not _active().is_empty(), 5.0)
	d.send(&"use", false)
	await d.wait(3.0)
	print("  1 M acid from a beaker splashes: ", hit)
	_tell("from a beaker")
	await d.snap("fast_from_beaker")
