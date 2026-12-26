class_name FrameSaver
extends Node
## Draws fewer pictures while nothing on screen moves or the window is in the background.

const QUIET_S := 1.5
const QUIET_FPS := 15
const BACKGROUND_FPS := 8

var enabled := true
var player: LabPlayer
var hand: LabHand
var close_up: CloseUp
var session: LabSession
var quiet := false

var _still := 0.0
var _focused := true


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_OUT or what == NOTIFICATION_WM_WINDOW_FOCUS_OUT:
		_focused = false
		_apply()
	elif what == NOTIFICATION_APPLICATION_FOCUS_IN or what == NOTIFICATION_WM_WINDOW_FOCUS_IN:
		_focused = true
		wake()


## Any input brings back the full frame rate at once.
func _input(_event: InputEvent) -> void:
	wake()


func wake() -> void:
	_still = 0.0
	if quiet or Engine.max_fps != 0:
		quiet = false
		_apply()


func _process(delta: float) -> void:
	if session.changed or player.moving or close_up.moving or hand.is_busy() or _is_animated():
		session.changed = false
		wake()
		return
	_still += delta
	if _still > QUIET_S and not quiet:
		quiet = true
		_apply()


func _is_animated() -> bool:
	for id: int in session.items:
		if session.items[id].view.is_animating():
			return true
	return false


func _apply() -> void:
	if not enabled:
		Engine.max_fps = 0
	elif not _focused:
		Engine.max_fps = BACKGROUND_FPS
	else:
		Engine.max_fps = QUIET_FPS if quiet else 0
