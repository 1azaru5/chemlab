extends SceneTree
## Measures loading, frame, script and GPU time of the whole lab with 12 active Containers and a lit
## burner. Run alone and in real time:
## tools/alone.sh tools/godot.sh --path game -s res://tests/measure_lab.gd [-- --capped]
## Uncapped, the GPU takes so much power that the processor drops to a quarter of its speed now and
## then, and script times jump. --capped draws 60 pictures a second, as the game does.

var _shell: RID
var _clock: Clock


## Takes the time from before the first to after the last _process and _physics_process of the
## game's own nodes. TIME_PROCESS of the engine also counts drawing.
class Clock extends Node:
	var other: Clock
	var frame := 0
	var physics := 0
	var frame_ms: Array[float] = []
	var physics_ms: Array[float] = []

	func _process(_delta: float) -> void:
		frame = Time.get_ticks_usec()
		if other != null:
			frame_ms.append((frame - other.frame) / 1000.0)

	func _physics_process(_delta: float) -> void:
		physics = Time.get_ticks_usec()
		if other != null:
			physics_ms.append((physics - other.physics) / 1000.0)


func _initialize() -> void:
	_measure.call_deferred()


func _measure() -> void:
	var begun := Time.get_ticks_msec()
	var d := LabDriver.new(self)
	await d.open()
	print("loaded and standing in the lab after %.1f s of this script" % ((Time.get_ticks_msec() - begun) / 1000.0))
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	var lab := d.lab
	lab.frame_saver.enabled = false
	if OS.get_cmdline_user_args().has("--capped"):
		lab.frame_saver.process_mode = Node.PROCESS_MODE_DISABLED  # it would lift the limit
		Engine.max_fps = 60
	_shell = root.get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(_shell, true)
	var first := Clock.new()
	first.process_priority = -1000
	first.process_physics_priority = -1000
	root.add_child(first)
	_clock = Clock.new()
	_clock.other = first
	_clock.process_priority = 1000
	_clock.process_physics_priority = 1000
	root.add_child(_clock)
	await _run(d, "looking across the empty lab", func(_t: float) -> void: pass)
	var session := lab.session
	await d.walk_to(0.0, 1.9)
	await d.walk_to(0.2, 1.3)
	for i: int in 12:
		var item := session.add_apparatus(["beaker_250", "flask_250", "beaker_100"][i % 3])
		session.put_down(item, Transform3D(Basis.IDENTITY, Vector3(-0.35 + 0.16 * (i % 6), 0.9, 0.35 + 0.2 * floorf(i / 6.0))))
		session.simulation.add_reagent(item.id, "hcl_1m", 60.0)
		session.simulation.add_reagent(item.id, ["caco3", "zn_granules", "cuso4_5h2o"][i % 3], 3.0)
	var burner := session.add_apparatus("bunsen_burner")
	session.put_down(burner, Transform3D(Basis.IDENTITY, Vector3(0.65, 0.9, 0.5)))
	session.simulation.set_heat(burner.id, true, 0.7)
	await d.aim_at(Vector3(0.1, 0.95, 0.45))
	await _run(d, "12 reacting Containers and a burner", func(t: float) -> void: d.mouse(Vector2(sin(t * 3.0) * 4.0, 0.0)))
	lab.hand.take("apparatus", "beaker_250")
	await _run(d, "the same, looking around with a beaker in the hand", func(t: float) -> void: d.mouse(Vector2(sin(t * 3.0) * 8.0, cos(t * 2.0) * 2.0)))
	lab.hand.put_back()
	_parts(session)
	session.simulation.set_time_scale(60)
	await _run(d, "the same at 60 times the speed", func(_t: float) -> void: pass)
	session.simulation.set_time_scale(1)
	lab.close_up.enter(session.items[session.items.keys()[-7]])
	await _run(d, "close-up through several Containers", func(t: float) -> void: d.mouse(Vector2(sin(t * 2.0) * 4.0, 0.0)))
	print("video memory %.0f MB (textures %.0f MB), process %.0f MB" % [Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED) / 1e6,
			Performance.get_monitor(Performance.RENDER_TEXTURE_MEM_USED) / 1e6, _resident_MB()])
	await d.finish()


## What one step of the simulation and one update of a view cost.
func _parts(session: LabSession) -> void:
	session.set_process(false)
	var steps: Array[float] = []
	var looks: Array[float] = []
	var states: Array[float] = []
	for i: int in 40:
		var begun := Time.get_ticks_usec()
		session.simulation.advance(0.1)
		steps.append((Time.get_ticks_usec() - begun) / 1000.0)
		for id: int in session.items:
			var item := session.items[id]
			if session.simulation.revision(id) != item.revision:
				begun = Time.get_ticks_usec()
				var state := session.simulation.state(id)
				states.append((Time.get_ticks_usec() - begun) / 1000.0)
				begun = Time.get_ticks_usec()
				item.view.apply_state(state)
				looks.append((Time.get_ticks_usec() - begun) / 1000.0)
				session.refresh(item)
	session.set_process(true)
	print("one step of the simulation: ", _times(steps), "; state(): ", _times(states), "; apply_state(): ", _times(looks))


func _run(d: LabDriver, title: String, every: Callable) -> void:
	await d.wait(1.0)
	var frames: Array[float] = []
	_clock.frame_ms.clear()
	_clock.physics_ms.clear()
	var gpu: Array[float] = []
	var begun := Time.get_ticks_usec()
	var last := begun
	var calls := 0.0
	while Time.get_ticks_usec() - begun < 6000000:
		every.call((Time.get_ticks_usec() - begun) / 1e6)
		await process_frame
		var now := Time.get_ticks_usec()
		frames.append((now - last) / 1000.0)
		last = now
		gpu.append(RenderingServer.viewport_get_measured_render_time_gpu(_shell))
		calls = maxf(calls, Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME))
	frames.sort()
	gpu.sort()
	print("%s: %.0f frames per second, frame 99 %% %.1f ms, GPU median %.1f and 99 %% %.1f ms, scripts %s, physics scripts %s, %d draw calls" % [
			title, frames.size() / 6.0, frames[int(frames.size() * 0.99)], gpu[gpu.size() / 2], gpu[int(gpu.size() * 0.99)], _times(_clock.frame_ms), _times(_clock.physics_ms), calls])


func _times(all: Array[float]) -> String:
	all.sort()
	var sum := 0.0
	for one: float in all:
		sum += one
	return "mean %.2f, 99 %% %.2f, worst %.2f ms" % [sum / all.size(), all[int(all.size() * 0.99)], all[-1]]


func _resident_MB() -> float:
	for line: String in _status().split("\n"):
		if line.begins_with("VmRSS"):
			return line.get_slice(":", 1).replace("kB", "").strip_edges().to_float() / 1000.0
	return 0.0


## Files in /proc have no length, so they are read line by line.
func _status() -> String:
	var file := FileAccess.open("/proc/self/status", FileAccess.READ)
	var text := ""
	while file != null and not file.eof_reached():
		text += file.get_line() + "\n"
	return text
