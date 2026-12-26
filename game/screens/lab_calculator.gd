class_name LabCalculator
extends RefCounted
## Works out what the student types, for example "0.512 / 204.22". It knows + - * / ^ ( ), sqrt,
## log, ln, exp, powers of ten as 1.2E-3, and Ans. It has a reader of its own, because Godot's
## Expression would also run commands.

const FUNCTIONS: Array[String] = ["sqrt", "log", "ln", "exp"]

var last := 0.0

var _text := ""
var _at := 0
var _problem := ""


## {ok, value, message}
func work_out(text: String) -> Dictionary:
	_text = text.to_lower().replace("\u00d7", "*").replace("\u00f7", "/").replace("\u2212", "-").replace("\u221a", "sqrt").replace(" ", "").replace(",", ".")
	_at = 0
	_problem = ""
	if _text == "":
		return {"ok": false, "value": 0.0, "message": "Type something to calculate."}
	var value := _sum()
	if _problem == "" and _at < _text.length():
		_problem = "I cannot read \"%s\"." % _text.substr(_at)
	if _problem == "" and not is_finite(value):
		_problem = "That has no answer. Is there a division by zero?"
	if _problem == "":
		last = value
	return {"ok": _problem == "", "value": value, "message": _problem}


## Up to eight digits, without zeros at the end, and in a form that can be typed again.
static func words(value: float) -> String:
	if value == 0.0:
		return "0"
	var power := floori(log(absf(value)) / log(10.0) + 1e-12)
	if power < -4 or power > 8:
		var front := String.num(value / pow(10.0, power), 7).trim_suffix(".0")
		if front.trim_prefix("-") == "10":
			front = front.replace("10", "1")
			power += 1
		return "%sE%d" % [front, power]
	return String.num(value, clampi(7 - power, 0, 12)).trim_suffix(".0")


func _sum() -> float:
	var value := _product()
	while _problem == "" and _peek() in ["+", "-"]:
		if _take() == "+":
			value += _product()
		else:
			value -= _product()
	return value


func _product() -> float:
	var value := _signed()
	while _problem == "" and _peek() in ["*", "/"]:
		if _take() == "*":
			value *= _signed()
		else:
			value /= _signed()
	return value


func _signed() -> float:
	if _peek() == "-":
		_take()
		return -_signed()
	if _peek() == "+":
		_take()
		return _signed()
	var value := _part()
	if _peek() == "^":
		_take()
		value = pow(value, _signed())
	return value


func _part() -> float:
	if _problem != "":
		return 0.0
	if _peek() == "(":
		return _bracket()
	for name_of: String in FUNCTIONS:
		if _text.substr(_at, name_of.length()) == name_of:
			_at += name_of.length()
			if _peek() != "(" and name_of != "sqrt":
				_problem = "Put brackets after %s." % name_of
				return 0.0
			var inside := _part()
			match name_of:
				"sqrt":
					return sqrt(inside)
				"log":
					return log(inside) / log(10.0)
				"ln":
					return log(inside)
			return exp(inside)
	if _text.substr(_at, 3) == "ans":
		_at += 3
		return last
	return _number()


func _bracket() -> float:
	_take()
	var value := _sum()
	if _peek() != ")":
		if _problem == "":
			_problem = "A bracket is not closed."
		return 0.0
	_take()
	return value


func _number() -> float:
	var from := _at
	while _is_digit() or _peek() == ".":
		_at += 1
	if _at > from and _peek() == "e":
		var before := _at
		_at += 1
		if _peek() in ["+", "-"]:
			_at += 1
		if _is_digit():
			while _is_digit():
				_at += 1
		else:
			_at = before
	var found := _text.substr(from, _at - from)
	if not found.is_valid_float():
		_problem = "Something is missing at the end." if from >= _text.length() else "I cannot read \"%s\"." % _text.substr(from)
		return 0.0
	return found.to_float()


func _is_digit() -> bool:
	return _peek() != "" and "0123456789".contains(_peek())


func _peek() -> String:
	return _text.substr(_at, 1)


func _take() -> String:
	_at += 1
	return _text.substr(_at - 1, 1)
