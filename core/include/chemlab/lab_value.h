#pragma once

// Values with names, as they pass from the Lab to the game and into the Experiment Log. The Lab
// answers in these, so the Godot wrapper only has to convert this one type.

#include "chemlab/appearance.h"
#include "chemlab/processes.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace chemlab {

struct Field;
struct Value;
using List = std::vector<Value>;

// Named values, in the order in which they were set.
class Record {
public:
    // Written out below, where Field is known: not every C++ library can copy or destroy a vector
    // of something it knows only by name.
    Record();
    Record(const Record &other);
    Record(Record &&other) noexcept;
    Record &operator=(const Record &other);
    Record &operator=(Record &&other) noexcept;
    ~Record();

    // Replaces the value when the name is there already.
    Record &set(std::string name, Value value);
    // Sets everything that is in `other`.
    Record &add(const Record &other);

    const std::vector<Field> &fields() const { return fields_; }
    // Null when there is none of this name.
    const Value *find(std::string_view name) const;
    // These give 0, "" and false when the name is missing or holds something else.
    double number(std::string_view name) const;
    std::string text(std::string_view name) const;
    bool flag(std::string_view name) const;

private:
    std::vector<Field> fields_;
};

struct Value {
    // The first alternative stands for an unknown value.
    std::variant<std::monostate, bool, std::int64_t, double, std::string, Position, Color, List,
                 Record>
        is;

    Value() = default;
    Value(bool value) : is(value) {}
    Value(int value) : is(static_cast<std::int64_t>(value)) {}
    Value(std::int64_t value) : is(value) {}
    Value(double value) : is(value) {}
    Value(const char *value) : is(std::string(value)) {}
    Value(std::string value) : is(std::move(value)) {}
    Value(Position value) : is(value) {}
    Value(Color value) : is(value) {}
    Value(List value) : is(std::move(value)) {}
    Value(Record value) : is(std::move(value)) {}
};

struct Field {
    std::string name;
    Value value;
};

inline Record::Record() = default;
inline Record::Record(const Record &other) = default;
inline Record::Record(Record &&other) noexcept = default;
inline Record &Record::operator=(const Record &other) = default;
inline Record &Record::operator=(Record &&other) noexcept = default;
inline Record::~Record() = default;

// On one line. A number that is not finite becomes null.
std::string to_json(const Record &record);

} // namespace chemlab
