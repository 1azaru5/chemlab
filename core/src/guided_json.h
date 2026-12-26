#pragma once

// Reads the files that load_database leaves alone: hazards.json and experiments/.

#include "yyjson.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace chemlab::detail {

// One value of a document, which must outlive it. A value that is missing gives "", 0 and false.
class Json {
public:
    Json() = default;
    explicit Json(yyjson_val *value) : value_(value) {}

    explicit operator bool() const { return value_ != nullptr; }
    Json operator[](const char *key) const { return Json(yyjson_obj_get(value_, key)); }
    bool is_text() const { return yyjson_is_str(value_); }
    bool is_number() const { return yyjson_is_num(value_); }
    std::string text() const {
        const char *found = yyjson_get_str(value_);
        return found != nullptr ? std::string(found, yyjson_get_len(value_)) : std::string();
    }
    bool flag() const { return yyjson_get_bool(value_); }
    // Plain, or as { "value": 9.97, "unit": "…", "source": "…" }.
    double number(double otherwise = 0.0) const {
        yyjson_val *found = yyjson_is_obj(value_) ? yyjson_obj_get(value_, "value") : value_;
        return yyjson_is_num(found) ? yyjson_get_num(found) : otherwise;
    }
    std::vector<Json> list() const {
        std::vector<Json> all;
        yyjson_arr_iter items = yyjson_arr_iter_with(value_);
        while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
            all.emplace_back(item);
        }
        return all;
    }
    std::vector<std::string> texts() const {
        std::vector<std::string> all;
        for (const Json &one : list()) {
            all.push_back(one.text());
        }
        return all;
    }
    std::vector<std::pair<std::string, Json>> members() const {
        std::vector<std::pair<std::string, Json>> all;
        yyjson_obj_iter items = yyjson_obj_iter_with(value_);
        while (yyjson_val *key = yyjson_obj_iter_next(&items)) {
            all.emplace_back(yyjson_get_str(key), Json(yyjson_obj_iter_get_val(key)));
        }
        return all;
    }

private:
    yyjson_val *value_ = nullptr;
};

class JsonDocument {
public:
    explicit JsonDocument(std::string_view text)
        : document_(yyjson_read(text.data(), text.size(), 0), &yyjson_doc_free) {}
    Json root() const { return Json(yyjson_doc_get_root(document_.get())); }

private:
    std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> document_;
};

} // namespace chemlab::detail
