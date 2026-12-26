#!/usr/bin/env python3
"""Writes data/elements.json: the 118 Elements of the periodic table.

    python3 tools/fetch_elements.py

Everything comes from PubChem's periodic table except the group, the period, two discovery years and
most atomic masses. PubChem rounds masses to their natural spread (lead is "207"), which is too
coarse for weighing a precipitate, so the conventional mass comes from Wikidata.
"""

import re
import sys

sys.dont_write_bytecode = True
from fetch_common import fetch_json, source, wikidata, write_data  # noqa: E402

source("pubchem_elements", "PubChem Periodic Table of Elements",
       "https://pubchem.ncbi.nlm.nih.gov/rest/pug/periodictable/JSON",
       "US government work (NIH/NLM), free to reuse",
       "Atomic radii are van der Waals radii")
source("wikidata_elements", "Wikidata, items that are an instance of chemical element (Q11344)",
       "https://www.wikidata.org/wiki/Q11344", "CC0 1.0",
       "Properties P2067 (mass), P361 (group and period) and P575 (time of discovery)")

NAMED_GROUPS = {"alkaline earth metal": 2, "halogens": 17, "noble gases": 18}
SAME_ISOTOPE = 0.3  # u; further apart, the two sources quote different isotopes of a short-lived one


def number(text):
    """A cell as a number, or None when it is empty."""
    if not text:
        return None
    value = float(text)
    return int(value) if value == int(value) and "." not in text else value


def group_of(symbol, labels):
    """The group, 1 to 18. Lanthanides and actinides other than Lu and Lr have none."""
    label = labels.get("groupLabel")
    if label is None or symbol in ("La", "Ac"):
        return None
    return NAMED_GROUPS.get(label) or int(label.removeprefix("group "))


def block_of(symbol, group):
    if group is None:
        return "f"
    if group <= 2 or symbol == "He":
        return "s"
    return "p" if group >= 13 else "d"


def main():
    table = fetch_json("https://pubchem.ncbi.nlm.nih.gov/rest/pug/periodictable/JSON",
                       "elements/pubchem.json")["Table"]
    columns = table["Columns"]["Column"]
    more = {row["sym"]: row for row in wikidata("""
        SELECT ?z ?sym ?item ?itemLabel ?groupLabel ?periodLabel ?mass WHERE {
          ?item wdt:P31 wd:Q11344; wdt:P1086 ?z; wdt:P246 ?sym.
          OPTIONAL { ?item wdt:P2067 ?mass }
          OPTIONAL { ?item wdt:P361 ?group. ?group wdt:P31 wd:Q83306 }
          OPTIONAL { ?item wdt:P361 ?period. ?period wdt:P31 wd:Q101843 }
          FILTER(?z <= 118)
          SERVICE wikibase:label { bd:serviceParam wikibase:language "en". }
        }""", "elements/wikidata.json")}
    # PubChem calls these two ancient. They were first isolated in the 19th century.
    isolated = {row["sym"]: int(row["when"][:4]) for row in wikidata("""
        SELECT ?sym ?when WHERE {
          VALUES ?sym { "Al" "Ca" }
          ?item wdt:P31 wd:Q11344; wdt:P246 ?sym; wdt:P575 ?when.
        }""", "elements/wikidata_discovery.json")}

    elements = []
    masses_from_pubchem = []
    for row in table["Row"]:
        cell = dict(zip(columns, row["Cell"]))
        symbol = cell["Symbol"]
        mass, conventional = number(cell["AtomicWeight"]), number(more[symbol]["mass"])
        if abs(mass - conventional) <= SAME_ISOTOPE:
            mass = conventional
        else:
            masses_from_pubchem.append(symbol)
        group = group_of(symbol, more[symbol])
        year = cell["YearDiscovered"]
        elements.append({
            "number": int(cell["AtomicNumber"]),
            "symbol": symbol,
            "name": cell["Name"],
            "atomic_mass": mass,
            "category": cell["GroupBlock"],
            "group": group,
            "period": int(more[symbol]["periodLabel"].removeprefix("period ")),
            "block": block_of(symbol, group),
            "electron_configuration": re.sub(r"\s*\((predicted|calculated)\)", "",
                                             cell["ElectronConfiguration"]),
            "electronegativity": number(cell["Electronegativity"]),
            "atomic_radius_pm": number(cell["AtomicRadius"]),
            "ionization_energy_eV": number(cell["IonizationEnergy"]),
            "electron_affinity_eV": number(cell["ElectronAffinity"]),
            "oxidation_states": [int(n) for n in re.findall(r"[+-]?\d+", cell["OxidationStates"])],
            "standard_state": cell["StandardState"].split()[-1].lower(),
            "melting_point_K": number(cell["MeltingPoint"]),
            "boiling_point_K": number(cell["BoilingPoint"]),
            "density_g_cm3": number(cell["Density"]),
            "year_discovered": isolated.get(symbol) or (int(year) if year.isdigit() else year),
        })

    write_data("elements.json", {
        "source": "pubchem_elements",
        "field_sources": {
            "atomic_mass": {"source": "wikidata_elements",
                            "note": "PubChem for " + ", ".join(masses_from_pubchem)
                                    + ", where the two quote different isotopes"},
            "group": {"source": "wikidata_elements",
                      "note": "La to Yb and Ac to No have none; Lu and Lr are in group 3"},
            "period": {"source": "wikidata_elements"},
            "block": {"source": "wikidata_elements", "note": "Follows from the group"},
            "year_discovered": {"source": "wikidata_elements",
                                "note": "For Al and Ca only, which PubChem calls ancient"},
            "electron_configuration": {
                "source": "pubchem_elements",
                "note": "Predicted, not measured, for Mt and heavier. So is the state of Ds to Og"},
        },
        "elements": elements,
    })


if __name__ == "__main__":
    main()
