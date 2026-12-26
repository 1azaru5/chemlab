class_name LabGame
extends Node3D
## The laboratory and everything the student does in it. Screens find the parts here: `session`,
## `player`, `hand`, `close_up`, `stock`, `sound` and `prompt`.

## The data is loaded and the shaders are drawn once. start_session() may be called now.
signal prepared
signal failed(reason: String)
## What is being loaded now, and how much of the whole is done, 0 to 1.
signal preparing(step: String, share: float)

const MENU := "res://screens/main.tscn"

## Starts a Sandbox Session as soon as everything is loaded. A menu switches this off first.
@export var start_at_once := true

@onready var room: LabRoom = $Room
var session := LabSession.new()
var player := LabPlayer.new()
var hand := LabHand.new()
var close_up := CloseUp.new()
var stock := LabStock.new()
var prompt := LabPrompt.new()
var sound := LabSound.new()
var frame_saver := FrameSaver.new()
var is_prepared := false

var _playing := false
var _told_at := Vector3.INF


func _ready() -> void:
	if start_at_once and get_tree().current_scene == self:
		# Started as the program itself: the menu comes first and opens the lab.
		for part: Node in [session, player, hand, close_up, stock, prompt, sound, frame_saver]:
			part.free()
		get_tree().change_scene_to_file.call_deferred(MENU)
		return
	session.name = "Session"
	session.room = room
	player.name = "Player"
	hand.name = "Hand"
	close_up.name = "CloseUp"
	stock.name = "Stock"
	prompt.name = "Prompt"
	sound.name = "Sound"
	frame_saver.name = "FrameSaver"
	add_child(session)
	add_child(player)
	add_child(close_up)
	add_child(hand)
	add_child(stock)
	add_child(prompt)
	add_child(sound)               # after the Session and the hand, so that it hears of things in the same frame
	close_up.player = player
	player.enabled = false
	player.stand_at(room.places(&"player_start")[0].global_transform)
	player.camera.make_current()
	preparing.emit("Reading the chemistry data", 0.62)
	await _next_picture()
	var problem := session.load_data()
	if problem != "":
		push_error(problem)
		prompt.show_message(problem)
		failed.emit(problem)
		return
	preparing.emit("Filling the shelves", 0.72)
	await _next_picture()
	stock.setup(session, room)
	hand.setup(session, stock, player, close_up)
	sound.setup(session, hand)
	hand.prompt_changed.connect(prompt.show_target)
	hand.message.connect(prompt.show_message)
	session.ended.connect(func() -> void: set_playing(false))
	preparing.emit("Getting glass and liquids ready. The first time takes longer", 0.85)
	await _next_picture()
	await VisualLibrary.warm_up(self)
	frame_saver.session = session
	frame_saver.player = player
	frame_saver.hand = hand
	frame_saver.close_up = close_up
	add_child(frame_saver)
	is_prepared = true
	prepared.emit()
	if start_at_once:
		start_session({"seed": randi(), "guided": "", "ambient_C": 25.0, "pressure_kPa": 101.325})


## Begins a Session with the options of LabSimulation.start_session().
func start_session(options: Dictionary) -> Dictionary:
	close_up.leave()
	if hand.held != null and hand.held.kind == "fire_extinguisher":
		hand.put_back()
	var result := session.start(options)
	if result.get("ok", false):
		player.stand_at(room.places(&"player_start")[0].global_transform)
		_told_at = Vector3.INF
		set_playing(true)
	return result


## Ends the Session without a report, for example to go back to the menu.
func stop() -> void:
	close_up.leave()
	session.stop()
	set_playing(false)
	sound.silence()


## Lets a loading screen draw its next step before a long piece of work.
func _next_picture() -> void:
	await get_tree().process_frame
	await get_tree().process_frame


## Gives mouse and keyboard to the student in the lab, or to a menu or screen.
func set_playing(on: bool) -> void:
	_playing = on
	player.enabled = on
	hand.enabled = on
	if not on:
		hand.release_buttons()
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if on else Input.MOUSE_MODE_VISIBLE


func is_playing() -> bool:
	return _playing


func _unhandled_input(event: InputEvent) -> void:
	if not _playing:
		return
	if event is InputEventMouseMotion:
		var pixels := (event as InputEventMouseMotion).relative
		if not hand.use_motion(pixels):
			if close_up.is_on():
				close_up.look(pixels)
			else:
				player.look(pixels)


func _process(_delta: float) -> void:
	if _playing and session.running and player.global_position.distance_squared_to(_told_at) > 0.01:
		_told_at = player.global_position
		session.simulation.set_student_position(_told_at)
