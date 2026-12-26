#pragma once

// Reading one entry of a data file. Everything that is wrong is reported with the name of the
// file and the entry, and reading goes on, so one load finds every mistake.

#include "chemlab/database.h"

#include "yyjson.h"

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace chemlab::detail {

// A unit the files may use, and how it becomes the library's own: value * factor + offset.
struct Unit {
    std::string_view name;
    double factor = 1.0;
    double offset = 0.0;
};
// An empty list means the value has no dimension and must not have a unit.
using Units = std::initializer_list<Unit>;

// "0.1", "-14", "157.08": short, for messages.
std::string text_of(double number);
std::string quoted(std::string_view text);

struct FreeDocument {
    void operator()(yyjson_doc *document) const { yyjson_doc_free(document); }
};
using Document = std::unique_ptr<yyjson_doc, FreeDocument>;

using SourceKeys = std::set<std::string, std::less<>>;

// A data file while it is being read.
struct OpenFile {
    std::string name;
    const SourceKeys *sources;
    std::vector<DataError> *errors;

    void complain(std::string_view entry, std::string message) const;
    // Null, with the line number reported, when the text is not JSON.
    Document parse(const std::string &text) const;
    // Every { "value" } anywhere in the file must have a source, and every source must exist.
    void check_sources(yyjson_val *root) const;
    bool knows_source(yyjson_val *source) const;
};

// One entry of the list in a data file, such as one Substance. Reading a key that is absent or
// null gives an empty result; the `required_` functions also report it.
class Entry {
public:
    Entry(const OpenFile &file, yyjson_val *object, std::string id)
        : file_(&file), object_(object), id_(std::move(id)) {}

    const std::string &id() const { return id_; }
    void complain(std::string message) const { file_->complain(id_, std::move(message)); }

    // Null when the key is absent or null.
    yyjson_val *find(const char *key) const;
    bool has(const char *key) const { return find(key) != nullptr; }
    // The keys that nothing has asked for so far.
    std::vector<std::string> unread() const;
    // The object under a key as an entry of its own, with the same id in its reports.
    std::optional<Entry> part(const char *key) const;

    std::string text(const char *key) const; // "" when absent
    std::string required_text(const char *key) const;
    std::vector<std::string> texts(const char *key) const;
    std::optional<bool> flag(const char *key) const;

    // A bare number, for files whose keys name the unit.
    std::optional<double> number(const char *key) const;
    std::optional<int> whole_number(const char *key) const;
    // { "value": 9.97, "unit": "kJ/mol", "source": "phreeqc" }
    std::optional<double> quantity(const char *key, Units units) const;
    // Either of the two. A bare number is already in the library's unit.
    std::optional<double> number_or_quantity(const char *key, Units units) const;
    double required(const std::optional<double> &value, const char *key) const;
    // Reports a value that is 0 or less.
    double required_positive(const std::optional<double> &value, const char *key) const;

    // Factor and offset for the "unit" of this object. `what` names it in reports.
    std::optional<Unit> unit(const char *what, Units units) const;
    void require_source(const char *what) const;

    std::optional<Rgb> rgb(const char *key) const;
    // { "Ba+2(aq)": 1, "SO4-2(aq)": 1 } in the order of the file. A name used twice is
    // reported.
    std::vector<std::pair<std::string, double>> numbers_by_name(const char *key,
                                                                Units units) const;

private:
    std::optional<double> number_from(yyjson_val *value, std::string_view what) const;
    std::optional<double> quantity_from(yyjson_val *value, std::string_view what,
                                        Units units) const;

    const OpenFile *file_;
    yyjson_val *object_;
    std::string id_;
    mutable std::set<std::string, std::less<>> asked_;
};

} // namespace chemlab::detail
