#!/usr/bin/env python3
"""Checks every file in data/ against docs/ARCHITECTURE.md. Exit code 1 means something is wrong.

    python3 tools/check_data.py              what is wrong, and a summary
    python3 tools/check_data.py --compare    also the whole comparison of constants with heat data

Besides the form of the files, it checks that the numbers agree with each other:

  * The constant of each equilibrium against the one that the enthalpies of formation and entropies
    give, and its enthalpy against theirs. A wrong sign or unit shows up here. Where the sources of a
    constant really differ, the entry needs a "note" that gives the other value.
  * Each electrode potential in the same way.
  * The pH of three buffers that NBS certified, worked out from the equilibria.
  * The constants of solids against their measured solubilities.
  * The constants of indicators against the pH at which people see them change color.
  * The heat of 22 solutions against measurements. The library gets it from the ion pairs in them, so
    this checks the enthalpies of ion pairs that have no heat data of their own.

Files that do not exist yet are left out. Only the standard library is needed.
"""

import json
import math
import re
import sys
from pathlib import Path

sys.dont_write_bytecode = True
from fetch_common import composition, display  # noqa: E402
from fetch_nbs_tables import solutions  # noqa: E402
from fetch_speciation import Speciation  # noqa: E402

DATA = Path(__file__).resolve().parent.parent / "data"
T = 298.15  # K
R = 8.314462618e-3  # kJ/(mol K)
FARADAY = 96.48533212  # kJ/(mol V)
ENTROPY_OF_ELECTRON = 130.684 / 2  # J/(mol K), half of H2(g), as the entropy of H+(aq) is 0

LOG10_K_TOLERANCE = 1.0
ENTHALPY_TOLERANCE = 5.0  # kJ/mol; moves a constant by 0.03 over 10 K
POTENTIAL_TOLERANCE = 0.02  # V
SOLUBILITY_TOLERANCE = 1.5  # powers of ten
HEAT_TOLERANCE = 3.0  # kJ/mol; 0.1 mol of a salt in 1 kg of water then gets 0.07 K too warm
MOL_PER_KG = 55.508  # of water

FORMS = {"solid": "s", "liquid": "l", "gas": "g", "aqueous": "aq"}
# Display names have subscript digits, so they do not look like ids.
SUBSTANCE_ID = re.compile(r"[A-Z(][!-~]*\((s|l|g|aq)\)")
# Fields with words for people, where something like "HCl(aq)" may be written that is not an id.
WORDS = {"name", "label", "display", "title", "text", "note", "objective", "background",
         "safety_note"}

ELEMENT_FIELDS = """number symbol name atomic_mass category group period block electron_configuration
    electronegativity atomic_radius_pm ionization_energy_eV electron_affinity_eV oxidation_states
    standard_state melting_point_K boiling_point_K density_g_cm3 year_discovered""".split()

# Fields that hold several numbers with one source.
SOURCED = ("activity", "absorptivity", "appearance", "transition_range", "vapor_pressure",
           "flammable_range")
EXPERIMENT_FIELDS = "id title objective background needs steps answers grading".split()

# Pressure units in kPa.
PRESSURE = {"kPa": 1.0, "bar": 100.0, "mmHg": 0.133322}


def says(note, value, off_by):
    """Whether a note has this number in it, off by at most so much."""
    return any(abs(float(n) - value) <= off_by for n in re.findall(r"-?\d+\.\d+", note or ""))


HAZARDS = ("fire", "toxic_gas", "splash", "thermal_runaway", "broken_glassware")
RESPONSES = ("extinguisher", "eyewash", "clean_up", "turn_off_heat", "ventilate")
# What the Hazard code fills in where a text has the word in braces.
PLACEHOLDERS = ("apparatus reagent gas effect ppm limit volume seconds place temperature start "
                "pressure difference").split()


def volume_below(profile, height):
    """The mL that a profile of [height, radius] in mm holds up to this height."""
    volume = 0.0
    for (h1, r1), (h2, r2) in zip(profile, profile[1:]):
        if h1 < h2 and h1 < height:
            top = min(h2, height)
            r = r1 + (r2 - r1) * (top - h1) / (h2 - h1)
            volume += math.pi / 3000 * (top - h1) * (r1 * r1 + r1 * r + r * r)
    return volume


def bare(value):
    """The number itself. In the files for students it may stand alone or have a unit and source."""
    return value.get("value") if isinstance(value, dict) else value


class Checker:
    def __init__(self):
        self.errors = []
        self.files = {}
        self.sources = {}
        self.used_sources = set()
        self.elements = {}
        self.substances = {}
        self.equilibria = {}
        self.comparisons = []
        self.buffers = []
        self.solubilities = []
        self.heats = []
        self.indicators = []
        self.marks = []

    def error(self, file, entry, message):
        self.errors.append(f"{file}: {entry + ': ' if entry else ''}{message}")

    # ---- Reading

    def read(self):
        def no_repeats(pairs):
            keys = [key for key, _ in pairs]
            if len(set(keys)) < len(keys):
                raise ValueError(f"a key appears twice in one object: {sorted(keys)}")
            return dict(pairs)

        known = set(READERS)
        for path in sorted(DATA.rglob("*.json")):
            name = path.relative_to(DATA).as_posix()
            if name not in known and not name.startswith("experiments/"):
                self.error(name, "", "this is not one of ChemLab's data files")
            else:
                try:
                    self.files[name] = json.loads(path.read_text(encoding="utf-8"),
                                                  object_pairs_hook=no_repeats)
                except ValueError as problem:
                    self.error(name, "", str(problem))
        for name in ("sources.json", "elements.json", "substances.json", "equilibria.json",
                     "half_reactions.json"):
            if name not in self.files:
                self.error(name, "", "the file is missing or cannot be read")
        for name, read in READERS.items():
            if name in self.files:
                read(self, name, self.files[name])
        self.read_experiments()
        for name, content in self.files.items():
            if name != "sources.json":
                self.check_references(name, "", content)

    def entries(self, file, content, key, id_key="id"):
        """The entries of a file, after checking that each has an id of its own."""
        entries = content.get(key) if isinstance(content, dict) else None
        if not isinstance(entries, list):
            self.error(file, "", f'it must be an object with a list "{key}"')
            return
        seen = set()
        for i, entry in enumerate(entries):
            name = entry.get(id_key) if isinstance(entry, dict) else None
            if not isinstance(name, str) or not name:
                self.error(file, f"entry {i + 1}", f"{id_key} is missing")
            elif name in seen:
                self.error(file, name, f"this {id_key} is used twice")
            else:
                seen.add(name)
                yield name, entry

    def check_references(self, file, entry, value):
        """Every source and every Substance that is mentioned must exist."""
        if isinstance(value, dict):
            entry = value.get("id", entry) if isinstance(value.get("id", entry), str) else entry
            if "source" in value:
                if value["source"] in self.sources:
                    self.used_sources.add(value["source"])
                else:
                    self.error(file, entry, f"source {value['source']!r} is not in sources.json")
            elif "value" in value and not isinstance(value["value"], str):  # not a formula
                self.error(file, entry, f"a value has no source: {value}")
            for key, part in value.items():
                self.check_mention(file, entry, key)
                if key not in WORDS:
                    self.check_references(file, entry, part)
        elif isinstance(value, list):
            for part in value:
                self.check_references(file, entry, part)
        elif isinstance(value, str):
            self.check_mention(file, entry, value)

    def check_mention(self, file, entry, text):
        if SUBSTANCE_ID.fullmatch(text) and text not in self.substances:
            self.error(file, entry, f"Substance {text} is not in substances.json")

    # ---- Values

    def number(self, file, entry, value, field, low, high):
        if isinstance(value, bool) or not isinstance(value, (int, float)):
            self.error(file, entry, f"{field} must be a number, not {value!r}")
        elif not low <= value <= high:
            self.error(file, entry, f"{field} is {value}, outside the range {low} to {high}")
        else:
            return value
        return None

    def quantity(self, file, entry, holder, field, units, low, high, required=False):
        """The number in {"value", "unit", "source"}, or None."""
        found = holder.get(field)
        if found is None:
            if required:
                self.error(file, entry, f"{field} is missing")
            return None
        if not isinstance(found, dict) or "value" not in found:
            self.error(file, entry, f'{field} must look like {{"value", "unit", "source"}}')
            return None
        extra = set(found) - {"value", "unit", "source", "note"}
        if extra:
            self.error(file, entry, f"{field} has unknown fields {sorted(extra)}")
        if units is None and "unit" in found:
            self.error(file, entry, f"{field} has no dimension, so it must not have a unit")
        elif units is not None and found.get("unit") not in units:
            self.error(file, entry, f"{field} is in {found.get('unit')!r}, not {' or '.join(units)}")
            return None
        return self.number(file, entry, found["value"], field, low, high)

    def span(self, file, entry, holder, field, highest):
        """Checks a range with the fields "lower" and "upper"."""
        if field in holder:
            low, high = (self.number(file, entry, holder[field].get(end), f"{field} {end}", 0,
                                     highest) for end in ("lower", "upper"))
            if None not in (low, high) and low >= high:
                self.error(file, entry, f"{field} must run from a lower to an upper number")

    def three(self, file, entry, value, field, high):
        if not isinstance(value, list) or len(value) != 3:
            self.error(file, entry, f"{field} must be three numbers, for red, green and blue")
        else:
            for part in value:
                self.number(file, entry, part, field, 0, high)

    # ---- The files

    def read_sources(self, file, content):
        self.sources = content.get("sources", {})
        for key, entry in self.sources.items():
            for field in ("title", "url", "licence", "retrieved", "note"):
                if not isinstance(entry.get(field), str):
                    self.error(file, key, f"{field} is missing")
                elif not entry[field] and field != "note":
                    self.error(file, key, f"{field} is empty")
            if not re.fullmatch(r"20\d\d-\d\d-\d\d", entry.get("retrieved", "")):
                self.error(file, key, "retrieved must be a date such as 2026-01-31")
            # Our own choices and estimates point to a document of the project.
            if not entry.get("url", "").startswith(("https://", "docs/")):
                self.error(file, key, "url must start with https:// or docs/")

    def read_elements(self, file, content):
        if "source" not in content:
            self.error(file, "", "source is missing")
        numbers = set()
        for symbol, entry in self.entries(file, content, "elements", "symbol"):
            for field in ELEMENT_FIELDS:
                if field not in entry:
                    self.error(file, symbol, f"{field} is missing; unknown is null")
            self.elements[symbol] = entry
            numbers.add(entry.get("number"))
            z = entry.get("number") or 0
            mass = self.number(file, symbol, entry.get("atomic_mass"), "atomic_mass", 1, 300)
            # From helium on there are 2.0 to 2.7 nucleons per proton.
            if mass and z > 1 and not 1.9 < mass / z < 2.7:
                self.error(file, symbol, f"atomic_mass {mass} does not fit number {z}")
            for field, low, high in (("electronegativity", 0.5, 4), ("atomic_radius_pm", 50, 400),
                                     ("ionization_energy_eV", 3, 25), ("melting_point_K", 0.5, 4200),
                                     ("electron_affinity_eV", -3, 4), ("boiling_point_K", 4, 6300),
                                     ("density_g_cm3", 1e-5, 30), ("group", 1, 18),
                                     ("period", 1, 7)):
                if entry.get(field) is not None:
                    self.number(file, symbol, entry[field], field, low, high)
        if numbers != set(range(1, 119)):
            self.error(file, "", "it must have the elements 1 to 118")

    def read_substances(self, file, content):
        for name, entry in self.entries(file, content, "substances"):
            self.substances[name] = entry
            form, charge = entry.get("form"), entry.get("charge")
            for field in ("name", "formula", "display"):
                if not isinstance(entry.get(field), str) or not entry[field]:
                    self.error(file, name, f"{field} is missing")
            if form not in FORMS or not isinstance(charge, int):
                self.error(file, name, "form or charge is missing or wrong")
                continue
            formula = entry.get("formula", "")
            sign = f"{charge:+d}".replace("+1", "+").replace("-1", "-") if abs(charge) == 1 else (
                f"{charge:+d}" if charge else "")
            if name != f"{formula}{sign}({FORMS[form]})":
                self.error(file, name, f"the id should be {formula}{sign}({FORMS[form]})")
            if charge and form != "aqueous":
                self.error(file, name, "only a dissolved Substance has a charge")
            atoms = entry.get("composition")
            if atoms != composition(formula)[0]:
                self.error(file, name, f"composition {atoms} does not match the formula")
            for symbol in atoms or {}:
                if symbol not in self.elements:
                    self.error(file, name, f"{symbol} is not in elements.json")
            if entry.get("display") != display(formula + sign, FORMS[form]):
                self.error(file, name, f"display should be {display(formula + sign, FORMS[form])}")

            for field in SOURCED:
                if field in entry and "source" not in entry[field]:
                    self.error(file, name, f"{field} has no source")
            dissolved, condensed = form == "aqueous", form in ("solid", "liquid")
            self.quantity(file, name, entry, "enthalpy_of_formation", ("kJ/mol",), -14000, 500)
            self.quantity(file, name, entry, "entropy", ("J/(mol K)",), -600 if dissolved else 5, 900)
            self.quantity(file, name, entry, "heat_capacity", ("J/(mol K)",),
                          -800 if dissolved else 5, 900)
            self.quantity(file, name, entry, "density", ("g/cm3",), 0.5, 20,
                          required=condensed and name != "H2O(l)")
            self.quantity(file, name, entry, "molar_volume", ("cm3/mol",), -60, 200)
            self.quantity(file, name, entry, "solubility", ("mol/kg",), 1e-6, 60)
            if not condensed and "density" in entry:
                self.error(file, name, "density is only for solids and liquids")
            if not dissolved:
                for field in ("molar_volume", "activity", "absorptivity", "transition_range"):
                    if field in entry:
                        self.error(file, name, f"{field} is only for dissolved Substances")
            if "activity" in entry:
                self.number(file, name, entry["activity"].get("a"), "activity a", 0, 12)
                self.number(file, name, entry["activity"].get("b"), "activity b", -0.5, 1)
            if "absorptivity" in entry:
                self.three(file, name, entry["absorptivity"].get("rgb"), "absorptivity", 200000)
                if entry["absorptivity"].get("unit") != "L/(mol cm)":
                    self.error(file, name, "absorptivity must be in L/(mol cm)")
            self.span(file, name, entry, "transition_range", 14)
            if "color" in entry:
                self.three(file, name, entry["color"], "color", 1)
            if form == "liquid" and name != "H2O(l)":
                if not isinstance(entry.get("miscible_with_water"), bool):
                    self.error(file, name, "miscible_with_water must be true or false")
            self.check_fire(file, name, entry)

    def check_fire(self, file, name, entry):
        flash = entry.get("flash_point")
        if flash:
            self.quantity(file, name, entry, "flash_point", ("°C", "K"),
                          *((-100, 300) if flash.get("unit") == "°C" else (170, 600)))
        self.span(file, name, entry, "flammable_range", 100)
        if "flammable_range" in entry and entry["flammable_range"].get("unit") != "%":
            self.error(file, name, "flammable_range must be in %")
        vapor = entry.get("vapor_pressure")
        if vapor:
            numbers = [vapor.get(k) for k in ("A", "B", "C", "min_K", "max_K")]
            if vapor.get("unit") not in PRESSURE or not all(
                    isinstance(n, (int, float)) for n in numbers):
                self.error(file, name, "vapor_pressure needs A, B, C, min_K, max_K and a unit")
                return
            a, b, c, low, high = numbers
            ends = [10 ** (a - b / (t + c)) * PRESSURE[vapor["unit"]] for t in (low, high)]
            # The ranges of these equations end near the boiling point.
            if not (low < high and 0.01 < ends[0] < ends[1] and 50 < ends[1] < 200):
                self.error(file, name, f"vapor_pressure gives {ends[0]:.3g} kPa at {low} K and "
                                       f"{ends[1]:.3g} kPa at {high} K")

    # ---- Reactions

    def check_balance(self, file, name, entry, electrons=False):
        """The reaction, if every Substance in it is known."""
        reaction = entry.get("reaction")
        if not isinstance(reaction, dict) or len(reaction) < 2:
            self.error(file, name, "reaction is missing")
            return None
        sums = {}
        for part, count in reaction.items():
            if isinstance(count, bool) or not isinstance(count, (int, float)) or count == 0:
                self.error(file, name, f"the number of {part} must not be {count!r}")
                return None
            if part == "e-":
                if not electrons:
                    self.error(file, name, "e- may only be used in half_reactions.json")
                sums["charge"] = sums.get("charge", 0) - count
                continue
            substance = self.substances.get(part, {})
            if not isinstance(substance.get("charge"), int) or not substance.get("composition"):
                return None  # reported already
            sums["charge"] = sums.get("charge", 0) + count * substance["charge"]
            for symbol, atoms in substance["composition"].items():
                sums[symbol] = sums.get(symbol, 0) + count * atoms
        off = {k: round(v, 6) for k, v in sums.items() if abs(v) > 1e-6}
        if off:
            self.error(file, name, f"the reaction does not balance; products minus reactants: {off}")
        return reaction

    def heat_data(self, reaction):
        """Enthalpy (kJ/mol) and entropy (J/(mol K)) of a reaction. None where a value is missing."""
        def total(field):
            result = 0.0
            for part, count in reaction.items():
                if part == "e-":
                    value = 0.0 if field == "enthalpy_of_formation" else ENTROPY_OF_ELECTRON
                else:
                    value = self.substances[part].get(field, {}).get("value")
                if value is None:
                    return None
                result += count * value
            return result
        return total("enthalpy_of_formation"), total("entropy")

    def read_equilibria(self, file, content):
        for name, entry in self.entries(file, content, "equilibria"):
            defined = entry.get("defines")
            if defined in self.equilibria:
                self.error(file, name, f"{defined} is defined twice")
            self.equilibria[defined] = entry
            reaction = self.check_balance(file, name, entry)
            if reaction is None:
                continue
            count = 1 if str(defined).endswith("(aq)") else -1
            if reaction.get(defined) != count:
                self.error(file, name, f"the reaction must have {count} of {defined}")
            log10_k = self.quantity(file, name, entry, "log10_k", None, -120, 120, required=True)
            enthalpy = self.quantity(file, name, entry, "enthalpy", ("kJ/mol",), -400, 400)
            self.quantity(file, name, entry, "relaxation_time", ("s",), 1e-3, 1e7)
            if not isinstance(entry.get("precipitates", True), bool):
                self.error(file, name, "precipitates must be true or false")
            if log10_k is not None:
                self.compare(file, name, entry, reaction, log10_k, enthalpy)
        for name, entry in self.equilibria.items():
            for part in entry.get("reaction", {}):
                if part != name and part in self.equilibria:
                    self.error(file, entry["id"], f"{part} is not a master Substance; it has an "
                                                  "equilibrium of its own")

    def compare(self, file, name, entry, reaction, log10_k, enthalpy):
        heat, entropy = self.heat_data(reaction)
        off_k = off_heat = None
        if heat is not None and entropy is not None:
            implied = -(heat - T * entropy / 1000) / (R * T * math.log(10))
            off_k = log10_k - implied
            if abs(off_k) > LOG10_K_TOLERANCE and not says(entry.get("note"), implied, 0.05):
                self.error(file, name, f"log10_k is {log10_k}, but enthalpies and entropies give "
                                       f"{implied:.2f}. Find out why, and give that number in a note")
        if heat is not None and enthalpy is not None:
            off_heat = enthalpy - heat
            if abs(off_heat) > ENTHALPY_TOLERANCE:
                self.error(file, name, f"enthalpy is {enthalpy} kJ/mol, but the enthalpies of "
                                       f"formation give {heat:.1f}, and the two must agree")
        self.comparisons.append((name, log10_k, off_k, enthalpy, off_heat))

    def read_half_reactions(self, file, content):
        for name, entry in self.entries(file, content, "half_reactions"):
            reaction = self.check_balance(file, name, entry, electrons=True)
            volts = self.quantity(file, name, entry, "standard_potential", ("V",), -3.1, 3.1,
                                  required=True)
            if reaction is None or volts is None:
                continue
            if reaction.get("e-", 0) >= 0:
                self.error(file, name, "it must be written as a reduction, with e- as a reactant")
                continue
            heat, entropy = self.heat_data(reaction)
            if heat is None:
                self.error(file, name, "a Substance in it has no enthalpy_of_formation")
            elif entropy is not None:
                implied = (heat - T * entropy / 1000) / (reaction["e-"] * FARADAY)
                if abs(volts - implied) > POTENTIAL_TOLERANCE and not says(
                        entry["standard_potential"].get("note"), implied, 0.002):
                    self.error(file, name, f"standard_potential is {volts} V, but enthalpies and "
                                           f"entropies give {implied:.3f} V. Find out why, and give "
                                           "that number in a note")

    def read_curated_reactions(self, file, content):
        for name, entry in self.entries(file, content, "curated_reactions"):
            reaction = self.check_balance(file, name, entry) or {}
            for part in reaction:
                if self.heat_data({part: 1})[0] is None:
                    self.error(file, name, f"{part} has no enthalpy_of_formation")
            rate = entry.get("rate")
            if not isinstance(rate, dict) or not isinstance(rate.get("law"), str):
                self.error(file, name, "rate needs a law")
                continue
            constant = rate.get("rate_constant", {})
            if not isinstance(constant, dict) or not constant.get("unit"):
                self.error(file, name, "rate_constant needs a value and a unit")
            else:
                self.number(file, name, constant.get("value"), "rate_constant", 1e-30, 1e30)
            self.quantity(file, name, rate, "activation_energy", ("kJ/mol",), 0, 500)

    # ---- What the students use

    def read_reagents(self, file, content):
        for name, entry in self.entries(file, content, "reagents"):
            for field in ("name", "label", "form", "unit", "shelf", "safety_note"):
                if not isinstance(entry.get(field), str) or not entry[field]:
                    self.error(file, name, f"{field} is missing")
            if not isinstance(entry.get("hazards"), list):
                self.error(file, name, "hazards must be a list, empty if there are none")
            spread = bare(entry.get("concentration_spread", 0))
            self.number(file, name, spread, "concentration_spread", 0, 0.5)
            if "density" in entry:
                self.number(file, name, bare(entry["density"]), "density", 0.5, 20)
            form = entry.get("form")
            if form not in ("solution", "solid", "liquid"):
                self.error(file, name, f"form cannot be {form!r}")
            elif entry.get("unit") != ("g" if form == "solid" else "mL"):
                self.error(file, name, f"unit cannot be {entry.get('unit')!r}")
            if form == "solution":
                charge = total = 0.0
                for part, amount in (entry.get("dissolved") or {}).items():
                    value = self.number(file, name, bare(amount), part, 1e-12, 30)
                    if value is not None and part in self.substances:
                        charge += value * self.substances[part]["charge"]
                        total += value * abs(self.substances[part]["charge"])
                if not entry.get("dissolved") and entry.get("dissolved") != {}:
                    self.error(file, name, "dissolved is missing")
                if abs(charge) > 1e-6 * total:
                    self.error(file, name, f"the charges add up to {charge:g} mol/L, not 0")
            elif entry.get("substance") not in self.substances:
                self.error(file, name, "substance is missing or unknown")
            elif self.substances[entry["substance"]]["form"] != form:
                self.error(file, name, f"{entry['substance']} is not a {form}")

    def read_apparatus(self, file, content):
        for name, entry in self.entries(file, content, "apparatus"):
            kinds = ("container", "instrument", "heat_source", "safety", "support")
            if entry.get("class") not in kinds:
                self.error(file, name, f"class must be one of {', '.join(kinds)}")
            if not isinstance(entry.get("name"), str):
                self.error(file, name, "name is missing")
            if "source" not in content and "source" not in entry:
                self.error(file, name, "neither the entry nor the file has a source")
            if entry.get("class") == "container":
                for field, low, high in (("mass_g", 0.1, 50000), ("capacity_mL", 0.1, 50000),
                                         ("wall_mm", 0.05, 50), ("loss_W_per_K", 1e-4, 100),
                                         ("wall_heat_capacity_J_per_K", 0.1, 50000)):
                    self.number(file, name, bare(entry.get(field)), field, low, high)
                self.check_profile(file, name, entry)
            marks = entry.get("graduations")
            if marks:
                low, high, step, _ = (
                    self.number(file, name, bare(marks.get(field)), f"graduations {field}", 0, 50000)
                    for field in ("from_mL", "to_mL", "step_mL", "tolerance_mL"))
                if None not in (low, high, step) and not 0 < step <= high - low:
                    self.error(file, name, "graduations must run up from from_mL to to_mL in steps")
                if marks.get("reads_from") not in ("bottom", "top"):
                    self.error(file, name, "graduations reads_from must be bottom or top")
                self.check_marks(file, name, entry, marks)
            if entry.get("class") == "instrument":
                self.check_instrument(file, name, entry.get("instrument"))

    def check_marks(self, file, name, entry, marks):
        """The inner profile must hold, up to the height of each printed mark, what the mark says.

        On a burette, which reads from the top, that is what is left below the mark.
        """
        profile = bare(entry.get("inner_profile_mm"))
        capacity, tolerance = bare(entry.get("capacity_mL")), bare(marks.get("tolerance_mL"))
        places = marks.get("marks_mm")
        if not isinstance(places, list) or not places or not all(
                isinstance(place, list) and len(place) == 2
                and all(isinstance(n, (int, float)) for n in place) for place in places):
            self.error(file, name, "graduations need marks_mm, a list of [mL on the mark, height]")
            return
        low, high = bare(marks.get("from_mL")), bare(marks.get("to_mL"))
        if high not in [mL for mL, _ in places]:
            self.error(file, name, f"marks_mm lacks the last mark, {high} mL")
        for mL, height in places:
            below = volume_below(profile, height)
            shown = capacity - below if marks.get("reads_from") == "top" else below
            if not low <= mL <= high:
                self.error(file, name, f"the mark {mL} mL is not between {low} and {high}")
            if not 0 < height <= profile[-1][0] or abs(shown - mL) > tolerance:
                self.error(file, name, f"at the {mL} mL mark, {height} mm up, the inner profile "
                                       f"makes {shown:.3f} mL; the tolerance is {tolerance} mL")
            self.marks.append((name, mL, shown - mL, tolerance))

    def check_instrument(self, file, name, instrument):
        if not isinstance(instrument, dict):
            self.error(file, name, "an instrument needs a block called instrument")
            return
        for field in ("resolution", "response_time_s", "stable_after_s"):
            self.number(file, name, instrument.get(field), field, 1e-6, 1000)
        self.number(file, name, instrument.get("noise"), "noise", 0, 1)
        if not any("drift" in field for field in instrument):
            self.error(file, name, "the instrument has no drift, not even 0")
        if not instrument.get("min", 0) < instrument.get("max", 0):
            self.error(file, name, "min must be below max")

    def read_hazards(self, file, content):
        """Every kind of Hazard needs thresholds, two levels, responses and Incident Reports."""
        kinds = {name: entry for name, entry in self.entries(file, content, "hazards")}
        for name in sorted(set(HAZARDS) ^ set(kinds)):
            self.error(file, name, "this kind of Hazard is missing or unknown")
        for name, entry in kinds.items():
            penalties = []
            for level in ("minor", "severe"):
                part = entry.get(level) or {}
                penalties.append(self.number(file, name, part.get("penalty"), f"{level} penalty",
                                             0, 100))
                if not part.get("when") or not part.get("text"):
                    self.error(file, name, f"{level} needs when and text")
            if None not in penalties and penalties[0] >= penalties[1]:
                self.error(file, name, "a severe Hazard must cost more than a minor one")
            if not entry.get("thresholds"):
                self.error(file, name, "thresholds are missing")
            responses = entry.get("responses") or []
            for response in responses:
                if response.get("action") not in RESPONSES or not response.get("text"):
                    self.error(file, name, f"not a response with a text: {response}")
            if {r.get("action") for r in responses} != set(RESPONSES):
                self.error(file, name, "say for each response whether it works")
            if not any(r.get("works") for r in responses):
                self.error(file, name, "no response works")
            causes = [report.get("cause") for report in entry.get("incident_reports") or []]
            if not causes or len(set(causes)) < len(causes):
                self.error(file, name, "incident_reports need a cause each, all different")
            for report in entry.get("incident_reports") or []:
                for field in ("title", "what_happened", "why", "correct_practice"):
                    if not report.get(field):
                        self.error(file, name, f"{report.get('cause')}: {field} is missing")
            for word in re.findall(r"{(\w*)}", json.dumps(entry, ensure_ascii=False)):
                if word not in PLACEHOLDERS:
                    self.error(file, name, f"nothing fills in {{{word}}}")
            for limit in entry["thresholds"].get("exposure_limits", []) if entry.get(
                    "thresholds") else []:
                if limit["substance"] not in self.substances:
                    self.error(file, name, f"{limit['substance']} is not a Substance")
                if not limit["minor_above"]["value"] < limit["severe_above"]["value"]:
                    self.error(file, name, f"{limit['substance']}: severe must be above minor")
        stock = {r.get("id") for r in self.files.get("reagents.json", {}).get("reagents", [])}
        for name, rule in self.entries(file, content, "rules"):
            for field in ("text", "source"):
                if not rule.get(field):
                    self.error(file, name, f"{field} is missing")
            self.number(file, name, rule.get("penalty"), "penalty", 0, 100)
            for reagent in rule.get("reagents", []):
                if reagent not in stock:
                    self.error(file, name, f"{reagent} is not a Reagent")

    def check_profile(self, file, name, entry):
        """The inside of a Container, from the bottom up, must hold what its capacity says."""
        profile = bare(entry.get("inner_profile_mm"))
        if not isinstance(profile, list) or len(profile) < 2 or not all(
                isinstance(point, list) and len(point) == 2
                and all(isinstance(n, (int, float)) and n >= 0 for n in point) for point in profile):
            self.error(file, name, "inner_profile_mm must be a list of [height, radius]")
            return
        pieces = list(zip(profile, profile[1:]))
        if profile[0][0] != 0 or any(low[0] > high[0] for low, high in pieces):
            self.error(file, name, "the heights in inner_profile_mm must start at 0 and not go down")
        brim = sum(math.pi / 3000 * (h2 - h1) * (r1 * r1 + r1 * r2 + r2 * r2)
                   for (h1, r1), (h2, r2) in pieces)
        capacity = bare(entry.get("capacity_mL"))
        # Four times too much would mean that the profile has diameters in it.
        if isinstance(capacity, (int, float)) and not capacity <= brim <= 3 * capacity:
            self.error(file, name, f"inner_profile_mm holds {brim:.4g} mL up to the rim, but "
                                   f"capacity_mL is {capacity}")

    def read_experiments(self):
        seen = set()
        for file, content in self.files.items():
            if file.startswith("experiments/"):
                content = content if isinstance(content, dict) else {}
                for field in EXPERIMENT_FIELDS:
                    if not content.get(field):
                        self.error(file, "", f"{field} is missing")
                if content.get("id") in seen:
                    self.error(file, "", f"the id {content['id']!r} is used by another experiment")
                seen.add(content.get("id"))

    # ---- Together

    def in_masters(self, name):
        """What a Substance is made of, in master Substances. Water is left out."""
        if name not in self.equilibria:
            return {name: 1}
        reaction = self.equilibria[name]["reaction"]
        times = -1 / reaction[name]
        return {m: times * c for m, c in reaction.items() if m not in (name, "H2O(l)")}

    def dissolve(self, made_of):
        """The equilibrium in 1 kg of water with these amounts of Substances in it."""
        species = {}
        for name, substance in self.substances.items():
            if substance["form"] == "aqueous":
                activity = substance.get("activity")
                log10_k = (self.equilibria[name]["log10_k"]["value"] if name in self.equilibria
                           else 0.0)
                species[name] = (self.in_masters(name), log10_k, substance["charge"],
                                 activity and (activity["a"], activity["b"]))
        totals = {"H+(aq)": 0.0}
        for name, amount in made_of.items():
            for master, count in self.in_masters(name).items():
                totals[master] = totals.get(master, 0.0) + count * amount
        return Speciation(species, totals, highest_strength=1)

    def check_buffers(self):
        """The pH values are from NBS Special Publication 260-53 (1977), at 25 °C."""
        for title, made_of, certified in (
                ("0.05 mol/kg potassium hydrogen phthalate", {"K+(aq)": .05, "C8H5O4-(aq)": .05},
                 4.004),
                ("0.025 mol/kg KH2PO4 and Na2HPO4",
                 {"K+(aq)": .025, "Na+(aq)": .05, "H2PO4-(aq)": .025, "HPO4-2(aq)": .025}, 6.863),
                ("0.025 mol/kg NaHCO3 and Na2CO3",
                 {"Na+(aq)": .075, "HCO3-(aq)": .025, "CO3-2(aq)": .025}, 10.014)):
            ph = self.dissolve(made_of).ph
            self.buffers.append((title, ph, certified))
            if abs(ph - certified) > 0.05:
                self.error("equilibria.json", "", f"{title} comes out at pH {ph:.3f}, but NBS "
                                                  f"certified {certified}")

    def check_solubilities(self):
        """At the measured solubility, the ion product must be the constant.

        Only solutions up to an ionic strength of 1 count. Above that the activity coefficients are
        wrong by more than the constants are.
        """
        for name, substance in self.substances.items():
            if "solubility" not in substance:
                continue
            if name not in self.equilibria:
                self.error("substances.json", name, "it has a solubility but no equilibrium")
                continue
            entry = self.equilibria[name]
            solution = self.dissolve({name: substance["solubility"]["value"]})
            if solution.strength <= 1:
                off = solution.log10_ion_product(entry["reaction"]) - entry["log10_k"]["value"]
                self.solubilities.append((name, off))
                if abs(off) > SOLUBILITY_TOLERANCE:
                    self.error("equilibria.json", entry["id"], f"log10_k is {-off:+.2f} away from "
                               "the ion product at the measured solubility")

    def heat_of_forming(self, name):
        """Enthalpy (kJ/mol) of a dissolved Substance from master species, as the library has it."""
        if name not in self.equilibria:
            return 0.0
        entry = self.equilibria[name]
        heat, _ = self.heat_data(entry["reaction"])
        return entry.get("enthalpy", {}).get("value", 0.0) if heat is None else heat

    def check_heats(self):
        """How much more heat a solution holds than its ions far apart in an endless amount of water.

        The library knows no other cause of it than ion pairs. A salt without any gets 0. If the
        library ever gets a heat of dilution, add it here, or the ion pairs count that heat twice.
        """
        for name, measured in solutions().items():
            amount = MOL_PER_KG / measured.water
            solution = self.dissolve({ion: n * amount for ion, n in measured.ions.items()})
            heat = sum(n * self.heat_of_forming(part) for part, n in solution.molality.items())
            heat = heat / amount - sum(n * self.heat_of_forming(ion)
                                       for ion, n in measured.ions.items())
            self.heats.append((name, heat, measured.heat))
            if abs(heat - measured.heat) > HEAT_TOLERANCE:
                self.error("equilibria.json", "", f"{name} in {measured.water} mol of water per mol "
                           f"holds {heat:+.1f} kJ/mol from its ion pairs. Measured are "
                           f"{measured.heat:+.1f}, so the enthalpy of a pair is wrong")

    def check_indicators(self):
        """The color turns where half of the indicator is in its base form."""
        for name, substance in self.substances.items():
            if "transition_range" not in substance:
                continue
            acids = [(-entry["reaction"]["H+(aq)"], entry["log10_k"]["value"])
                     for entry in self.equilibria.values() if name in entry["reaction"]]

            def acid_per_base(ph):
                return sum(10 ** (log10_k - protons * ph) for protons, log10_k in acids)
            lower, upper = (substance["transition_range"][end] for end in ("lower", "upper"))
            if not acid_per_base(lower) > 1 > acid_per_base(upper):
                self.error("substances.json", name, f"its acid forms per base form are "
                           f"{acid_per_base(lower):.3g} at pH {lower} and {acid_per_base(upper):.3g} "
                           f"at pH {upper}, so its color does not turn in between")
            self.indicators.append((name, acid_per_base(lower), acid_per_base(upper)))

    def report(self, everything):
        for name, content in self.files.items():
            lists = [v for v in content.values() if isinstance(v, (list, dict))] if isinstance(
                content, dict) else []
            print(f"{name:24} {max((len(v) for v in lists), default=1):4} entries")
        k = [c for c in self.comparisons if c[2] is not None]
        heat = [c for c in self.comparisons if c[4] is not None]
        print(f"\n{len(self.comparisons)} equilibria: {len(k)} constants and {len(heat)} enthalpies "
              "can be compared with the heat data of the Substances.")
        print(f"{sum(abs(c[2]) <= 0.3 for c in k)} constants agree within 0.3, "
              f"{sum(abs(c[2]) <= 1 for c in k)} within 1 power of ten; "
              f"{sum(abs(c[4]) <= 3 for c in heat)} enthalpies within 3 kJ/mol, "
              f"{sum(abs(c[4]) <= ENTHALPY_TOLERANCE for c in heat)} within "
              f"{ENTHALPY_TOLERANCE:g}.")
        for name, log10_k, off_k, enthalpy, off_heat in self.comparisons:
            if everything or abs(off_k or 0) > LOG10_K_TOLERANCE or (
                    abs(off_heat or 0) > ENTHALPY_TOLERANCE):
                print(f"  {name:24} log10_k {log10_k:9.3f}"
                      f" ({'not known' if off_k is None else format(off_k, '+.2f'):>9})"
                      f"   enthalpy {'-' if enthalpy is None else enthalpy:>8}"
                      f" ({'not known' if off_heat is None else format(off_heat, '+.1f'):>9})")
        for title, ph, certified in self.buffers:
            print(f"{title}: pH {ph:.3f}, certified {certified}")
        print("Constants against measured solubilities, in powers of ten: "
              + ", ".join(f"{name} {off:+.2f}" for name, off in self.solubilities))
        print("Heat of solutions in kJ/mol, measured in brackets: "
              + ", ".join(f"{name} {heat:+.1f} ({measured:+.1f})"
                          for name, heat, measured in self.heats))
        print("Acid forms per base form of the indicators, where the color starts and ends to turn: "
              + ", ".join(f"{name} {low:.2g} to {high:.2g}" for name, low, high in self.indicators))
        if self.marks:
            print(f"{len(self.marks)} marks on the glassware; the profile is off by at most "
                  f"{max(abs(off) / allowed for _, _, off, allowed in self.marks):.0%} of the "
                  "tolerance")
        unused = sorted(set(self.sources) - self.used_sources)
        if unused:
            print(f"sources that nothing cites: {', '.join(unused)}")
        print()
        for error in self.errors:
            print("ERROR", error)
        print(f"{len(self.errors)} errors" if self.errors else "Everything is in order.")


READERS = {
    "sources.json": Checker.read_sources,
    "elements.json": Checker.read_elements,
    "substances.json": Checker.read_substances,
    "equilibria.json": Checker.read_equilibria,
    "half_reactions.json": Checker.read_half_reactions,
    "curated_reactions.json": Checker.read_curated_reactions,
    "reagents.json": Checker.read_reagents,
    "apparatus.json": Checker.read_apparatus,
    "hazards.json": Checker.read_hazards,
}


def main():
    checker = Checker()
    checker.read()
    if not checker.errors:
        checker.check_buffers()
        checker.check_solubilities()
        checker.check_heats()
        checker.check_indicators()
    checker.report("--compare" in sys.argv[1:])
    sys.exit(1 if checker.errors else 0)


if __name__ == "__main__":
    main()
