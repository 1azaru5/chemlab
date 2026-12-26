#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace chemlab::detail {

// Counts the atoms in a chemical formula in PHREEQC style: "BaSO4", "Al2(SO4)3", "SO4-2",
// "CaSO4:0.5H2O". Nothing when it is written some other way.
std::optional<std::map<std::string, double>> atoms_in(std::string_view formula);

} // namespace chemlab::detail
