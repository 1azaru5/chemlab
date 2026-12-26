#include "data_entry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace chemlab::detail {

namespace {

std::string_view view_of(yyjson_val *text) {
    return {yyjson_get_str(text), yyjson_get_len(text)};
}

std::string names_of(Units units) {
    std::string names;
    for (const Unit &unit : units) {
        names += (names.empty() ? "" : " or ") + quoted(unit.name);
    }
    return names;
}

} // namespace

std::string text_of(double number) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.6g", number);
    return buffer;
}

std::string quoted(std::string_view text) { return '"' + std::string(text) + '"'; }

void OpenFile::complain(std::string_view entry, std::string message) const {
    errors->push_back({name, std::string(entry), std::move(message)});
}

Document OpenFile::parse(const std::string &text) const {
    yyjson_read_err error;
    // Without YYJSON_READ_INSITU the text is only read, so dropping const is safe.
    Document document(yyjson_read_opts(const_cast<char *>(text.data()), text.size(),
                                       YYJSON_READ_NOFLAG, nullptr, &error));
    if (!document) {
        std::size_t line = 1;
        std::size_t column = 1;
        std::size_t character = 0;
        yyjson_locate_pos(text.data(), text.size(), error.pos, &line, &column, &character);
        complain("", "line " + std::to_string(line) + ", column " + std::to_string(column) + ": " +
                         error.msg);
    }
    return document;
}

bool OpenFile::knows_source(yyjson_val *source) const {
    return yyjson_is_str(source) && sources->contains(view_of(source));
}

void OpenFile::check_sources(yyjson_val *root) const {
    constexpr int deepest = 50; // far more than any file needs, far less than the stack holds
    const std::function<void(yyjson_val *, std::string, std::string_view, int)> check =
        [&](yyjson_val *value, std::string entry, std::string_view what, int depth) {
            if (depth > deepest) {
                complain(entry, "lists and objects are nested too deeply");
                return;
            }
            if (yyjson_is_arr(value)) {
                yyjson_arr_iter items = yyjson_arr_iter_with(value);
                while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
                    check(item, entry, what, depth + 1);
                }
                return;
            }
            if (!yyjson_is_obj(value)) {
                return;
            }
            if (yyjson_val *id = yyjson_obj_get(value, "id"); yyjson_is_str(id)) {
                entry = view_of(id);
            }
            yyjson_val *source = yyjson_obj_get(value, "source");
            if (source != nullptr && !knows_source(source)) {
                complain(entry, std::string(what) + (what.empty() ? "the" : ": the") + " source " +
                                    quoted(yyjson_is_str(source) ? view_of(source) : "") +
                                    " is not in sources.json");
            }
            if (source == nullptr && yyjson_obj_get(value, "value") != nullptr) {
                complain(entry, std::string(what) + " has no source");
            }
            yyjson_obj_iter fields = yyjson_obj_iter_with(value);
            while (yyjson_val *key = yyjson_obj_iter_next(&fields)) {
                check(yyjson_obj_iter_get_val(key), entry, view_of(key), depth + 1);
            }
        };
    check(root, "", "", 0);
}

yyjson_val *Entry::find(const char *key) const {
    asked_.emplace(key);
    yyjson_val *value = yyjson_obj_get(object_, key);
    return yyjson_is_null(value) ? nullptr : value;
}

std::vector<std::string> Entry::unread() const {
    std::vector<std::string> keys;
    yyjson_obj_iter fields = yyjson_obj_iter_with(object_);
    while (yyjson_val *key = yyjson_obj_iter_next(&fields)) {
        if (!asked_.contains(view_of(key))) {
            keys.emplace_back(view_of(key));
        }
    }
    return keys;
}

std::optional<Entry> Entry::part(const char *key) const {
    yyjson_val *value = find(key);
    if (value == nullptr) {
        return std::nullopt;
    }
    if (!yyjson_is_obj(value)) {
        complain(std::string(key) + " must be an object in { }");
        return std::nullopt;
    }
    return Entry(*file_, value, id_);
}

std::string Entry::text(const char *key) const {
    yyjson_val *value = find(key);
    if (value == nullptr) {
        return "";
    }
    if (!yyjson_is_str(value)) {
        complain(std::string(key) + " must be text");
        return "";
    }
    return std::string(view_of(value));
}

std::string Entry::required_text(const char *key) const {
    std::string value = text(key);
    if (value.empty() && (!has(key) || yyjson_is_str(find(key)))) {
        complain(std::string(key) + " is missing");
    }
    return value;
}

std::vector<std::string> Entry::texts(const char *key) const {
    std::vector<std::string> result;
    yyjson_val *value = find(key);
    if (value == nullptr) {
        return result;
    }
    if (!yyjson_is_arr(value)) {
        complain(std::string(key) + " must be a list in [ ]");
        return result;
    }
    yyjson_arr_iter items = yyjson_arr_iter_with(value);
    while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
        if (yyjson_is_str(item)) {
            result.emplace_back(view_of(item));
        } else {
            complain(std::string(key) + " must be a list of text");
        }
    }
    return result;
}

std::optional<bool> Entry::flag(const char *key) const {
    yyjson_val *value = find(key);
    if (value == nullptr) {
        return std::nullopt;
    }
    if (!yyjson_is_bool(value)) {
        complain(std::string(key) + " must be true or false");
        return std::nullopt;
    }
    return yyjson_get_bool(value);
}

std::optional<double> Entry::number_from(yyjson_val *value, std::string_view what) const {
    if (!yyjson_is_num(value)) {
        complain(std::string(what) + " must be a number");
        return std::nullopt;
    }
    // Not yyjson_get_real, which reads the integer 2 as 0.
    return yyjson_get_num(value);
}

std::optional<double> Entry::number(const char *key) const {
    yyjson_val *value = find(key);
    return value == nullptr ? std::nullopt : number_from(value, key);
}

std::optional<int> Entry::whole_number(const char *key) const {
    const std::optional<double> value = number(key);
    if (!value) {
        return std::nullopt;
    }
    if (*value != std::round(*value) || std::abs(*value) > 1e6) {
        complain(std::string(key) + " must be a whole number");
        return std::nullopt;
    }
    return static_cast<int>(*value);
}

std::optional<Unit> Entry::unit(const char *what, Units units) const {
    const std::string name = text("unit");
    if (units.size() == 0) {
        if (!name.empty()) {
            complain(std::string(what) + " must have no unit, but has " + quoted(name));
        }
        return Unit{""};
    }
    if (name.empty()) {
        complain(std::string(what) + " has no unit; it should be " + names_of(units));
        return std::nullopt;
    }
    const auto *match = std::ranges::find(units, name, &Unit::name);
    if (match == units.end()) {
        complain(std::string(what) + " has the unit " + quoted(name) + "; it should be " +
                 names_of(units));
        return std::nullopt;
    }
    return *match;
}

void Entry::require_source(const char *what) const {
    // A source that is there but unknown is reported by check_sources.
    if (!has("source")) {
        complain(std::string(what) + " has no source");
    }
}

std::optional<double> Entry::quantity_from(yyjson_val *value, std::string_view what,
                                           Units units) const {
    const std::string name(what);
    if (!yyjson_is_obj(value)) {
        complain(name + " must be { \"value\": number, \"unit\": ..., \"source\": ... }");
        return std::nullopt;
    }
    const Entry part(*file_, value, id_);
    if (!part.has("value")) {
        complain(name + " has no value");
        return std::nullopt;
    }
    const std::optional<double> amount = number_from(part.find("value"), name);
    const std::optional<Unit> scale = part.unit(name.c_str(), units);
    if (!amount || !scale) {
        return std::nullopt;
    }
    return *amount * scale->factor + scale->offset;
}

std::optional<double> Entry::quantity(const char *key, Units units) const {
    yyjson_val *value = find(key);
    return value == nullptr ? std::nullopt : quantity_from(value, key, units);
}

std::optional<double> Entry::number_or_quantity(const char *key, Units units) const {
    yyjson_val *value = find(key);
    return yyjson_is_num(value) ? number_from(value, key) : quantity(key, units);
}

double Entry::required(const std::optional<double> &value, const char *key) const {
    if (!value && !has(key)) {
        complain(std::string(key) + " is missing");
    }
    return value.value_or(0.0);
}

double Entry::required_positive(const std::optional<double> &value, const char *key) const {
    if (value && *value <= 0.0) {
        complain(std::string(key) + " must be above 0, not " + text_of(*value));
    }
    return required(value, key);
}

std::optional<Rgb> Entry::rgb(const char *key) const {
    yyjson_val *value = find(key);
    if (value == nullptr) {
        return std::nullopt;
    }
    if (!yyjson_is_arr(value) || yyjson_arr_size(value) != 3) {
        complain(std::string(key) + " must be three numbers: red, green and blue");
        return std::nullopt;
    }
    Rgb result{};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        const std::optional<double> number = number_from(yyjson_arr_get(value, channel), key);
        if (!number) {
            return std::nullopt;
        }
        if (*number < 0.0) {
            complain(std::string(key) + " must not be negative");
            return std::nullopt;
        }
        result[channel] = *number;
    }
    return result;
}

std::vector<std::pair<std::string, double>> Entry::numbers_by_name(const char *key,
                                                                   Units units) const {
    std::vector<std::pair<std::string, double>> result;
    yyjson_val *value = find(key);
    if (value == nullptr || yyjson_obj_size(value) == 0) {
        complain(std::string(key) + (value == nullptr ? " is missing" : " must be a list in { }"));
        return result;
    }
    yyjson_obj_iter fields = yyjson_obj_iter_with(value);
    while (yyjson_val *name = yyjson_obj_iter_next(&fields)) {
        std::string text(view_of(name));
        yyjson_val *amount = yyjson_obj_iter_get_val(name);
        const std::optional<double> number = yyjson_is_obj(amount)
                                                 ? quantity_from(amount, text, units)
                                                 : number_from(amount, text);
        if (std::ranges::find(result, text, &std::pair<std::string, double>::first) !=
            result.end()) {
            complain(std::string(key) + " has " + quoted(text) + " twice");
        } else if (number) {
            result.emplace_back(std::move(text), *number);
        }
    }
    return result;
}

} // namespace chemlab::detail
