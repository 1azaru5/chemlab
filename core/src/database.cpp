#include "chemlab/database.h"

#include <algorithm>
#include <cmath>

namespace chemlab {

double MeasuredCurve::at(double x) const {
    if (points.empty()) {
        return 0.0;
    }
    const auto above = std::ranges::upper_bound(points, x, {}, &Point::x);
    if (above == points.begin()) {
        return points.front().y;
    }
    if (above == points.end()) {
        return points.back().y;
    }
    const Point &left = *(above - 1);
    return left.y + (x - left.x) * (above->y - left.y) / (above->x - left.x);
}

double HeatOfDilution::acid_mol(double hydrogen_mol, double anion_mol) {
    if (!(hydrogen_mol > 0.0 && anion_mol > 0.0)) {
        return 0.0;
    }
    const double less = std::min(hydrogen_mol, anion_mol);
    const double ratio = less / std::max(hydrogen_mol, anion_mol);
    return less * std::sqrt(2.0 / (1.0 + ratio * ratio));
}

double HeatOfDilution::x(double ions_mol, double water_mol) {
    const double as_acid = 0.5 * ions_mol;
    return as_acid > 0.0 ? as_acid / (as_acid + std::max(water_mol, 0.0)) : 0.0;
}

HeatOfDilution::Growth HeatOfDilution::growth(double hydrogen_mol, double anion_mol,
                                              double ions_mol, double water_mol) const {
    const double acid = acid_mol(hydrogen_mol, anion_mol);
    if (!(acid > 0.0)) {
        return {};
    }
    const double at = x(ions_mol, water_mol);
    const double heat_J = enthalpy_J.at(at);
    // The heat is acid * enthalpy_J(x). An ion makes more of the acid, and with its charge
    // brings x up. partial_J - enthalpy_J is x (1 - x) times the slope of enthalpy_J.
    const auto by_amount_J = [&](double own_mol) {
        const double ratio = acid / own_mol;
        return 0.5 * ratio * ratio * ratio * heat_J;
    };
    return {by_amount_J(hydrogen_mol), by_amount_J(anion_mol),
            acid / ions_mol * (partial_J.at(at) - heat_J)};
}

std::string describe(std::span<const DataError> errors) {
    std::string text;
    for (const DataError &error : errors) {
        for (const std::string &part : {error.file, error.entry}) {
            if (!part.empty()) {
                text += part + ": ";
            }
        }
        text += error.message + '\n';
    }
    return text;
}

double ConstantCurve::log10_k(double temperature_K) const {
    const double t = temperature_K;
    return terms[0] + terms[1] * t + terms[2] / t + terms[3] * std::log10(t) + terms[4] / (t * t) +
           terms[5] * t * t;
}

std::optional<SubstanceIndex> Database::find_substance(std::string_view id) const {
    const auto match = substance_by_id_.find(id);
    return match == substance_by_id_.end() ? std::nullopt : std::optional(match->second);
}

const Reagent *Database::find_reagent(std::string_view id) const {
    const auto match = std::ranges::find(reagents_, id, &Reagent::id);
    return match == reagents_.end() ? nullptr : &*match;
}

const Apparatus *Database::find_apparatus(std::string_view id) const {
    const auto match = std::ranges::find(apparatus_, id, &Apparatus::id);
    return match == apparatus_.end() ? nullptr : &*match;
}

bool CuratedReaction::needs(std::string_view what) const {
    return std::ranges::find(requirements, what) != requirements.end();
}

namespace {

double surface_m2(double area_factor, double size_mm, double molar_volume_mL) {
    return size_mm > 0.0 ? area_factor / (size_mm * 1e-3) * molar_volume_mL * 1e-6 : 0.0;
}

} // namespace

double Database::stocked_surface_m2(SubstanceIndex solid) const {
    const Pieces &shape = pieces(solid);
    return surface_m2(shape.area_factor, shape.size_mm, by_slot_.molar_volume_mL[solid]);
}

double Database::fresh_surface_m2(SubstanceIndex solid) const {
    return surface_m2(6.0, rates_.fresh_grain_mm, by_slot_.molar_volume_mL[solid]);
}

} // namespace chemlab
