#pragma once

// What the time steps need from the Database, looked up once.

#include "chemlab/database.h"
#include "chemlab/equilibrium.h"

#include <optional>
#include <vector>

namespace chemlab::detail {

// ln K = at 25 C + slope * (1 / 298.15 K - 1 / T), held between 0 and 100 C as in the solver.
struct VantHoff {
    double ln_k = 0.0;
    double slope_K = 0.0;
    double at(double temperature_K) const;
};

struct GasEntry {
    SubstanceIndex gas = 0;
    // The same molecule dissolved in water, and its concentration in mol/kg at 1 atm.
    std::optional<SubstanceIndex> molecule;
    VantHoff solubility;
    // For a gas that falls apart in water, such as HCl.
    const Equilibrium *equilibrium = nullptr;
    // The liquid it is the vapour of.
    std::optional<SubstanceIndex> liquid;
    double diffusion_m2_per_s = 0.0; // in air at 25 C
    double share_of_dry_air = 0.0;
    bool reacts = true; // false for a molecule that takes part in no equilibrium in water
    bool is_ordinary = false; // nitrogen, oxygen and water vapour
};

// A half-reaction whose oxidant is dissolved.
struct Oxidant {
    const HalfReaction *couple = nullptr;
    SubstanceIndex ion = 0;
    double ion_count = 1.0;
    bool is_hydrogen = false;
    VantHoff per_electron; // ln K of the reduction for one electron
};

struct Metal {
    SubstanceIndex solid = 0;
    const HalfReaction *couple = nullptr;
    double electrons = 0.0; // for one atom
    VantHoff per_electron;
    // How fast acid dissolves it. Without this it does so too slowly to see.
    const CuratedReaction *with_acid = nullptr;
    // The same for OH-, with a metal whose hydroxide dissolves in base.
    const CuratedReaction *with_base = nullptr;
    double skin_s = 0.0;      // how long the skin lasts in acid of 1 mol/L
    double skin_base_s = 0.0; // and in base
};

struct SlowSolid {
    SubstanceIndex solid = 0;
    const Equilibrium *equilibrium = nullptr;
    double ions = 1.0;                // dissolved particles from one unit
    double hydrogen = 0.0;            // H+ used up when one unit dissolves
    double solubility_mol_per_kg = 0.0; // in pure water at 25 C
    const MineralRate *mineral = nullptr;
};

// A solid that concentrated sulfuric acid turns into dissolved sulfate and a weaker or volatile
// acid, without any water. The coefficient of the solid is -1.
struct SaltInAcid {
    SubstanceIndex solid = 0;
    SubstanceIndex acid = 0; // the liquid
    double m_per_s = 0.0;    // see ProcessRates::salt_in_acid_m_per_s
    std::vector<ReactionTerm> reaction;
};

// The same for what has dissolved already. The coefficient of the ion is -1.
struct IonInAcid {
    SubstanceIndex ion = 0;
    SubstanceIndex acid = 0;
    std::vector<ReactionTerm> reaction;
};

enum class BurnLaw : std::uint8_t { ribbon, premixed, pool };

struct Fuel {
    const CuratedReaction *reaction = nullptr;
    SubstanceIndex fuel = 0;
    double fuel_count = 1.0;
    BurnLaw law = BurnLaw::pool;
    double speed = 0.0; // m/s: along the ribbon, or of the falling level
};

struct Holder {
    SubstanceIndex substance;
    double count; // of the master species in it
    const Equilibrium *definition; // null for the master species itself
};

struct ProcessTables {
    ProcessTables(const Database &database, EquilibriumSolver &solver);

    std::vector<GasEntry> gases;
    std::vector<Metal> metals;
    std::vector<Oxidant> oxidants;
    std::vector<SlowSolid> solids;
    std::vector<SaltInAcid> salts_in_acid;
    std::vector<IonInAcid> ions_in_acid; // of Curated Reactions only; the solver does the rest
    std::vector<Fuel> fuels;
    // By SubstanceIndex: the dissolved forms of a master species, itself first.
    std::vector<std::vector<Holder>> holders;
    std::optional<SubstanceIndex> hydrogen_ion, hydroxide_ion, hydrogen_gas, oxygen_gas, water_vapour;

private:
    void find_salts_in_acid(const Database &database);
    void find_curated_salts_in_acid(const Database &database);
};

// How many of a Substance the reaction makes; negative when it uses them up.
double coefficient(const std::vector<ReactionTerm> &reaction, SubstanceIndex substance);

// Viscosity of liquid water at 0.1 MPa, IAPWS SR6-08(2011), equation 7, in Pa s.
double water_viscosity_Pa_s(double temperature_K);
// How much faster things diffuse in water than at 25 C: as T / viscosity.
double diffusion_factor(double temperature_K);

} // namespace chemlab::detail
