#include "convert.h"

#include <godot_cpp/variant/char_string.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <type_traits>

namespace chemlab_godot {

namespace {

godot::Variant to_variant(const chemlab::Value &value) {
    return std::visit(
        [](const auto &is) -> godot::Variant {
            using Type = std::decay_t<decltype(is)>;
            if constexpr (std::is_same_v<Type, std::monostate>) {
                return {};
            } else if constexpr (std::is_same_v<Type, chemlab::Position>) {
                return godot::Vector3(static_cast<real_t>(is.x), static_cast<real_t>(is.y),
                                      static_cast<real_t>(is.z));
            } else if constexpr (std::is_same_v<Type, chemlab::Color>) {
                return godot::Color(static_cast<float>(is.r), static_cast<float>(is.g),
                                    static_cast<float>(is.b), static_cast<float>(is.a));
            } else if constexpr (std::is_arithmetic_v<Type>) {
                return is;
            } else {
                return to_godot(is);
            }
        },
        value.is);
}

} // namespace

std::string to_text(const godot::String &text) {
    const godot::CharString bytes = text.utf8();
    return {bytes.get_data(), static_cast<std::size_t>(bytes.length())};
}

godot::String to_godot(const std::string &text) {
    return godot::String::utf8(text.data(), static_cast<int64_t>(text.size()));
}

godot::Array to_godot(const chemlab::List &list) {
    godot::Array array;
    array.resize(static_cast<int64_t>(list.size()));
    for (std::size_t i = 0; i < list.size(); ++i) {
        array[static_cast<int64_t>(i)] = to_variant(list[i]);
    }
    return array;
}

godot::Dictionary to_godot(const chemlab::Record &record) {
    godot::Dictionary dictionary;
    for (const chemlab::Field &field : record.fields()) {
        dictionary[to_godot(field.name)] = to_variant(field.value);
    }
    return dictionary;
}

godot::Dictionary to_godot(const chemlab::ActionResult &result) {
    godot::Dictionary dictionary;
    dictionary["ok"] = result.ok;
    dictionary["message"] = to_godot(result.message);
    dictionary.merge(to_godot(result.fields));
    return dictionary;
}

} // namespace chemlab_godot
