extends SceneTree
## Plays running: Shift, and the forward key tapped twice and held.
## Run: .tools/godot --headless --path game --fixed-fps 60 -s res://tests/play_running.gd

var d: LabDriver


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	d = LabDriver.new(self)
	await d.open()
	var player := d.lab.player

	d.check(absf(await _speed([]) - LabPlayer.WALK) < 0.05, "one press walks")
	d.check(absf(await _speed([0.08, 0.08]) - LabPlayer.HURRY) < 0.05, "two quick presses run")
	d.check(player.running, "still running while the key is held")
	d.send(&"move_forward", false)
	await d.wait(0.5)
	d.check(not player.running, "letting go ends it")
	d.check(absf(await _speed([]) - LabPlayer.WALK) < 0.05, "the next press walks again")
	d.check(absf(await _speed([0.1, 0.5]) - LabPlayer.WALK) < 0.05, "two slow presses walk")
	d.check(absf(await _speed([0.5, 0.1]) - LabPlayer.WALK) < 0.05, "walking, stopping and going on walks")

	# Crouching ends a run, and it does not come back by itself.
	await _speed([0.08, 0.08])
	d.send(&"crouch", true)
	await d.wait(0.3)
	d.check(not player.running, "crouching ends it")
	d.send(&"crouch", false)
	await d.wait(0.4)
	d.check(absf(_now() - LabPlayer.WALK) < 0.05, "after crouching the student walks")

	# A menu ends it too.
	await _speed([0.08, 0.08])
	player.enabled = false
	await d.wait(0.3)
	d.check(not player.running and _now() < 0.01, "a menu stops the student")
	player.enabled = true
	await d.wait(0.3)
	d.check(not player.running, "and running does not come back after it")
	d.send(&"move_forward", false)
	await d.wait(0.5)

	d.send(&"hurry", true)
	d.check(absf(await _speed([]) - LabPlayer.HURRY) < 0.05, "Shift still runs")
	d.send(&"hurry", false)
	d.send(&"move_forward", false)
	await d.finish()


## Puts the student back, presses the forward key and holds it. `before` is how long an earlier
## press lasts and the pause after it. Returns the speed in metres per second.
func _speed(before: Array[float]) -> float:
	d.send(&"move_forward", false)
	await d.wait(0.5)
	d.lab.player.stand_at(d.lab.room.places(&"player_start")[0].global_transform)
	if not before.is_empty():
		d.send(&"move_forward", true)
		await d.wait(before[0])
		d.send(&"move_forward", false)
		await d.wait(before[1])
	d.send(&"move_forward", true)
	await d.wait(0.4)
	return _now()


func _now() -> float:
	return Vector2(d.lab.player.velocity.x, d.lab.player.velocity.z).length()
