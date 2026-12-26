class_name LabelAtlas
extends SubViewport
## Every Reagent label, drawn once into one shared picture, so that a shelf of bottles needs one
## material. Redrawn only when a new text appears.

const CELL := Vector2i(340, 240)
const COLUMNS := 6
const ROWS := 9
## A label reaches far round the bottle. The text stays on the part seen from the front.
const TEXT_WIDTH := 196.0

static var _shared: LabelAtlas

var _texts: Array[String] = []
var _page: Control
var _looks: ShaderMaterial


## The one atlas, made on first use below the root of the scene tree.
static func shared(tree: SceneTree) -> LabelAtlas:
	if not is_instance_valid(_shared):
		_shared = LabelAtlas.new()
		tree.root.add_child.call_deferred(_shared)
	return _shared


func _init() -> void:
	name = "LabelAtlas"
	size = Vector2i(CELL.x * COLUMNS, CELL.y * ROWS)
	disable_3d = true
	render_target_update_mode = SubViewport.UPDATE_ONCE
	_page = Control.new()
	_page.size = size
	_page.draw.connect(_draw_page)
	add_child(_page)


## The material of all labels.
func look() -> ShaderMaterial:
	if _looks == null:
		_looks = VisualLibrary.material(&"label")
		_looks.set_shader_parameter(&"page", get_texture())
	return _looks


## Part of the page that shows this text: corner and size, 0 to 1. Lines are separated by "\n";
## the first one is printed large.
func cell(text: String) -> Vector4:
	var index := _texts.find(text)
	if index < 0:
		if _texts.size() >= COLUMNS * ROWS:
			push_warning("The label page is full, so \"%s\" has no label" % text)
			return Vector4.ZERO
		index = _texts.size()
		_texts.append(text)
		_page.queue_redraw()
		render_target_update_mode = SubViewport.UPDATE_ONCE
	var corner := Vector2(index % COLUMNS, floori(float(index) / COLUMNS)) / Vector2(COLUMNS, ROWS)
	return Vector4(corner.x, corner.y, 1.0 / COLUMNS, 1.0 / ROWS)


func _draw_page() -> void:
	var font := ThemeDB.fallback_font
	_page.draw_rect(Rect2(Vector2.ZERO, _page.size), Color(0.95, 0.95, 0.93))
	for i: int in _texts.size():
		var corner := Vector2(i % COLUMNS, floori(float(i) / COLUMNS)) * Vector2(CELL)
		var middle := corner.x + CELL.x * 0.5
		_page.draw_rect(Rect2(corner + Vector2(0, 14), Vector2(CELL.x, 7)), Color(0.10, 0.30, 0.52))
		_page.draw_rect(Rect2(corner + Vector2(0, CELL.y - 18), Vector2(CELL.x, 3)), Color(0.10, 0.30, 0.52))
		var lines := _texts[i].split("\n")
		var sizes: Array[int] = []
		var tall := 0.0
		for k: int in lines.size():
			var points := 46 if k == 0 else 26
			while points > 13 and font.get_string_size(lines[k], HORIZONTAL_ALIGNMENT_LEFT, -1, points).x > TEXT_WIDTH:
				points -= 1
			sizes.append(points)
			tall += points * 1.28
		var y := corner.y + 24.0 + (CELL.y - 46.0 - tall) * 0.5
		for k: int in lines.size():
			var wide := font.get_string_size(lines[k], HORIZONTAL_ALIGNMENT_LEFT, -1, sizes[k]).x
			y += sizes[k] * 1.0
			_page.draw_string(font, Vector2(middle - wide * 0.5, y), lines[k], HORIZONTAL_ALIGNMENT_LEFT, -1, sizes[k], Color(0.08, 0.09, 0.12))
			y += sizes[k] * 0.28
