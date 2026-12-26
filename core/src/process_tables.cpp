#include "process_tables.h"

#include "chemlab/constants.h"
#include "chemlab/contents.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace chemlab::detail {

namespace {

constexpr double faraday_C_per_mol = 96485.33212; // exact in the 2019 SI, to these digits

// Mole fractions in dry air. Oxygen: U.S. Standard Atmosphere, 1976. Carbon dioxide: global mean
// of 2025, NOAA Global Monitoring Laboratory. Argon counts as nitrogen, which is as inert here.
constexpr double oxygen_share = 0.20946;
constexpr double carbon_dioxide_share = 425.6e-6;

// Water vapour in air at 25 C: 2.5e-5 m2/s. Other gases go by Graham's law, with the inverse
// square root of their molar mass, which puts H2 and CO2 within 10 % of the measured values.
constexpr double vapour_diffusion_m2_per_s = 2.5e-5;

// Solids that dissolve in water at least this well react with concentrated sulfuric acid.
constexpr double least_soluble_mol_per_kg = 0.5;


const Equilibrium *definition(const Database &database, SubstanceIndex substance) {
    const auto found = std::ranges::find(database.equilibria(), substance, &Equilibrium::defines);
    return found == database.equilibria().end() ? nullptr : &*found;
}

// Of taking apart one unit of what the equilibrium defines, whichever way round it is written.
VantHoff constant_of(const Equilibrium &equilibrium) {
    const double own = -coefficient(equilibrium.reaction, equilibrium.defines);
    return {equilibrium.log10_k * std::numbers::ln10 / own,
            equilibrium.enthalpy_J.value_or(0.0) / gas_constant_J_per_mol_K / own};
}

std::optional<SubstanceIndex> same_molecule(const Database &database, SubstanceIndex gas,
                                            SubstanceForm form) {
    for (std::size_t i = 0; i < database.substances().size(); ++i) {
        const Substance &other = database.substances()[i];
        if (other.form == form && other.charge == 0 &&
            other.formula == database.substance(gas).formula) {
            return static_cast<SubstanceIndex>(i);
        }
    }
    return std::nullopt;
}

} // namespace

double coefficient(const std::vector<ReactionTerm> &reaction, SubstanceIndex substance) {
    double sum = 0.0;
    for (const ReactionTerm &term : reaction) {
        sum += term.substance == substance ? term.coefficient : 0.0;
    }
    return sum;
}

double VantHoff::at(double temperature_K) const {
    const double temperature = std::clamp(temperature_K, zero_celsius_K, zero_celsius_K + 110.0);
    return ln_k + slope_K * (1.0 / reference_temperature_K - 1.0 / temperature);
}

double water_viscosity_Pa_s(double temperature_K) {
    const double t = std::clamp(temperature_K, 253.15, 383.15) / 300.0;
    return 1e-6 * (280.68 * std::pow(t, -1.9) + 511.45 * std::pow(t, -7.7) +
                   61.131 * std::pow(t, -19.6) + 0.45903 * std::pow(t, -40.0));
}

double diffusion_factor(double temperature_K) {
    static const double at_25 =
        reference_temperature_K / water_viscosity_Pa_s(reference_temperature_K);
    return std::clamp(temperature_K, 253.15, 383.15) / water_viscosity_Pa_s(temperature_K) / at_25;
}

ProcessTables::ProcessTables(const Database &database, EquilibriumSolver &solver) {
    const auto all = database.substances();
    hydrogen_ion = database.find_substance("H+(aq)");
    hydroxide_ion = database.find_substance("OH-(aq)");
    hydrogen_gas = database.find_substance("H2(g)");
    oxygen_gas = database.find_substance("O2(g)");
    water_vapour = database.find_substance("H2O(g)");

    holders.resize(all.size());
    const SlotRange solutes = database.solutes();
    const auto is_dissolved = [&](std::size_t i) {
        return i >= solutes.first && i < solutes.first + solutes.count;
    };
    for (std::size_t i = solutes.first; i < solutes.first + solutes.count; ++i) {
        const auto index = static_cast<SubstanceIndex>(i);
        const Equilibrium *equilibrium = definition(database, index);
        if (equilibrium == nullptr) {
            holders[i].insert(holders[i].begin(), {index, 1.0, nullptr});
            continue;
        }
        const double own = -coefficient(equilibrium->reaction, index);
        for (const ReactionTerm &term : equilibrium->reaction) {
            const double count = term.coefficient / own;
            if (term.substance != index && is_dissolved(term.substance) && count > 0.0) {
                holders[term.substance].push_back({index, count, equilibrium});
            }
        }
    }

    const SlotRange gas_range = database.slots(Phase::gas);
    for (std::size_t i = gas_range.first; i < gas_range.first + gas_range.count; ++i) {
        GasEntry entry;
        entry.gas = static_cast<SubstanceIndex>(i);
        const std::string &formula = all[i].formula;
        entry.diffusion_m2_per_s =
            vapour_diffusion_m2_per_s * std::sqrt(18.015 / all[i].molar_mass_g);
        entry.is_ordinary = formula == "N2" || formula == "O2" || formula == "H2O";
        entry.share_of_dry_air = formula == "N2"    ? 1.0 - oxygen_share - carbon_dioxide_share
                                 : formula == "O2"  ? oxygen_share
                                 : formula == "CO2" ? carbon_dioxide_share
                                                    : 0.0;
        entry.liquid = same_molecule(database, entry.gas, SubstanceForm::liquid);
        if (entry.liquid && !database.substance(*entry.liquid).vapor_pressure) {
            entry.liquid.reset();
        }
        entry.equilibrium = definition(database, entry.gas);
        if (entry.equilibrium != nullptr) {
            entry.molecule = same_molecule(database, entry.gas, SubstanceForm::aqueous);
            entry.solubility = constant_of(*entry.equilibrium);
            if (entry.molecule) {
                entry.reacts = holders[*entry.molecule].size() != 1;
                if (const Equilibrium *own = definition(database, *entry.molecule)) {
                    const VantHoff dissolved = constant_of(*own);
                    entry.solubility.ln_k -= dissolved.ln_k;
                    entry.solubility.slope_K -= dissolved.slope_K;
                }
            }
        }
        gases.push_back(entry);
    }

    for (const HalfReaction &half : database.half_reactions()) {
        double enthalpy = 0.0;
        std::optional<ReactionTerm> metal;
        std::optional<ReactionTerm> ion;
        bool only_ion = true;
        for (const ReactionTerm &term : half.reaction) {
            enthalpy += term.coefficient * database.by_slot().enthalpy_J[term.substance];
            const SubstanceForm form = database.substance(term.substance).form;
            if (form == SubstanceForm::solid && term.coefficient > 0.0) {
                metal = term;
            } else if (form == SubstanceForm::aqueous && term.coefficient < 0.0) {
                only_ion = only_ion && !ion;
                ion = term;
            } else if (term.coefficient < 0.0) {
                only_ion = false;
            }
        }
        if (!ion || !only_ion) {
            continue; // the oxidant is a gas or a solid, or needs help
        }
        // At 25 C: ln K = F E / (R T) for one electron. The heat takes it to other temperatures.
        const VantHoff per_electron{faraday_C_per_mol * half.standard_potential_V /
                                        (gas_constant_J_per_mol_K * reference_temperature_K),
                                    enthalpy / half.electrons / gas_constant_J_per_mol_K};
        const bool is_hydrogen = ion->substance == hydrogen_ion;
        oxidants.push_back({&half, ion->substance, -ion->coefficient, is_hydrogen, per_electron});
        if (!metal) {
            continue;
        }
        Metal entry{metal->substance, &half, half.electrons / metal->coefficient, per_electron};
        for (const CuratedReaction &curated : database.curated_reactions()) {
            if (curated.rate.law == "surface" && hydrogen_ion &&
                coefficient(curated.reaction, metal->substance) < 0.0 &&
                coefficient(curated.reaction, *hydrogen_ion) < 0.0 &&
                curated.rate.rate_constant_unit == "m/s") {
                entry.with_acid = &curated;
                entry.skin_s = curated.rate.induction_s.value_or(0.0);
            }
            if (curated.rate.law == "surface" && hydroxide_ion &&
                coefficient(curated.reaction, metal->substance) < 0.0 &&
                coefficient(curated.rate.orders, *hydroxide_ion) != 0.0) {
                entry.with_base = &curated;
                entry.skin_base_s = curated.rate.induction_s.value_or(0.0);
            }
        }
        // A metal goes into solution as the ion that forms most easily: copper as Cu+2.
        const auto same = std::ranges::find(metals, entry.solid, &Metal::solid);
        if (same == metals.end()) {
            metals.push_back(entry);
        } else if (half.standard_potential_V < same->couple->standard_potential_V) {
            *same = entry;
        }
    }

    // How many H+ the anion of a weak acid takes up: 2 for carbonate, which ends as CO2. Read off
    // its uncharged form, which consists of nothing else.
    const auto protons = [&](SubstanceIndex master) {
        double most = 0.0;
        for (const Holder &holder : holders[master]) {
            const Equilibrium *equilibrium = definition(database, holder.substance);
            if (equilibrium == nullptr || all[holder.substance].charge != 0 || !hydrogen_ion) {
                continue;
            }
            const bool nothing_else =
                std::ranges::all_of(equilibrium->reaction, [&](const ReactionTerm &term) {
                    return term.substance == holder.substance || term.substance == master ||
                           term.substance == *hydrogen_ion || term.substance == water_index;
                });
            if (nothing_else) {
                most = std::max(most, coefficient(equilibrium->reaction, *hydrogen_ion) /
                                          coefficient(equilibrium->reaction, master));
            }
        }
        return most;
    };

    Contents trial(database);
    Speciation speciation(solver);
    for (const Equilibrium &equilibrium : database.equilibria()) {
        if (all[equilibrium.defines].form != SubstanceForm::solid) {
            continue;
        }
        SlowSolid entry;
        entry.solid = equilibrium.defines;
        entry.equilibrium = &equilibrium;
        const double own = -coefficient(equilibrium.reaction, entry.solid);
        double ions = 0.0;
        for (const ReactionTerm &term : equilibrium.reaction) {
            if (is_dissolved(term.substance) && term.coefficient / own > 0.0) {
                ions += term.coefficient / own;
            }
            if (hydrogen_ion && term.substance == *hydrogen_ion) {
                entry.hydrogen -= term.coefficient / own;
            } else if (is_dissolved(term.substance) && term.coefficient / own > 0.0) {
                entry.hydrogen += term.coefficient / own * protons(term.substance);
            }
        }
        entry.hydrogen = std::max(entry.hydrogen, 0.0);
        entry.ions = std::max(ions, 1.0);
        if (const auto &measured = all[entry.solid].solubility_mol_per_kg) {
            entry.solubility_mol_per_kg = *measured;
        } else {
            // Shake 5 mol with 1 kg of water.
            trial.clear();
            trial.set_temperature_K(reference_temperature_K);
            trial.amounts()[water_index] = 1000.0 / all[water_index].molar_mass_g;
            trial.amounts()[entry.solid] = 5.0;
            if (solver.equilibrate_isothermal(trial, speciation) == SolveResult::solved) {
                entry.solubility_mol_per_kg = std::max(5.0 - trial.amount(entry.solid), 0.0);
            }
        }
        const auto &minerals = database.rates().minerals;
        const auto mineral = std::ranges::find(minerals, entry.solid, &MineralRate::solid);
        entry.mineral = mineral == minerals.end() ? nullptr : &*mineral;
        solids.push_back(entry);
    }

    find_salts_in_acid(database);
    find_curated_salts_in_acid(database);

    for (const CuratedReaction &curated : database.curated_reactions()) {
        if (!curated.needs("flame") || !oxygen_gas ||
            coefficient(curated.reaction, *oxygen_gas) >= 0.0) {
            continue;
        }
        Fuel entry;
        entry.reaction = &curated;
        for (const ReactionTerm &term : curated.reaction) {
            if (term.coefficient < 0.0 && term.substance != *oxygen_gas) {
                entry.fuel = term.substance;
                entry.fuel_count = -term.coefficient;
            }
        }
        const Rate &rate = curated.rate;
        if (rate.law == "ribbon" && rate.rate_constant_unit == "cm/s") {
            entry.law = BurnLaw::ribbon;
            entry.speed = rate.rate_constant * 0.01;
        } else if (rate.law == "premixed") {
            entry.law = BurnLaw::premixed;
        } else if (rate.law == "pool" && rate.rate_constant_unit == "cm/min") {
            entry.law = BurnLaw::pool;
            entry.speed = rate.rate_constant * 0.01 / 60.0;
        } else {
            continue;
        }
        fuels.push_back(entry);
    }
}

// The same acid-base rule as in water: sulfuric acid gives its first H+ to every anion of a weaker
// acid. Read off what the solid dissolves into, so table salt gives HCl(g) and washing soda CO2(g).
void ProcessTables::find_salts_in_acid(const Database &database) {
    const auto acid = database.find_substance("H2SO4(l)");
    const auto its_anion = database.find_substance("HSO4-(aq)");
    if (!acid || !its_anion || !hydrogen_ion || !database.rates().given) {
        return;
    }
    // What an ion becomes with all the H+ it can take: a gas, or else the dissolved form with the
    // most H+. Null for the ion of a strong acid.
    const auto protonated = [&](SubstanceIndex ion) {
        const Equilibrium *best = nullptr;
        double most = 0.0;
        for (const Equilibrium &equilibrium : database.equilibria()) {
            const Substance &made = database.substance(equilibrium.defines);
            const double own = -coefficient(equilibrium.reaction, equilibrium.defines);
            const double ions = coefficient(equilibrium.reaction, ion) / own;
            const double hydrogen = coefficient(equilibrium.reaction, *hydrogen_ion) / own;
            const bool nothing_else =
                std::ranges::all_of(equilibrium.reaction, [&](const ReactionTerm &term) {
                    return term.substance == equilibrium.defines || term.substance == ion ||
                           term.substance == *hydrogen_ion || term.substance == water_index;
                });
            if (ions != 1.0 || hydrogen <= 0.0 || !nothing_else ||
                (made.form != SubstanceForm::aqueous && made.form != SubstanceForm::gas)) {
                continue;
            }
            if (hydrogen > most || (hydrogen == most && made.form == SubstanceForm::gas)) {
                most = hydrogen;
                best = &equilibrium;
            }
        }
        return best;
    };
    for (const SlowSolid &solid : solids) {
        // An insoluble one covers itself with sulfate and is left alone.
        if (solid.solubility_mol_per_kg < least_soluble_mol_per_kg) {
            continue;
        }
        const std::vector<ReactionTerm> &apart = solid.equilibrium->reaction;
        const double own = -coefficient(apart, solid.solid);
        SaltInAcid entry{
            solid.solid, *acid, database.rates().salt_in_acid_m_per_s, {{solid.solid, -1.0}}};
        double hydrogen = -coefficient(apart, *hydrogen_ion) / own; // to be given by the acid
        bool drives_out = hydrogen > 0.0;                          // water, from a hydroxide
        const auto add = [&](SubstanceIndex substance, double count) {
            const auto same =
                std::ranges::find(entry.reaction, substance, &ReactionTerm::substance);
            if (same != entry.reaction.end()) {
                same->coefficient += count;
            } else {
                entry.reaction.push_back({substance, count});
            }
        };
        for (const ReactionTerm &term : apart) {
            if (term.substance == solid.solid || term.substance == *hydrogen_ion) {
                continue;
            }
            const double count = term.coefficient / own;
            const Equilibrium *with_hydrogen =
                database.substance(term.substance).charge < 0 ? protonated(term.substance)
                                                              : nullptr;
            if (with_hydrogen == nullptr) {
                add(term.substance, count);
                continue;
            }
            const double made = -coefficient(with_hydrogen->reaction, with_hydrogen->defines);
            add(with_hydrogen->defines, count);
            hydrogen += count * coefficient(with_hydrogen->reaction, *hydrogen_ion) / made;
            if (const double water = coefficient(with_hydrogen->reaction, water_index);
                water != 0.0) {
                add(water_index, -count * water / made);
            }
            drives_out = drives_out || with_hydrogen->defines != *its_anion;
        }
        if (!drives_out || hydrogen <= 0.0) {
            continue;
        }
        add(*acid, -hydrogen);
        add(*its_anion, hydrogen);
        std::erase_if(entry.reaction,
                      [](const ReactionTerm &term) { return term.coefficient == 0.0; });
        salts_in_acid.push_back(std::move(entry));
    }
}

// Where concentrated acid does more than drive out another acid, a Curated Reaction with the law
// "salt_in_acid" says what: it oxidizes iodide.
void ProcessTables::find_curated_salts_in_acid(const Database &database) {
    const auto acid = database.find_substance("H2SO4(l)");
    if (!acid || !database.rates().given) {
        return;
    }
    for (const CuratedReaction &curated : database.curated_reactions()) {
        if (curated.rate.law != "salt_in_acid" || curated.rate.rate_constant_unit != "m/s" ||
            coefficient(curated.reaction, *acid) >= 0.0) {
            continue;
        }
        const auto solid = std::ranges::find_if(curated.reaction, [&](const ReactionTerm &term) {
            return term.coefficient < 0.0 &&
                   database.substance(term.substance).form == SubstanceForm::solid;
        });
        if (solid == curated.reaction.end()) {
            continue;
        }
        const double own = -solid->coefficient;
        SaltInAcid entry{solid->substance, *acid, curated.rate.rate_constant, {}};
        for (const ReactionTerm &term : curated.reaction) {
            entry.reaction.push_back({term.substance, term.coefficient / own});
        }
        std::erase_if(salts_in_acid,
                      [&](const SaltInAcid &other) { return other.solid == entry.solid; });

        // The same reaction with the ions the solid dissolves into in its place.
        if (const Equilibrium *apart = definition(database, entry.solid)) {
            std::vector<ReactionTerm> dissolved;
            const auto add = [&](SubstanceIndex substance, double count) {
                const auto same =
                    std::ranges::find(dissolved, substance, &ReactionTerm::substance);
                if (same != dissolved.end()) {
                    same->coefficient += count;
                } else {
                    dissolved.push_back({substance, count});
                }
            };
            for (const ReactionTerm &term : entry.reaction) {
                if (term.substance != entry.solid) {
                    add(term.substance, term.coefficient);
                }
            }
            const double made = -coefficient(apart->reaction, entry.solid);
            for (const ReactionTerm &term : apart->reaction) {
                if (term.substance != entry.solid) {
                    add(term.substance, -term.coefficient / made);
                }
            }
            std::erase_if(dissolved, [](const ReactionTerm &term) {
                return std::abs(term.coefficient) < 1e-9;
            });
            const auto ion = std::ranges::find_if(dissolved, [&](const ReactionTerm &term) {
                return term.coefficient < 0.0 &&
                       database.substance(term.substance).charge < 0.0;
            });
            if (ion != dissolved.end()) {
                IonInAcid same{ion->substance, *acid, dissolved};
                for (ReactionTerm &term : same.reaction) {
                    term.coefficient /= -ion->coefficient;
                }
                ions_in_acid.push_back(std::move(same));
            }
        }
        salts_in_acid.push_back(std::move(entry));
    }
}

} // namespace chemlab::detail
