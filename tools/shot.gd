extends SceneTree
## Loads one scene, waits, saves a picture and quits. Run through tools/shot.sh.

var options := {"from": "", "at": "0,1,0", "fov": "60", "wait": "0.5"}


func _initialize() -> void:
	for argument in OS.get_cmdline_user_args():
		var parts := argument.trim_prefix("--").split("=", true, 1)
		if parts.size() == 2:
			options[parts[0]] = parts[1]
	var packed := load(options.scene) as PackedScene
	if packed == null:
		push_error("Could not load %s" % options.scene)
		quit(1)
		return
	root.add_child(packed.instantiate())
	_take.call_deferred()


func _take() -> void:
	if options.from != "":
		var camera := Camera3D.new()
		root.add_child(camera)
		camera.fov = float(options.fov)
		camera.look_at_from_position(_vector(options.from), _vector(options.at))
		camera.make_current()
	await create_timer(float(options.wait)).timeout
	await RenderingServer.frame_post_draw
	var error := root.get_texture().get_image().save_png(options.out)
	quit(0 if error == OK else 1)


func _vector(text: String) -> Vector3:
	var n := text.split_floats(",")
	return Vector3(n[0], n[1], n[2])
