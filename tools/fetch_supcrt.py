"""Volume, heat capacity and enthalpy of formation of dissolved species, from the SUPCRT tables.

Shared by fetch_substances.py and fetch_equilibria.py. The tables follow from the equations of state of
Helgeson, Shock and others. They are read from the thermodynamic database of the program AqEquil, which
the laboratory that made most of them publishes under the MIT licence. What it does not have
is left out. All values are at 25 °C and zero ionic strength.

Some rows print no heat capacity, only the parameters of the equation of state that it follows from.
For those it is worked out here:

    Cp = c1 + c2 / (T - 228 K)^2 + omega * w

The factor w belongs to water, so it is the same for every species. The rows that print everything
give it, and they show that the equation reproduces what is printed.
"""

import csv
import functools
import re
import statistics
from collections import namedtuple

from fetch_common import composition, fetch_text, source, split_id

source("worm_aqequil", "G. Boyer, J. Robare, N. Park, T. Ely, E. Shock, WORM thermodynamic database, "
       "wrm_data_latest.csv in the Python package AqEquil", "https://github.com/worm-portal/AqEquil",
       "MIT, Copyright (c) 2026 Grayson Boyer, Jordyn Robare, Nuri Park, Tucker Ely, and Everett Shock",
       "From the group at Arizona State University that made the SUPCRT files slop98 and slop07. The "
       "layout, and by its own account part of the reference list, come from CHNOSZ. The note of a value "
       "names the paper as the file does, for example SH88 is Shock and Helgeson 1988, and SSWS97 is "
       "Shock, Sassani, Willis and Sverjensky 1997")

WORM = ("https://raw.githubusercontent.com/worm-portal/AqEquil/113068eb1a8ad4233c9d9119cd780389b55e6896/"
        "aqequil/databases/wrm_data_latest.csv", "worm/wrm_data_latest.csv")  # 2026-11-30
# In kJ/mol, J/(mol K) and cm3/mol; the volume is 18.0153 g/mol over 0.99705 g/cm3.
Species = namedtuple("Species", "enthalpy heat_capacity volume note")
WATER = Species(-285.830, 75.291, 18.07, "")

# The tables write some hydroxide complexes without the water that they were made from.
WITHOUT_WATER = {
    "Al(OH)2+(aq)": ("AlO+", 1), "Al(OH)3(aq)": ("HAlO2", 1), "Al(OH)4-(aq)": ("AlO2-", 2),
    "Pb(OH)2(aq)": ("PbO", 1), "Pb(OH)3-(aq)": ("HPbO2-", 1), "Fe(OH)2(aq)": ("FeO", 1),
    "Fe(OH)3-(aq)": ("HFeO2-", 1), "Fe(OH)2+(aq)": ("FeO+", 1), "Fe(OH)3(aq)": ("HFeO2", 1),
    "Fe(OH)4-(aq)": ("FeO2-", 2), "Cu(OH)2(aq)": ("CuO", 1), "Cu(OH)3-(aq)": ("HCuO2-", 1),
    "Cu(OH)4-2(aq)": ("CuO2-2", 2), "Zn(OH)2(aq)": ("ZnO", 1), "Zn(OH)3-(aq)": ("HZnO2-", 1),
    "Zn(OH)4-2(aq)": ("ZnO2-2", 2)}


def _made_of(formula):
    atoms, charge = composition(formula)
    return frozenset(atoms.items()), charge


def _number(row, field):
    return None if row[field] in ("", "NA") else float(row[field])


def _rows(files):
    for url, name in files:
        for row in csv.DictReader(fetch_text(url, name).splitlines()):
            # Leaves out solids, and groups of atoms, which have names such as "[-CH2-]".
            if row["state"] == "aq" and re.fullmatch(r"[A-Za-z0-9()+\-.]+", row["formula"]):
                yield row


def _heat_capacity_equation(rows):
    """A function that gives the heat capacity of a row at 25 °C, in the row's own unit, or None."""
    def without_omega(row):
        return _number(row, "c1.e") + _number(row, "c2.f") * 1e4 / (298.15 - 228.0) ** 2
    needed = ("c1.e", "c2.f", "omega.lambda")
    printed = [row for row in rows if None not in [_number(row, f) for f in ("Cp", *needed)]]
    water = statistics.median((_number(row, "Cp") - without_omega(row)) / _number(row, "omega.lambda")
                              for row in printed if abs(_number(row, "omega.lambda")) > 0.5)

    def heat_capacity(row):
        if None in [_number(row, field) for field in needed]:
            return None
        return without_omega(row) + _number(row, "omega.lambda") * water
    gaps = sorted(abs(heat_capacity(row) - _number(row, "Cp")) for row in printed)
    if gaps[len(gaps) * 9 // 10] > 1.0:
        raise ValueError("the equation of state does not reproduce the heat capacities in the table")
    return heat_capacity


@functools.cache
def _table(*files):
    rows, result = list(_rows(files)), {}
    from_equation = _heat_capacity_equation(rows)
    for row in rows:
        joules = 4.184 if row["E_units"] == "cal" else 1.0
        enthalpy, heat_capacity, note = _number(row, "H"), _number(row, "Cp"), f"Paper {row['ref1']}"
        if heat_capacity is None:
            heat_capacity = from_equation(row)
            if heat_capacity is not None:
                note += ", from the parameters of its equation of state"
        result.setdefault(_made_of(row["formula"]), Species(
            None if enthalpy is None else enthalpy * joules / 1000,
            None if heat_capacity is None else heat_capacity * joules, _number(row, "V"), note))
    return result


def _look_up(name, table):
    """The Species for the id of a dissolved Substance in one table. What is not known is None."""
    formula, waters = WITHOUT_WATER.get(name, (split_id(name)[0], 0))
    found = table.get(_made_of(split_id(name)[0])) if waters else None
    if found is None:
        found = table.get(_made_of(formula), Species(None, None, None, ""))
    else:
        waters = 0
    if not waters:
        return found
    return Species(*(None if value is None else value + waters * of_water
                     for value, of_water in zip(found[:3], WATER)),
                   f"{found.note}, for {formula}; {'one water' if waters == 1 else 'two waters'} "
                   "added")


def supcrt(name, field):
    """The value of one field of Species, its source and its note, or None."""
    if name == "H+(aq)":
        return 0.0, "worm_aqequil", "Zero by convention"
    found = _look_up(name, _table(WORM))
    if getattr(found, field) is None:
        return None
    return getattr(found, field), "worm_aqequil", found.note
