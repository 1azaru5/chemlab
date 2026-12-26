#pragma once

// The chemistry data as the simulation uses it: read once from the JSON text of the files in
// /data, checked against each other, and never changed afterwards.

#include "chemlab/inner_profile.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace chemlab {

// Position of a Substance in every per-Substance array. Small, and fixed for one Database.
// Files and saved Sessions use the id, such as "BaSO4(s)", never the index.
using SubstanceIndex = std::uint16_t;
// Water is always first, so H2O(l) is slot 0 of every Contents and of its aqueous Phase.
inline constexpr SubstanceIndex water_index = 0;

using ElementIndex = std::uint8_t;

// The kinds of Phase that one Container's Contents can have, at most one of each.
//
// A Substance belongs to one kind of Phase because of its form. The exception is a solid,
// which can lie on the bottom (settled) or float in the liquid (suspended).
enum class Phase : std::uint8_t {
    aqueous,   // water, everything dissolved in it, and liquids that mix with it
    organic,   // liquids that do not mix with water; they all mix with each other
    gas,       // the headspace
    settled,   // solids lying on the bottom
    suspended, // the same solids, floating in the liquid
};
inline constexpr std::size_t phase_count = 5;

// A run of slots in the amounts array of a Contents.
struct SlotRange {
    std::size_t first = 0;
    std::size_t count = 0;
};

// ---- What the files say ---------------------------------------------------------------

struct Source {
    std::string key, title, url, licence, retrieved, note;
};

// Unknown values are empty, never 0.
struct Element {
    int number = 0;
    std::string symbol, name;
    double atomic_mass = 0.0; // g/mol
    std::string category, block, electron_configuration, standard_state, year_discovered;
    std::optional<int> group, period;
    std::optional<double> electronegativity;
    std::optional<double> atomic_radius_pm;
    std::optional<double> ionization_energy_eV, electron_affinity_eV;
    std::vector<int> oxidation_states;
    std::optional<double> melting_point_K, boiling_point_K;
    std::optional<double> density_g_per_mL;
};

struct ElementCount {
    ElementIndex element;
    double count;
};

enum class SubstanceForm : std::uint8_t { solid, liquid, gas, aqueous };

// Parameters of the extended Debye-Huckel equation, as PHREEQC's "-gamma a b".
struct Activity {
    double a = 0.0;
    double b = 0.0;
};

// Antoine equation: log10(p / kPa) = a - b / (T / K + c), between the two temperatures.
struct VaporPressure {
    double a = 0.0, b = 0.0, c = 0.0;
    double min_K = 0.0, max_K = 0.0;
};

// Percent by volume in air.
struct FlammableRange {
    double lower_percent = 0.0;
    double upper_percent = 0.0;
};

// From the first to the last change of color of an indicator that the eye sees.
struct TransitionRange {
    double lower_pH = 0.0;
    double upper_pH = 0.0;
};

// One value for each of red, green and blue.
using Rgb = std::array<double, 3>;

// How much of a solid pure water dissolves.
struct MeasuredSolubility {
    double temperature_K;
    double mol_per_kg;
};

// Values the files leave out are empty here. SlotProperties holds what the simulation uses
// instead, and load_database lists every such case in its warnings.
struct Substance {
    std::string id;      // "BaSO4(s)"
    std::string name;    // "barium sulfate"
    std::string formula; // "BaSO4"
    std::string display; // "BaSO₄(s)"
    SubstanceForm form = SubstanceForm::solid;
    int charge = 0;
    std::vector<ElementCount> composition;
    double molar_mass_g = 0.0; // g/mol, added up from the Elements
    std::optional<double> enthalpy_of_formation_J; // J/mol at 298.15 K
    std::optional<double> entropy_J_per_K;         // J/(mol K)
    std::optional<double> heat_capacity_J_per_K;   // J/(mol K)
    std::optional<double> density_g_per_mL;        // solids and liquids
    std::optional<double> molar_volume_mL;         // aqueous: mL/mol, may be negative
    std::optional<Activity> activity;              // aqueous
    std::optional<Rgb> absorptivity;               // aqueous: decadic, L/(mol cm)
    std::optional<Rgb> color;                      // solids: sRGB, 0 to 1
    std::optional<double> grain_size_mm;           // solids: typical diameter
    std::optional<double> solubility_mol_per_kg;   // solids: measured, in pure water at 25 C
    // The same at other temperatures, from cold to hot and without the one at 25 C.
    std::vector<MeasuredSolubility> solubility_elsewhere;
    std::string appearance;                        // solids: in words, or empty
    std::optional<TransitionRange> transition_range; // the base form of an indicator
    std::optional<VaporPressure> vapor_pressure;
    std::optional<double> flash_point_K;
    std::optional<FlammableRange> flammable_range;
    bool miscible_with_water = true; // liquids
};

// Negative for a reactant, positive for a product.
struct ReactionTerm {
    SubstanceIndex substance;
    double coefficient;
};

// How a measured constant changes with temperature, in the form that PHREEQC uses:
// log10 K = a + b T + c / T + d log10 T + e / T^2 + f T^2, with T in kelvin.
struct ConstantCurve {
    std::array<double, 6> terms{};
    double least_K = 0.0, most_K = 0.0; // where it was measured

    double log10_k(double temperature_K) const;
};

// Defines one Substance in terms of master species, which no equilibrium defines.
struct Equilibrium {
    std::string id;
    SubstanceIndex defines = water_index;
    std::vector<ReactionTerm> reaction;
    // At 298.15 K, for the reaction as written. For a solid with a measured solubility the
    // EquilibriumSolver uses a constant that fits that instead.
    double log10_k = 0.0;
    // J per mole of the reaction as written: how log10_k changes with temperature. The heat
    // that a reaction gives off comes from SlotProperties::enthalpy_J.
    std::optional<double> enthalpy_J;
    // Where given, the change since 25 C follows this instead, as far as it was measured. The
    // value at 25 C is log10_k all the same.
    std::optional<ConstantCurve> curve;
    std::optional<double> relaxation_time_s; // empty: always at equilibrium
    // False for a solid that dissolves but does not form from solution while a student waits.
    bool precipitates = true;
};

// What two dissolved Substances do to each other in a strong solution. Above an ionic strength of
// 1 mol/kg, log10 of the activity coefficient of each rises by this times the molality of the
// other. See ActivityModel.
struct Interaction {
    SubstanceIndex first = 0, second = 0;
    double kg_per_mol = 0.0;       // at 25 C
    double per_inverse_K = 0.0;    // how much it changes with 1 / temperature, in kg K/mol
};

// What a strong solution as such does to a dissolved Substance, whatever is in it: log10 of its
// activity coefficient rises by (1 - 1/I) times this.
struct StrongSolutionShift {
    SubstanceIndex substance = 0;
    double log10_coefficient = 0.0;
};

// A measured property at a few points, joined by straight lines and constant beyond them.
struct MeasuredCurve {
    struct Point {
        double x, y;
    };
    std::vector<Point> points; // with rising x

    double at(double x) const;
};

// An acid in little water has more heat left in it than its ions at infinite dilution, and takes
// up more heat as it warms. Both are for one mol of the acid, see acid_mol(), and go by
// x = 1 / (1 + mol of water for each mol of it).
struct HeatOfDilution {
    SubstanceIndex hydrogen = 0, anion = 0;
    MeasuredCurve enthalpy_J;
    MeasuredCurve heat_capacity_J_per_K;
    // How much the heat of all the acid grows with one more mol of it in the same water.
    MeasuredCurve partial_J;

    // How much of the acid there is as its ions. With as much of one as of the other it is that
    // amount, and otherwise mostly what there is less of, so the acid in a solution of its salt
    // counts little. There is no measurement for such mixtures. One over the root mean
    // square of 1 / amount treats both ions alike and has no corner, which the equilibria need.
    static double acid_mol(double hydrogen_mol, double anion_mol);
    // x for the acid in a solution of these. By Young's rule each electrolyte in a mixture has the
    // heat it would have alone where there are as many ions for the same water. So all ions
    // count, by their charge, and not only the acid: a little of it in a nearly dry salt finds
    // no more water than in strong acid. If x went by the acid alone, more of it would make
    // more, and the ions would have two equilibria to jump between.
    static double x(double ions_mol, double water_mol);
    // How much the heat of all the acid grows with one more mol of H+ and of the anion, and
    // besides with every mol of charge on any ion, these two too. By this the activity of
    // each changes with the temperature: ln of its activity coefficient rises by it / R *
    // (1/T - 1/298.15 K). Between the points of the table it is only close to the slope of
    // enthalpy_J, because it has to be smooth. Any other division between them would let equilibria
    // move against the heat they give off, and warm up what they should cool.
    struct Growth {
        double hydrogen_J = 0.0, anion_J = 0.0, charge_J = 0.0;
    };
    Growth growth(double hydrogen_mol, double anion_mol, double ions_mol,
                  double water_mol) const;
};

// The measured pressure of water over a strong acid: log10 (p / kPa) = a - b / T.
struct WaterOverAcid {
    struct Point {
        double water_per_mol; // mol for each mol of the acid, falling
        double a, b;
    };
    SubstanceIndex acid = 0, hydrogen = 0, anion = 0;
    std::vector<Point> points;
};

// How much a solute that binds the water drives a gas out: log10 of the pressure of the gas rises
// by this much at a molality of the solute.
struct SaltingOutOfGas {
    SubstanceIndex gas = 0, solute = 0;
    MeasuredCurve log10_pressure;
};

// A reduction. The electrons are counted apart, because e- is not a Substance.
struct HalfReaction {
    std::string id;
    std::vector<ReactionTerm> reaction;
    double electrons = 0.0; // taken up, positive
    double standard_potential_V = 0.0;
};

struct Rate {
    std::string law;
    double rate_constant = 0.0; // in rate_constant_unit
    std::string rate_constant_unit;
    std::vector<ReactionTerm> orders; // here the coefficient is the order
    std::optional<double> activation_energy_J; // J/mol
    // How long an oxide skin protects the metal in acid or base of 1 mol/L. Shorter in stronger
    // ones.
    std::optional<double> induction_s;
};

struct CuratedReaction {
    std::string id;
    std::vector<ReactionTerm> reaction;
    Rate rate;
    std::vector<std::string> requirements; // such as "flame"
    double lost_as_smoke = 0.0;            // share of a solid product that drifts away
    std::optional<double> autoignition_K;
    std::optional<Rgb> flame_color;

    bool needs(std::string_view what) const;
};

// The pieces a solid comes in, which give it its surface.
struct Pieces {
    double size_mm = 0.0;    // diameter, or the thickness of a ribbon or sheet
    double area_factor = 6.0; // surface over volume, times the size: 6, 4 or 2
    // The surface falls as (what is left)^exponent: 2/3 for grains, 1/2 for wire, and 0 for a
    // ribbon or sheet, which only gets thinner.
    double shrink_exponent = 2.0 / 3.0;
};

// How fast a mineral dissolves far from equilibrium: neutral + acid * (activity of H+)^order.
struct MineralRate {
    SubstanceIndex solid = 0;
    double neutral_mol_per_m2_s = 0.0, neutral_activation_J = 0.0;
    double acid_mol_per_m2_s = 0.0, acid_activation_J = 0.0, acid_order = 0.0;
};

// The block `rates` in curated_reactions.json: how fast the slow steps go. All at 25 C.
struct ProcessRates {
    bool given = false; // false when the files have no such block; everything else is then 0
    double diffusion_m2_per_s = 0.0;
    double film_still_m = 0.0, film_stirred_m = 0.0; // liquid that sticks to a solid
    double precipitation_time_s = 0.0;
    double fresh_grain_mm = 0.0, digested_grain_mm = 0.0;
    double gas_transfer_still_m_per_s = 0.0, gas_transfer_stirred_m_per_s = 0.0;
    double bubble_time_s = 0.0;
    double salt_in_acid_m_per_s = 0.0; // see ProcessTables::salts_in_acid
    std::vector<MineralRate> minerals;
};

enum class ReagentForm : std::uint8_t { solution, solid, liquid };

struct DissolvedAmount {
    SubstanceIndex substance;
    double mol_per_L; // per litre of the solution
};

struct Reagent {
    std::string id, name, label, shelf, safety_note;
    std::vector<std::string> hazards;
    ReagentForm form = ReagentForm::solid;
    SubstanceIndex substance = water_index;    // solid and liquid
    std::vector<DissolvedAmount> dissolved;    // solution
    std::optional<double> density_g_per_mL;    // as printed on the label
    double concentration_spread = 0.0;         // relative; 0 when the label is exact

    // Solids are handed out in g, everything else in mL.
    bool measured_by_mass() const { return form == ReagentForm::solid; }
};

enum class ApparatusClass : std::uint8_t { container, instrument, heat_source, safety, support };

struct Graduations {
    double from_mL = 0.0, to_mL = 0.0, step_mL = 0.0, tolerance_mL = 0.0;
    bool reads_from_top = false; // a burette, where 0 is the top line
};

// What a heat source can do. Which of the last three groups is there says what kind it is.
struct HeatOutput {
    double max_power_W = 0.0;
    double max_temperature_K = 0.0;
    double time_constant_s = 0.0;
    bool open_flame = false;
    double efficiency = 1.0; // share of the power of a flame that reaches the glass
    // A plate with its own heat capacity, and how well it touches what stands on it.
    double plate_heat_capacity_J_per_K = 0.0, contact_W_per_K = 0.0;
    // Of an oven.
    double min_temperature_K = 0.0, default_temperature_K = 0.0, heat_transfer_W_per_m2_K = 0.0;

    bool is_plate() const { return plate_heat_capacity_J_per_K > 0.0; }
    bool is_oven() const { return heat_transfer_W_per_m2_K > 0.0; }
};

struct FumeHood {
    double face_velocity_m_per_s = 0.0;
    double capture_fraction = 0.0;
};

// How an instrument measures. Every number is in the unit it shows, except for times.
struct InstrumentData {
    std::string measures; // "mass", "pH", "temperature" or "pressure"
    std::string unit;
    double min = 0.0, max = 0.0;
    double resolution = 0.0;      // the last digit of the display
    double noise = 0.0;           // one standard deviation
    double accuracy = 0.0;        // largest constant error
    double linearity = 0.0;       // largest error between zero and full load
    double response_time_s = 0.0; // time constant
    double response_time_in_air_s = 0.0;
    double stable_after_s = 0.0;
    double drift_per_hour = 0.0; // of a balance, of its zero
    double span_drift_per_K = 0.0;
    double warm_object_error_per_K = 0.0;
    double uncalibrated_offset = 0.0;
    double uncalibrated_slope_min = 1.0, uncalibrated_slope_max = 1.0;
    double min_depth_mm = 0.0; // of liquid, for a probe
};

// A kind of Apparatus. The ones a student has taken out are Containers and other objects
// that refer to it.
struct Apparatus {
    std::string id, name, shape;
    ApparatusClass apparatus_class = ApparatusClass::support;
    double mass_g = 0.0;
    // The rest is for what can hold Contents: every Apparatus of class container, and any other
    // that the files give an inner profile, such as a pipette listed as an instrument. The
    // inner profile is present exactly for these.
    std::optional<InnerProfile> inner_profile;
    double capacity_mL = 0.0;
    double wall_mm = 0.0;
    std::optional<Graduations> graduations;
    double wall_heat_capacity_J_per_K = 0.0;
    double loss_W_per_K = 0.0;
    std::optional<double> max_thermal_shock_K;  // empty: does not crack
    std::optional<double> breaks_above_m_per_s; // empty: does not break
    bool has_lid = false; // keeps vapour in, but is not tight
    // Of what holds no Contents.
    std::array<double, 3> size_mm{}; // width, height, depth
    std::optional<HeatOutput> heat;
    std::optional<FumeHood> fume_hood;
    std::optional<InstrumentData> instrument;
    double full_flow_mL_per_s = 0.0; // of a burette or pipette; 0 when not given
    double drop_mL = 0.0;            // from the tip of a burette; 0 when not given
    std::vector<std::string> fits;   // the Containers that a delivery tube closes
};

// ---- What the simulation runs on ------------------------------------------------------

// One value for each slot of a Contents, in the same order, so that a total over a Phase or
// over everything is one run through two arrays. Values the files leave out are 0, except for
// enthalpies and the volumes of dissolved Substances, which come from their equilibria then.
struct SlotProperties {
    std::vector<double> molar_mass_g;          // g/mol
    std::vector<double> molar_volume_mL;       // mL/mol; 0 for water and gases
    std::vector<double> heat_capacity_J_per_K; // J/(mol K)
    // What it adds at the least, however little water is left; see Contents::heat_capacity_J_per_K.
    std::vector<double> least_heat_capacity_J_per_K;
    std::vector<double> enthalpy_J;            // of formation, J/mol at 298.15 K
    std::vector<double> charge;                // elementary charges
    std::vector<double> absolute_charge;       // the same without its sign
    std::array<std::vector<double>, 3> absorptivity; // red, green, blue; L/(mol cm)
    std::array<std::vector<double>, 3> color;        // red, green, blue; linear light, 0 to 1
    std::vector<double> scattering_cm2;              // light a suspended solid blocks, cm2/mol
};

struct DataFile {
    std::string name; // relative to /data: "substances.json", "experiments/titration.json"
    std::string text;
};

struct DataError {
    std::string file;
    std::string entry; // id of the entry, or empty when it is about the whole file
    std::string message;
};

// One line for each: "equilibria.json: barite: the reaction does not balance ..."
std::string describe(std::span<const DataError> errors);

class Database;

struct LoadedData {
    std::unique_ptr<const Database> database; // null when there are errors
    std::vector<DataError> errors;            // why the data was refused, all of it
    std::vector<DataError> warnings;          // values left out, and what is used instead
};

// Needs at least sources.json, elements.json and substances.json. hazards.json and the files
// in experiments/ are checked for syntax and sources but not read: that belongs to the code
// that uses them. Never throws.
LoadedData load_database(std::span<const DataFile> files);

namespace detail {
class DatabaseReader;
}

// Owned by whoever loaded it. Every Contents and Container keeps a pointer to it, so it must
// outlive them.
class Database {
public:
    std::span<const Source> sources() const { return sources_; }
    std::span<const Element> elements() const { return elements_; }
    // In the order of SubstanceIndex.
    std::span<const Substance> substances() const { return substances_; }
    std::span<const Equilibrium> equilibria() const { return equilibria_; }
    std::span<const Interaction> interactions() const { return interactions_; }
    std::span<const StrongSolutionShift> strong_solution_shifts() const {
        return strong_solution_shifts_;
    }
    std::span<const HeatOfDilution> heats_of_dilution() const { return heats_of_dilution_; }
    std::span<const WaterOverAcid> water_over_acids() const { return water_over_acids_; }
    std::span<const SaltingOutOfGas> salting_out_of_gases() const {
        return salting_out_of_gases_;
    }
    std::span<const HalfReaction> half_reactions() const { return half_reactions_; }
    std::span<const CuratedReaction> curated_reactions() const { return curated_reactions_; }
    std::span<const Reagent> reagents() const { return reagents_; }
    std::span<const Apparatus> apparatus() const { return apparatus_; }

    const Substance &substance(SubstanceIndex index) const { return substances_[index]; }

    // By id. These search, so look things up once and keep the result.
    std::optional<SubstanceIndex> find_substance(std::string_view id) const;
    const Reagent *find_reagent(std::string_view id) const;     // null when unknown
    const Apparatus *find_apparatus(std::string_view id) const; // null when unknown

    // Slots of the amounts array of a Contents. The first ones are the Substances themselves,
    // so slot == SubstanceIndex. After them, each solid has a second slot for the part of it
    // that is suspended.
    std::size_t slot_count() const { return by_slot_.molar_mass_g.size(); }
    SlotRange slots(Phase phase) const { return slots_[static_cast<std::size_t>(phase)]; }
    // The dissolved Substances only: the aqueous Phase without water and other liquids.
    SlotRange solutes() const { return solutes_; }
    std::size_t suspended_slot(SubstanceIndex solid) const {
        return solid + slots(Phase::settled).count;
    }
    const SlotProperties &by_slot() const { return by_slot_; }

    const ProcessRates &rates() const { return rates_; }
    // The pieces in which a solid is stocked, or the usual ones. Size 0 when no file says.
    const Pieces &pieces(SubstanceIndex solid) const {
        return pieces_[solid - slots(Phase::settled).first];
    }
    // m2 for one mol of a solid in such pieces, and as a fresh precipitate.
    double stocked_surface_m2(SubstanceIndex solid) const;
    double fresh_surface_m2(SubstanceIndex solid) const;

private:
    friend class detail::DatabaseReader;
    Database() = default;

    std::vector<Source> sources_;
    std::vector<Element> elements_;
    std::vector<Substance> substances_;
    std::vector<Equilibrium> equilibria_;
    std::vector<Interaction> interactions_;
    std::vector<StrongSolutionShift> strong_solution_shifts_;
    std::vector<HeatOfDilution> heats_of_dilution_;
    std::vector<WaterOverAcid> water_over_acids_;
    std::vector<SaltingOutOfGas> salting_out_of_gases_;
    std::vector<HalfReaction> half_reactions_;
    std::vector<CuratedReaction> curated_reactions_;
    std::vector<Reagent> reagents_;
    std::vector<Apparatus> apparatus_;
    std::map<std::string, SubstanceIndex, std::less<>> substance_by_id_;
    std::array<SlotRange, phase_count> slots_{};
    SlotRange solutes_{};
    SlotProperties by_slot_;
    ProcessRates rates_;
    std::vector<Pieces> pieces_; // by solid
};

} // namespace chemlab
