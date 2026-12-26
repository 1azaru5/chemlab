#include "chemlab/lab_value.h"

#include <array>
#include <charconv>
#include <cmath>

namespace chemlab {

namespace {

void write(std::string &out, const Value &value);

void write_number(std::string &out, double number) {
    if (!std::isfinite(number)) {
        out += "null";
        return;
    }
    std::array<char, 32> digits;
    const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), number).ptr;
    out.append(digits.data(), end);
}

void write_text(std::string &out, std::string_view text) {
    constexpr char hex[] = "0123456789abcdef";
    out += '"';
    for (const char c : text) {
        const auto code = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else if (code < 0x20) {
            out += "\\u00";
            out += hex[code >> 4];
            out += hex[code & 15];
        } else {
            out += c;
        }
    }
    out += '"';
}

void write_numbers(std::string &out, std::initializer_list<double> numbers) {
    char before = '[';
    for (const double number : numbers) {
        out += before;
        write_number(out, number);
        before = ',';
    }
    out += ']';
}

void write_record(std::string &out, const Record &record) {
    out += '{';
    for (const Field &field : record.fields()) {
        if (out.back() != '{') {
            out += ',';
        }
        write_text(out, field.name);
        out += ':';
        write(out, field.value);
    }
    out += '}';
}

void write(std::string &out, const Value &value) {
    if (const auto *flag = std::get_if<bool>(&value.is)) {
        out += *flag ? "true" : "false";
    } else if (const auto *whole = std::get_if<std::int64_t>(&value.is)) {
        out += std::to_string(*whole);
    } else if (const auto *number = std::get_if<double>(&value.is)) {
        write_number(out, *number);
    } else if (const auto *text = std::get_if<std::string>(&value.is)) {
        write_text(out, *text);
    } else if (const auto *position = std::get_if<Position>(&value.is)) {
        write_numbers(out, {position->x, position->y, position->z});
    } else if (const auto *color = std::get_if<Color>(&value.is)) {
        write_numbers(out, {color->r, color->g, color->b, color->a});
    } else if (const auto *list = std::get_if<List>(&value.is)) {
        out += '[';
        for (std::size_t i = 0; i < list->size(); ++i) {
            if (i > 0) {
                out += ',';
            }
            write(out, (*list)[i]);
        }
        out += ']';
    } else if (const auto *record = std::get_if<Record>(&value.is)) {
        write_record(out, *record);
    } else {
        out += "null";
    }
}

} // namespace

Record &Record::set(std::string name, Value value) {
    for (Field &field : fields_) {
        if (field.name == name) {
            field.value = std::move(value);
            return *this;
        }
    }
    fields_.push_back({std::move(name), std::move(value)});
    return *this;
}

Record &Record::add(const Record &other) {
    for (const Field &field : other.fields()) {
        set(field.name, field.value);
    }
    return *this;
}

const Value *Record::find(std::string_view name) const {
    for (const Field &field : fields_) {
        if (field.name == name) {
            return &field.value;
        }
    }
    return nullptr;
}

double Record::number(std::string_view name) const {
    const Value *value = find(name);
    if (value == nullptr) {
        return 0.0;
    }
    if (const auto *whole = std::get_if<std::int64_t>(&value->is)) {
        return static_cast<double>(*whole);
    }
    const auto *number = std::get_if<double>(&value->is);
    return number != nullptr ? *number : 0.0;
}

std::string Record::text(std::string_view name) const {
    const Value *value = find(name);
    const auto *text = value != nullptr ? std::get_if<std::string>(&value->is) : nullptr;
    return text != nullptr ? *text : "";
}

bool Record::flag(std::string_view name) const {
    const Value *value = find(name);
    const auto *flag = value != nullptr ? std::get_if<bool>(&value->is) : nullptr;
    return flag != nullptr && *flag;
}

std::string to_json(const Record &record) {
    std::string out;
    write_record(out, record);
    return out;
}

} // namespace chemlab
