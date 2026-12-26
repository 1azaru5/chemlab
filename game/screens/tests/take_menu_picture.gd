extends SceneTree
## Makes the picture behind the menu: a titration on the bench of our own lab, as the game draws it.
## Run it again when the room or the Apparatus change:
## tools/godot.sh --path game --fixed-fps 60 -s res://screens/tests/take_menu_picture.gd [-- --out=/abs/file.webp]

const SIZE := Vector2i(1920, 1080)
const BENCH := 0.9
const EYE := Vector3(0.50, 1.24, 1.06)
const LOOK_AT := Vector3(0.44, 1.085, 0.0)
const FIELD_OF_VIEW := 52.0

var d: LabDriver


func _initialize() -> void:
	_take.call_deferred()


func _put(kind: String, x: float, z: float, turn: float = 0.0) -> LabItem:
	var item := d.lab.session.add_apparatus(kind)
	d.check(d.lab.session.put_down(item, Transform3D(Basis(Vector3.UP, turn), Vector3(x, BENCH, z))).ok, "%s stands" % kind)
	return item


func _bottle(reagent: String, x: float, z: float, turn: float = 0.0) -> void:
	var item := d.lab.session.add_bottle(reagent)
	d.check(d.lab.session.put_down(item, Transform3D(Basis(Vector3.UP, turn), Vector3(x, BENCH, z))).ok, "%s stands" % reagent)


func _take() -> void:
	var out := ProjectSettings.globalize_path("res://screens/pictures/bench.webp")
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--out="):
			out = argument.trim_prefix("--out=")
	d = LabDriver.new(self)
	root.size = SIZE
	root.msaa_3d = Viewport.MSAA_4X
	await d.open()
	var session := d.lab.session
	var stand := _put("burette_stand", 0.36, 0.28)
	var burette := session.add_apparatus("burette_50")
	d.check(session.attach(burette, stand, "burette").ok, "the burette hangs in the stand")
	var flask := session.add_apparatus("flask_250")
	d.check(session.attach(flask, stand, "flask").ok, "the flask stands under it")
	var beaker := _put("beaker_250", 0.57, 0.34)
	var cylinder := _put("cylinder_100", 0.76, 0.30)
	_bottle("naoh_0_1m", 0.10, 0.20, 0.2)
	_bottle("phenolphthalein", 0.02, 0.36, 0.3)
	_bottle("cuso4_5h2o", 1.04, 0.18, -0.3)
	var lab := session.simulation
	lab.add_reagent(burette.id, "naoh_0_1m", 38.0)
	lab.add_reagent(flask.id, "water", 150.0)
	lab.add_reagent(flask.id, "naoh_0_1m", 12.0)
	lab.add_reagent(flask.id, "phenolphthalein", 1.0)
	lab.add_reagent(beaker.id, "water", 60.0)
	lab.add_reagent(beaker.id, "cuso4_0_1m", 110.0)
	lab.add_reagent(cylinder.id, "water", 62.0)
	lab.stir(flask.id, 0.6)
	await d.wait(3.0)
	lab.stir(flask.id, 0.0)
	await d.wait(2.0)
	for layer: Node in d.lab.find_children("*", "CanvasLayer", true, false):
		(layer as CanvasLayer).visible = false
	var camera := Camera3D.new()
	camera.fov = FIELD_OF_VIEW
	root.add_child(camera)
	camera.look_at_from_position(EYE, LOOK_AT)
	camera.make_current()
	await d.wait(0.5)
	await RenderingServer.frame_post_draw
	var picture := root.get_texture().get_image()
	DirAccess.make_dir_recursive_absolute(out.get_base_dir())
	picture.save_webp(out, true, 0.88)
	print("saved ", out, " ", picture.get_size())
	await d.finish()
