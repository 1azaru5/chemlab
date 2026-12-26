#pragma once

#include <chemlab/lab.h>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <string>

namespace chemlab_godot {

std::string to_text(const godot::String &text);
godot::String to_godot(const std::string &text);
godot::Array to_godot(const chemlab::List &list);
godot::Dictionary to_godot(const chemlab::Record &record);
// `ok`, `message` and the fields.
godot::Dictionary to_godot(const chemlab::ActionResult &result);

} // namespace chemlab_godot
