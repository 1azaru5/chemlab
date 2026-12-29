class_name AboutScreen
extends LabScreen
## What ChemLab is, its licences, the notices that data sources ask for, all data sources, and the
## licences of the engine and the libraries in it.

const NOTICE := "res://screens/notices/NOTICE.txt"       # a copy of NOTICE in the project root
const FONT := "res://screens/notices/source-sans.txt"
const YYJSON := "res://screens/notices/yyjson.txt"       # a copy of core/third_party/yyjson/LICENSE

var pages: Dictionary[String, Button] = {}
var page: VBoxContainer
var _head := LabUi.label("", &"Section")


func _build() -> void:
	var parts := sheet("About ChemLab")
	var left := LabUi.column(4)
	left.custom_minimum_size.x = 210.0
	(parts.content as HBoxContainer).add_child(left)
	var group := ButtonGroup.new()
	for one: Array in [["ChemLab", _show_chemlab], ["Data sources", _show_sources], ["Notices", _show_notices], ["Engine and libraries", _show_engine]]:
		var made := LabUi.toggle(one[0], group, pages.is_empty(), show_page.bind(one[0], one[1]), &"Side")
		made.alignment = HORIZONTAL_ALIGNMENT_LEFT
		pages[one[0]] = made
		left.add_child(made)
	var right := LabUi.column(10)
	right.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	(parts.content as HBoxContainer).add_child(right)
	right.add_child(_head)
	page = scrolling(right, 1.0, 10)
	(parts.buttons as HBoxContainer).add_child(LabUi.button("Done", close, &"Primary"))
	(parts.buttons as HBoxContainer).add_child(LabUi.label("Version of the chemistry library: %s" % LabSimulation.new().core_version(), &"Small"))
	show_page("ChemLab", _show_chemlab)


func first_focus() -> Control:
	return pages["ChemLab"]


func show_page(title: String, fill: Callable) -> void:
	_head.text = title
	LabUi.clear(page)
	(page.get_parent().get_parent() as ScrollContainer).scroll_vertical = 0
	fill.call()


func _show_chemlab() -> void:
	for words: String in [
			"ChemLab is a chemistry laboratory for high school and university students and for hobbyists. The amounts, the heat, the pH and the speed of the Reactions are calculated from published data while you work.",
			"The program is free and open source. Its code is under the MIT licence. Its 3D models, pictures and sounds were made for ChemLab and are under CC BY.",
			"The numbers come from public sources. Every one is listed under Data sources with its licence. The notices that some of them ask for are under Notices.",
			"ChemLab is for learning. Do not plan real experiments with it: real Reagents and glassware need real supervision, a risk assessment and the safety data sheet."]:
		page.add_child(LabUi.label(words, &"", true))


func _show_sources() -> void:
	var file: Variant = JSON.parse_string(FileAccess.get_file_as_string("res://data/sources.json"))
	if not file is Dictionary:
		page.add_child(LabUi.label("The list of sources is missing.", &"Strong", true))
		return
	var sources: Array = (file.sources as Dictionary).values()
	sources.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return (a.title as String).naturalnocasecmp_to(b.title) < 0)
	page.add_child(LabUi.label("%d sources. Each value in the data files names the one it comes from." % sources.size(), &"Soft", true))
	for one: Dictionary in sources:
		page.add_child(LabUi.rule())
		var box := LabUi.column(1)
		page.add_child(box)
		box.add_child(LabUi.label(one.title, &"Strong", true))
		box.add_child(LabUi.label("Licence: " + one.licence, &"", true))
		if one.note != "":
			box.add_child(LabUi.label(one.note, &"Soft", true))
		var link := LabUi.label("%s  (read on %s)" % [one.url, one.retrieved], &"Small", true)
		link.autowrap_mode = TextServer.AUTOWRAP_ARBITRARY
		box.add_child(link)


func _show_notices() -> void:
	page.add_child(LabUi.label(_read(NOTICE), &"", true))


func _show_engine() -> void:
	page.add_child(LabUi.label("ChemLab runs on the Godot Engine, %s" % Engine.get_version_info().string, &"Strong", true))
	page.add_child(LabUi.label(_flowing(Engine.get_license_text()), &"", true))
	page.add_child(LabUi.rule())
	page.add_child(LabUi.label("yyjson, which reads the data files", &"Strong", true))
	page.add_child(LabUi.label(_flowing(_read(YYJSON)), &"", true))
	page.add_child(LabUi.rule())
	page.add_child(LabUi.label("Source Sans 3, the typeface on the screens", &"Strong", true))
	page.add_child(LabUi.label(_flowing(_read(FONT)), &"", true))
	page.add_child(LabUi.rule())
	page.add_child(LabUi.label("Parts of the Godot Engine by others", &"Strong", true))
	var lines: PackedStringArray = []
	for one: Dictionary in Engine.get_copyright_info():
		for part: Dictionary in one.parts:
			lines.append("%s, %s. \u00a9 %s" % [one.name, part.license, "; ".join(PackedStringArray(part.copyright))])
	page.add_child(LabUi.label("\n".join(lines), &"Small", true))
	var licences := Engine.get_license_info()
	# These are long. One in each frame keeps the program from standing still.
	for name_of: String in licences:
		var last := page.get_child(-1)
		await get_tree().process_frame
		if not is_inside_tree() or not is_instance_valid(last) or last.get_parent() != page:
			return      # another page was opened
		page.add_child(LabUi.rule())
		page.add_child(LabUi.label("Licence " + name_of, &"Strong", true))
		page.add_child(LabUi.label(_flowing(licences[name_of]), &"Small", true))


## Text with line breaks only between paragraphs, so that it fits any width.
static func _flowing(text: String) -> String:
	var paragraphs: PackedStringArray = []
	for one: String in text.strip_edges().split("\n\n", false):
		paragraphs.append(" ".join(one.split("\n", false)))
	return "\n\n".join(paragraphs)


static func _read(path: String) -> String:
	var text := FileAccess.get_file_as_string(path)
	return text.strip_edges() if text != "" else "This text is missing from this copy of ChemLab: " + path.get_file()
