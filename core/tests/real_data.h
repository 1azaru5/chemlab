#pragma once

// The files in /data, for tests that need the real Substances and equilibria.

#include "doctest.h"

#include "chemlab/database.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace real {

inline std::vector<chemlab::DataFile> files() {
    const std::filesystem::path root = CHEMLAB_DATA_DIR;
    std::vector<chemlab::DataFile> files;
    for (const auto &item : std::filesystem::recursive_directory_iterator(root)) {
        if (item.is_regular_file() && item.path().extension() == ".json") {
            std::ifstream stream(item.path(), std::ios::binary);
            files.push_back({item.path().lexically_relative(root).generic_string(),
                             std::string(std::istreambuf_iterator<char>(stream), {})});
        }
    }
    std::ranges::sort(files, {}, &chemlab::DataFile::name);
    return files;
}

// Ends the test when they do not load.
inline const chemlab::Database &database() {
    static const chemlab::LoadedData loaded = chemlab::load_database(files());
    REQUIRE_MESSAGE(loaded.database != nullptr, chemlab::describe(loaded.errors));
    return *loaded.database;
}

inline chemlab::SubstanceIndex index_of(std::string_view id) {
    const auto index = database().find_substance(id);
    REQUIRE_MESSAGE(index.has_value(), "no Substance " << std::string(id));
    return *index;
}

} // namespace real
