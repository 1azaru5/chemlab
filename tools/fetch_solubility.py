"""How much of each freely soluble solid dissolves in water at 25 °C, as measured.

Shared by fetch_substances.py, which writes the values as "solubility", and fetch_equilibria.py,
which works out a constant from some of them.

A solubility here is in mol of the formula unit per kg of water in the saturated solution. The water
that a hydrate brings along counts as part of that water.
"""

from collections import namedtuple

from fetch_common import DATA, PUBLIC_DOMAIN, composition, source

import json

source("seidell_1919", "A. Seidell, Solubilities of Inorganic and Organic Compounds, 2nd edition, "
       "Van Nostrand (1919)", "https://archive.org/details/2ndsolubilitieso00seiduoft",
       "Out of copyright", "The tables are in the order of the metals' names. Typed from the scanned "
       "book")
source("pubchem_hsdb", "Hazardous Substances Data Bank, US National Library of Medicine, as given by "
       "PubChem", "https://pubchem.ncbi.nlm.nih.gov/", PUBLIC_DOMAIN,
       "The note of each value has the PubChem compound number (CID)")
source("wikipedia_khp", "Potassium hydrogen phthalate, Wikipedia, which cites the data sheet of Merck "
       "Millipore", "https://en.wikipedia.org/w/index.php?title=Potassium_hydrogen_phthalate&"
       "oldid=1380038339", "CC BY-SA 4.0")

# Solid | grams | of | source | solid phase or remark
#   grams: "35.92" is per 100 g of water, "26.8%" per 100 g of solution, "80/L" per litre, which is
#   taken as per kg of water. "91.85@20 106.8@30" is two temperatures, read off in between at 25 °C.
TABLE = """
NaCl(s)            | 35.92               | NaCl      | seidell_1919 |
KCl(s)             | 35.5                | KCl       | seidell_1919 |
NH4Cl(s)           | 39.3                | NH4Cl     | seidell_1919 |
CaCl2(s)           | 84.0                | CaCl2     | seidell_1919 | Cameron, Bell and Robinson 1907. The solid under this solution is CaCl2:6H2O
BaCl2:2H2O(s)      | 37                  | BaCl2     | seidell_1919 |
FeCl3:6H2O(s)      | 91.85@20 106.8@30   | FeCl3     | seidell_1919 |
KI(s)              | 148                 | KI        | seidell_1919 |
AgNO3(s)           | 257                 | AgNO3     | seidell_1919 |
Pb(NO3)2(s)        | 60.6                | Pb(NO3)2  | seidell_1919 | Kremers. Mulder found 56.4 g
NaNO3(s)           | 47.6%               | NaNO3     | seidell_1919 |
KNO3(s)            | 38.448              | KNO3      | seidell_1919 | Armstrong and Eyre 1910
Ba(NO3)2(s)        | 10.4                | Ba(NO3)2  | seidell_1919 |
Na2SO4:10H2O(s)    | 28.0                | Na2SO4    | seidell_1919 |
K2SO4(s)           | 12.04               | K2SO4     | seidell_1919 |
(NH4)2SO4(s)       | 76.7                | (NH4)2SO4 | seidell_1919 |
MgSO4:7H2O(s)      | 26.8%               | MgSO4     | seidell_1919 |
ZnSO4:7H2O(s)      | 57.90               | ZnSO4     | seidell_1919 |
FeSO4:7H2O(s)      | 29.60               | FeSO4     | seidell_1919 |
CuSO4:5H2O(s)      | 22.7                | CuSO4     | seidell_1919 |
KAl(SO4)2:12H2O(s) | 7.23                | KAl(SO4)2 | seidell_1919 |
Na2CO3:10H2O(s)    | 28.3                | Na2CO3    | seidell_1919 | De Paepe 1911
NaHCO3(s)          | 10.1                | NaHCO3    | seidell_1919 | De Paepe 1911
Na2HPO4:12H2O(s)   | 12                  | Na2HPO4   | seidell_1919 |
NaOH(s)            | 109@20 119@30       | NaOH      | seidell_1919 | The solid under this solution is NaOH:H2O
Ba(OH)2:8H2O(s)    | 4.68                | Ba(OH)2   | seidell_1919 |
CH3COONa:3H2O(s)   | 46.5@20 54.5@30     | CH3COONa  | seidell_1919 |
CH3COOAg(s)        | 11.2/L              | CH3COOAg  | seidell_1919 |
C8H6O4(s)          | 6.965/L             | C8H6O4    | pubchem_hsdb | CID 1017
KC8H5O4(s)         | 80/L                | KC8H5O4   | wikipedia_khp | At 20 °C. No open measurement at 25 °C was found
"""

Solubility = namedtuple("Solubility", "mol_per_kg source note")


def masses():
    elements = json.loads((DATA / "elements.json").read_text(encoding="utf-8"))["elements"]
    return {e["symbol"]: e["atomic_mass"] for e in elements}


def molar_mass(formula, mass):
    return sum(count * mass[symbol] for symbol, count in composition(formula)[0].items())


def solubilities():
    """Every Solubility by the id of the solid."""
    mass = masses()
    result = {}
    for line in TABLE.strip().splitlines():
        name, grams, salt, key, remark = [cell.strip() for cell in line.split("|")]
        if "@" in grams:
            (g1, t1), (g2, t2) = [[float(n) for n in p.split("@")] for p in grams.split()]
            per_100 = g1 + (g2 - g1) * (25 - t1) / (t2 - t1)
            note = (f"Between {g1:g} g {salt} per 100 g water at {t1:g} °C and {g2:g} g at "
                    f"{t2:g} °C")
        elif grams.endswith("%"):
            share = float(grams[:-1])
            per_100 = 100 * share / (100 - share)
            note = f"{share:g} g {salt} per 100 g of saturated solution"
        elif grams.endswith("/L"):
            per_100 = float(grams[:-2]) / 10
            note = f"{grams[:-2]} g per litre, taken as per kg of water"
        else:
            per_100 = float(grams)
            note = f"{grams} g {salt} per 100 g water"
        result[name] = Solubility(float(f"{10 * per_100 / molar_mass(salt, mass):.4g}"), key,
                                  note + (f". {remark}" if remark else ""))
    # NBS Technical Note 270-8 gives KH2PO4 "in 31.18 H2O (saturated)" on page 65.
    result["KH2PO4(s)"] = Solubility(float(f"{1000 / 18.0153 / 31.18:.4g}"), "nbs_tn270",
                                     "Saturated at 31.18 mol of water per mol, page 8-65")
    return result


if __name__ == "__main__":
    for name, found in solubilities().items():
        print(f"{name:20} {found.mol_per_kg:8} mol/kg  {found.note}")
