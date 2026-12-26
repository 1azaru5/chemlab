#!/usr/bin/env python3
"""Writes data/substances.json: heat, density, colour, solubility and fire data of each Substance.

    python3 tools/fetch_substances.py

  * Enthalpies of formation, entropies and heat capacities: the NBS tables (Technical Notes 270); NASA for
    hexane.
  * Volumes of dissolved Substances, and the heat capacities that the NBS tables lack: the SUPCRT
    tables. For ion pairs that they do not have, the volume is worked out from phreeqc.dat.
  * Potassium hydrogen phthalate: densities measured by the National Bureau of Standards, and heat
    capacities in an archive of its successor NIST.
  * Heat capacities of some hydrates: a paper on magnesium sulfate, and a NASA handbook.
  * Densities of solids: molar volumes in USGS Bulletin 2131, crystal structures, or PubChem.
  * What a Substance looks like: descriptions that PubChem collects. A description is words, so the
    three numbers in "color" are chosen to match the words; they were not measured.
  * The pH at which an indicator changes color: the table on Wikipedia.

Where the table below quotes PubChem, the script looks up the provider's own text and stops if the
quoted word or number is not in it.
"""

import json
import math
import re
import statistics
import sys

sys.dont_write_bytecode = True
from fetch_catalogue import catalogue  # noqa: E402
from fetch_common import (PHREEQC_URL, PUBLIC_DOMAIN, SOURCES, USGS_NOTICE, composition,  # noqa: E402
                          display, fetch_json, fetch_text, quantity, source, split_charge,
                          split_id, write_data)
from fetch_equilibria import our_id  # noqa: E402
from fetch_nbs_tables import BULLETIN, NBS_SOURCE  # noqa: E402
from fetch_solubility import masses, molar_mass, solubilities  # noqa: E402
from fetch_spectra import absorptivity  # noqa: E402
from fetch_supcrt import supcrt  # noqa: E402

PUBCHEM = "https://pubchem.ncbi.nlm.nih.gov/"
PUBCHEM_NOTE = "As given by PubChem. The note of each value has the compound number (CID)"
source("cod", "Crystallography Open Database", "https://www.crystallography.net/cod/", "CC0 1.0",
       "Density = Z M / (N V), from the unit cell of the entry in the note")
source("handbook_mineralogy", "J. W. Anthony, R. A. Bideaux, K. W. Bladh, M. C. Nichols, Handbook of "
       "Mineralogy, Mineralogical Society of America", "https://www.handbookofmineralogy.org/",
       "Copyright Mineral Data Publishing, free to read; single facts are cited")
source("phreeqc_core10", "USGS PHREEQC database core10.dat", PHREEQC_URL + "core10.dat", USGS_NOTICE)
source("phreeqc_kinec", "PHREEQC database Kinec.v2.dat, as distributed by the USGS",
       PHREEQC_URL + "Kinec.v2.dat", USGS_NOTICE)
source("nasa_cea", "NASA Glenn thermodynamic data, thermo.inp of the program CEA",
       "https://github.com/nasa/cea/blob/main/data/thermo.inp", "Apache License 2.0")
source("epa_ap42", "US EPA, AP-42 chapter 7.1, Organic Liquid Storage Tanks, Table 7.1-3",
       "https://www.epa.gov/air-emissions-factors-and-quantification/ap-42-compilation-air-emissions-"
       "factors", PUBLIC_DOMAIN)
source("uscg_chris", "US Coast Guard, Chemical Hazards Response Information System (1999), sheets "
       "served by NOAA", "https://cameochemicals.noaa.gov/chris/", PUBLIC_DOMAIN,
       "The note of each value names the sheet")
source("atsdr_silver", "ATSDR, Toxicological Profile for Silver (1990)",
       "https://www.atsdr.cdc.gov/toxprofiles/tp146.pdf", PUBLIC_DOMAIN)
source("noaa_cameo", "CAMEO Chemicals, NOAA and US EPA", "https://cameochemicals.noaa.gov/",
       "Free of charge for the safe handling of chemicals; some data belongs to the organizations "
       "that provided it; single facts are cited", PUBCHEM_NOTE)
source("doe_pac", "Protective Action Criteria chemical database, US Department of Energy", PUBCHEM,
       PUBLIC_DOMAIN, PUBCHEM_NOTE)
source("ilo_icsc", "International Chemical Safety Cards, ILO and WHO", "https://chemicalsafety.ilo.org/",
       "CC BY 4.0", PUBCHEM_NOTE)
source("osha", "Occupational Chemical Database, US Occupational Safety and Health Administration",
       "https://www.osha.gov/chemicaldata", PUBLIC_DOMAIN, PUBCHEM_NOTE)
source("haz_map", "Haz-Map, Information on Hazardous Chemicals and Occupational Diseases",
       "https://haz-map.com/", "Copyright Haz-Map; single facts are cited", PUBCHEM_NOTE)

source("nbs_rp1690", "W. J. Hamer, G. D. Pinching, S. F. Acree, pH standards at various temperatures: "
       "aqueous solutions of acid potassium phthalate, J. Res. Natl. Bur. Stand. 36, 47 (1946)",
       "https://nvlpubs.nist.gov/nistpubs/jres/36/jresv36n1p47_A1b.pdf", PUBLIC_DOMAIN,
       "Table 7: measured densities of the solutions")
source("thermoml", "ThermoML/Data Archive, NIST Thermodynamics Research Center",
       "https://trc.nist.gov/ThermoML/", "NIST open licence, https://www.nist.gov/open/license",
       "Measurements from journal papers. The note of a value has the DOI of the paper")

source("nasa_cr_61363", "D. V. Hale, M. J. Hoover, M. J. O'Neill, Phase Change Materials Handbook, "
       "NASA CR-61363 (1971)", "https://ntrs.nasa.gov/citations/19720012306",
       "Contractor report that NASA marks as public use permitted",
       "Specific heats of salt hydrates. The note of a value has the page")
source("grevel_2012", "K.-D. Grevel and others, Experimentally determined standard thermodynamic "
       "properties of synthetic MgSO4:4H2O (starkeyite) and MgSO4:3H2O, Astrobiology 12, 1042 (2012)",
       "https://pmc.ncbi.nlm.nih.gov/articles/PMC3491617/", "Copyright Mary Ann Liebert, free to read; "
       "single facts are cited", "Table 4: heat capacities of the magnesium sulfate hydrates. For "
       "MgSO4:6H2O it gives 1 % more than the NBS tables")

source("wikipedia_indicators", "pH indicator, Wikipedia, version of 14 May 2026",
       "https://en.wikipedia.org/w/index.php?title=PH_indicator&oldid=1354116288", "CC BY-SA 4.0",
       "The table of transition ranges")

PROVIDERS = {"noaa_cameo": "CAMEO Chemicals", "doe_pac": "PAC Chemical Database",
             "ilo_icsc": "ILO-WHO International Chemical Safety Cards", "osha": "Occupational Safety",
             "haz_map": "Haz-Map", "pubchem_hsdb": "Hazardous Substances Data Bank"}

# Solid | density | color | appearance | where the words come from
#   density: "usgs V" molar volume in cm3/mol; "cod ENTRY V Z" unit cell in cubic ångström and
#   formula units in it; "handbook SHEET D"; "core10 PHASE" or "kinec PHASE" molar volume in that
#   file; a key of PROVIDERS, the PubChem number and the density.
#   where the words come from: a key of PROVIDERS, the PubChem number, and a word of the original.
SOLIDS = """
Mg(s)              | usgs 13.996 | .78 .78 .79 | silvery metal | noaa_cameo 5462224 silvery
Al(s)              | usgs 9.999  | .80 .81 .82 | silvery white metal | haz_map 5359268 silvery-white
Zn(s)              | usgs 9.162  | .62 .64 .67 | gray metal | noaa_cameo 23994 grayish
Fe(s)              | usgs 7.092  | .45 .45 .46 | gray, shiny metal | noaa_cameo 23925 gray
Pb(s)              | usgs 18.267 | .44 .46 .50 | dull bluish gray metal | noaa_cameo 5352425 gray
Cu(s)              | usgs 7.113  | .78 .44 .28 | reddish, shiny metal | noaa_cameo 23978 reddish
Ag(s)              | usgs 10.272 | .82 .82 .82 | silvery metal | noaa_cameo 23954 silvery
NaOH(s)            | doe_pac 14798 2.13 | .96 .96 .95 | white pellets | noaa_cameo 14798 white
MgO(s)             | usgs 11.25  | .97 .97 .96 | white powder | noaa_cameo 14792 white
Mg(OH)2(s)         | usgs 24.63  | .95 .95 .94 | white solid | haz_map 73981 white
Ca(OH)2(s)         | usgs 33.06  | .95 .95 .93 | white powder | noaa_cameo 6093208 white
Ba(OH)2:8H2O(s)    | doe_pac 17749109 2.18 | .95 .95 .95 | white crystals | haz_map 6093286 white
Al(OH)3(s)         | doe_pac 10176082 2.42 | .95 .95 .96 | white, bulky solid | haz_map 10176082 white
Zn(OH)2(s)         | cod 9015545 213.743 4 | .95 .95 .96 | white solid | haz_map 9812759 white
Fe(OH)2(s)         | doe_pac 10129897 3.4 | .74 .83 .74 | pale green solid | haz_map 10129897 green
Fe(OH)3(s)         | doe_pac 73964 3.65 | .55 .27 .11 | rust brown solid | handbook ferrihydrite
CuO(s)             | usgs 12.22  | .10 .09 .09 | black powder | haz_map 164827 black
Cu(OH)2(s)         | doe_pac 164826 3.368 | .37 .66 .80 | light blue, jelly-like solid | haz_map 164826 blue
Ag2O(s)            | cod 4318188 105.865 2 | .20 .16 .15 | dark gray to black solid | atsdr
Pb(OH)2(s)         | cod 2012740 565.01 3 | .95 .95 .94 | white solid | haz_map 9859601 white
NaCl(s)            | usgs 27.02  | .95 .95 .95 | white crystals | haz_map 5234 white
KCl(s)             | usgs 37.52  | .95 .95 .95 | white crystals | noaa_cameo 4873 white
NH4Cl(s)           | usgs 35.06  | .95 .95 .95 | white crystals | noaa_cameo 25517 white
CaCl2(s)           | usgs 50.75  | .94 .94 .92 | white granules | noaa_cameo 5284359 white
BaCl2:2H2O(s)      | noaa_cameo 5284346 3.097 | .95 .95 .95 | white crystals | noaa_cameo 5284346 white
FeCl3:6H2O(s)      | doe_pac 6093258 1.82 | .80 .52 .16 | brownish yellow to orange crystals | haz_map 6093258 orange
KI(s)              | doe_pac 4875 3.13 | .95 .95 .94 | white crystals | noaa_cameo 4875 white
AgCl(s)            | usgs 25.73  | .93 .93 .95 | white solid that darkens in light | haz_map 24561 white
AgI(s)             | usgs 41.30  | .93 .91 .62 | light yellow solid | haz_map 24563 yellow
PbCl2(s)           | usgs 47.09  | .95 .95 .95 | white crystals | noaa_cameo 24459 white
PbI2(s)            | doe_pac 24931 6.16 | .97 .82 .08 | bright yellow crystals | haz_map 24931 yellow
CuCl(s)            | usgs 23.92  | .93 .94 .91 | white solid | haz_map 62652 white
CuI(s)             | usgs 33.35  | .90 .86 .78 | white to brownish yellow solid | haz_map 6432705 brownish-yellow
I2(s)              | usgs 51.29  | .17 .13 .20 | violet black crystals with a metallic shine | noaa_cameo 807 violet-black
Cu2(OH)3Cl(s)      | cod 9007718 377.531 4 | .25 .62 .48 | green to blue-green solid | haz_map 11969527 green
Zn5(OH)8Cl2(s)     | handbook simonkolleite 3.292 | .95 .95 .95 | white solid, colorless as crystals | handbook simonkolleite
PbOHCl(s)          | cod 9008250 277.27 4 | | |
AgNO3(s)           | noaa_cameo 24470 4.35 | .95 .95 .95 | colorless or white crystals | noaa_cameo 24470 colorless
Pb(NO3)2(s)        | noaa_cameo 24924 4.53 | .95 .95 .95 | white crystals | noaa_cameo 24924 white
NaNO3(s)           | usgs 37.60  | .95 .95 .95 | white crystals | noaa_cameo 24268 white
KNO3(s)            | usgs 48.04  | .95 .95 .94 | white crystals | noaa_cameo 24434 white
Ba(NO3)2(s)        | usgs 80.58  | .95 .95 .95 | white crystals | noaa_cameo 24798 white
Na2SO4(s)          | usgs 53.33  | .95 .95 .95 | white powder | haz_map 24436 white
Na2SO4:10H2O(s)    | usgs 219.80 | | |
K2SO4(s)           | usgs 65.50  | .95 .95 .95 | white crystals | haz_map 24507 white
(NH4)2SO4(s)       | usgs 74.68  | .95 .95 .95 | white crystals | noaa_cameo 6097028 white
MgSO4:7H2O(s)      | usgs 146.80 | | |
CaSO4:2H2O(s)      | usgs 74.69  | .95 .95 .93 | white solid | haz_map 24928 white
BaSO4(s)           | usgs 52.10  | .96 .96 .95 | white powder | noaa_cameo 24414 white
ZnSO4:7H2O(s)      | usgs 145.80 | | |
FeSO4:7H2O(s)      | usgs 146.50 | .56 .78 .70 | blue-green crystals | haz_map 62662 blue-green
CuSO4:5H2O(s)      | usgs 108.97 | .10 .38 .78 | blue crystals | noaa_cameo 24463 blue
Ag2SO4(s)          | noaa_cameo 159865 5.45 | .92 .92 .92 | white to gray crystals | noaa_cameo 159865 white
PbSO4(s)           | usgs 47.95  | .95 .95 .95 | white crystals | noaa_cameo 24008 white
KAl(SO4)2:12H2O(s) | doe_pac 62667 1.757 | .95 .95 .95 | colorless or white crystals | haz_map 62667 colorless
Cu4(OH)6SO4(s)     | usgs 113.60 | .27 .65 .42 | green solid | handbook brochantite
Zn4(OH)6SO4(s)     | handbook namuwite 2.77 | | |
Na2CO3(s)          | usgs 41.60  | .95 .95 .95 | white powder | ilo_icsc 10340 white
Na2CO3:10H2O(s)    | core10 Natron | .95 .95 .96 | colorless crystals | haz_map 151402 colorless
NaHCO3(s)          | usgs 38.08  | .96 .96 .96 | white powder | noaa_cameo 516892 white
MgCO3:3H2O(s)      | usgs 75.47  | | |
CaCO3(s)           | usgs 36.93  | .96 .96 .95 | white powder | noaa_cameo 10112 white
BaCO3(s)           | usgs 45.81  | .95 .95 .95 | white powder | noaa_cameo 10563 white
ZnCO3(s)           | core10 Smithsonite | .95 .95 .95 | white powder | noaa_cameo 19005 white
FeCO3(s)           | usgs 29.38  | .88 .87 .83 | white to gray solid | haz_map 11248 white
Ag2CO3(s)          | doe_pac 92796 6.077 | .87 .83 .56 | light yellow solid that darkens in light | haz_map 92796 yellow
PbCO3(s)           | usgs 40.59  | .95 .95 .95 | colorless crystals, white as a powder | ilo_icsc 11727 colourless
Pb3(CO3)2(OH)2(s)  | cod 2012740 565.01 3 | .96 .96 .95 | white solid | haz_map 14834 white
Cu2CO3(OH)2(s)     | usgs 54.86  | .24 .60 .47 | green to blue-green solid | haz_map 25503 green
KH2PO4(s)          | ilo_icsc 516951 2.34 | .95 .95 .95 | colorless crystals or white powder | ilo_icsc 516951 white
Na2HPO4(s)         | cod 9012339 183.061 2 | .95 .95 .95 | white powder | noaa_cameo 24203 white
Na2HPO4:12H2O(s)   | cod 2106273 1545.04 4 | | |
MgHPO4:3H2O(s)     | cod 9007632 1091.11 8 | | |
Mg3(PO4)2:8H2O(s)  | handbook bobierrite 2.195 | .95 .95 .95 | white solid | handbook bobierrite
MgNH4PO4:6H2O(s)   | cod 9007674 479.206 2 | .95 .95 .95 | white solid | haz_map 178727 white
CaHPO4:2H2O(s)     | cod 1533075 497.74 4 | | |
Ca3(PO4)2(s)       | usgs 97.62  | .95 .95 .94 | white solid | noaa_cameo 24456 white
Ca5(PO4)3OH(s)     | usgs 159.60 | .95 .95 .94 | white solid | haz_map 14781 white
BaHPO4(s)          | doe_pac 6096957 4.16 | | |
AlPO4:2H2O(s)      | kinec Variscite | .95 .95 .95 | white solid | haz_map 64655 white
FePO4:2H2O(s)      | usgs 64.50  | .92 .89 .84 | white to light pink solid | haz_map 24861 white
Fe3(PO4)2:8H2O(s)  | cod 9012898 619.982 2 | .62 .69 .76 | grayish blue solid | haz_map 9863567 blue
Zn3(PO4)2:4H2O(s)  | cod 9011154 982.423 4 | .95 .95 .95 | white solid | haz_map 24519 white
Cu3(PO4)2(s)       | cod 1200002 140.7 1 | .42 .74 .76 | light blue to bluish green solid | haz_map 86469 blue
Ag3PO4(s)          | cod 2106404 216.432 2 | .92 .82 .25 | yellow solid | haz_map 159913 yellow
Pb3(PO4)2(s)       | cod 2102242 722.66 4 | .95 .95 .95 | white powder | noaa_cameo 24009 white
PbHPO4(s)          | cod 1539964 178.443 2 | | |
Pb5(PO4)3Cl(s)     | cod 9004201 633.623 2 | | |
Pb5(PO4)3OH(s)     | kinec Pyromorphite-OH | | |
KC8H5O4(s)         | cod 1511783 831.47 4 | .95 .95 .95 | colorless or white crystals | haz_map 23676735 white
C8H6O4(s)          | noaa_cameo 1017 1.593 | .95 .95 .95 | white crystals | noaa_cameo 1017 white
CH3COONa:3H2O(s)   | doe_pac 23665404 1.528 | .95 .95 .96 | clear, colorless crystals | haz_map 23665404 white
CH3COOAg(s)        | noaa_cameo 11246 3.26 | .94 .94 .94 | white crystals | noaa_cameo 11246 white
"""

# Said about the density of a solid, where the value is for a close relative.
DENSITY_NOTES = {
    "Pb(OH)2(s)": "No density of lead(II) hydroxide was found; this is the one of basic lead(II) "
                  "carbonate, Pb3(CO3)2(OH)2",
    "Zn5(OH)8Cl2(s)": "Of the mineral simonkolleite, which has one more water",
    "Zn4(OH)6SO4(s)": "Of the mineral namuwite, which has some copper in place of zinc and four more "
                      "waters",
}
# Molar mass of the crystal, where it is not the solid's own.
CRYSTAL_FORMULA = {"Pb(OH)2(s)": "Pb3(CO3)2(OH)2"}
FORMULA_IN_FILE = {"Pb5(PO4)3OH(s)": 1, "AlPO4:2H2O(s)": 1}

# The order in the file.
FIELDS = ("id", "name", "formula", "display", "form", "charge", "composition",
          "enthalpy_of_formation", "entropy", "heat_capacity", "density", "molar_volume", "activity",
          "absorptivity", "transition_range", "color", "appearance")

# The base form of each indicator, and its row in the table on Wikipedia.
INDICATORS = {"C20H12O4-2(aq)": "[[Phenolphthalein]] (first transition)",
              "C14H14N3O3S-(aq)": "[[Methyl orange]]",
              "C27H26Br2O5S-2(aq)": "[[Bromothymol blue]]"}

AVOGADRO = 0.602214076  # 1e24 per mol, so that cubic ångström become cm3
# Dissolved Substances whose volume comes from the PHREEQC databases although the SUPCRT tables have one.
# The databases rest on measured densities; for AlOH+2 the tables have only an estimate.
VOLUME_FROM = ("AlOH+2(aq)", "AlSO4+(aq)")
STRENGTH = 0.1  # mol/kg, the ionic strength at which PHREEQC's equation for volumes is evaluated

T = 298.15
# Where the NBS tables have nothing: J/(mol K) at 25 °C, or cal/(g K) with "per gram" behind it.
SOLID_HEAT_CAPACITIES = {
    "PbCl2(s)": (122.9 - 858.5 / math.sqrt(T), BULLETIN, "Cotunnite, 122.9 - 858.5 / T^0.5"),
    "FeCO3(s)": (257.4 - 0.0462 * T + 1523000 / T ** 2 - 3082 / math.sqrt(T), BULLETIN,
                 "Siderite, page 55, 257.4 - 0.0462 T + 1523000 / T^2 - 3082 / T^0.5"),
    "Al(OH)3(s)": (91.7, BULLETIN, "Of gibbsite, the crystalline form"),
    "MgSO4:7H2O(s)": (218.7748 + 0.7465 * T - 4883464 / T ** 2, "grevel_2012",
                      "Epsomite, 218.7748 + 0.7465 T - 4883464 / T^2"),
    "Ba(OH)2:8H2O(s)": (0.28, "nasa_cr_61363", "0.28 cal/(g K), page 5-73", "per gram"),
    "Na2HPO4:12H2O(s)": (0.404, "nasa_cr_61363", "0.404 cal/(g K) at 0 °C, page 5-69", "per gram")}

KHP_PAPER = "10.1021/je900759f"  # measured heat capacities of solid potassium hydrogen phthalate
KHP_MOLALITY, KHP_DENSITY = 0.1, 1.00616  # mol/kg and g/cm3 at 25 °C, table 7 of nbs_rp1690
WATER_DENSITY = 0.99705  # g/cm3 at 25 °C

LB_PER_FT3 = 0.45359237 / 0.3048 ** 3 / 1000  # in g/cm3
# Densities of saturated liquid at 75 and 80 °F in lb/ft3, and the flash point in °F, from CHRIS.
CHRIS = {"C2H5OH(l)": ("EAL", 49.040, 48.900, 55, 3.3, 19), "C6H14(l)": ("HXA", 40.910, 40.740, -7, 1.2, 7.7)}
CHRIS_GASES = {"H2(g)": ("HXX", 4.0, 75.0), "NH3(g)": ("AMA", 15.5, 27.0)}
# A, B, C for mmHg and °C, and the range in °F, from AP-42.
AP42 = {"C2H5OH(l)": (8.247, 1670.4, 232.96, 32, 173), "C6H14(l)": (6.878, 1171.5, 224.37, 55, 157)}

_views = {}


def provider_text(cid, key):
    """Everything that one provider says about a compound under "Experimental Properties"."""
    if cid not in _views:
        reply = fetch_json(f"{PUBCHEM}rest/pug_view/data/compound/{cid}/JSON"
                           "?heading=Experimental%20Properties", f"pubchem/view/{cid}.json")
        record = reply["Record"]
        names = {r["ReferenceNumber"]: r["SourceName"] for r in record.get("Reference", [])}
        lines = []

        def walk(section):
            for part in section.get("Section", []):
                walk(part)
            for item in section.get("Information", []):
                words = "; ".join(m["String"] for m in item["Value"].get("StringWithMarkup", []))
                cited = " ".join(item.get("Reference", []))
                # The CRC Handbook may not be used, not even through somebody else.
                if not re.search("CRC (Handbook|Press)", cited):
                    lines.append((names.get(item["ReferenceNumber"], ""), words))
        for section in record.get("Section", []):
            walk(section)
        _views[cid] = lines
    return "\n".join(words for name, words in _views[cid] if name.startswith(PROVIDERS[key]))


def quoted(name, key, cid, words):
    text = provider_text(cid, key)
    if words.lower() not in text.lower():
        raise ValueError(f"{name}: {PROVIDERS[key]} does not say {words!r} in PubChem CID {cid}:\n"
                         f"{text}")


def phase_volumes(file):
    """-Vm of every phase in a PHREEQC database, in cm3/mol."""
    volumes, phase = {}, None
    in_phases = False
    for line in fetch_text(PHREEQC_URL + file, f"phreeqc/{file}").splitlines():
        words = line.split("#")[0].split()
        if not words:
            continue
        if re.fullmatch("[A-Z][A-Z_]{4,}", words[0]):
            in_phases = words[0] == "PHASES"
        elif in_phases and words[0].lower() == "-vm":
            volumes.setdefault(phase, float(words[1]))
        elif in_phases and not line[0].isspace() and "=" not in line:
            phase = words[0]
    return volumes


def species_numbers(file, option):
    """The numbers after an option such as -gamma or -Vm, for each dissolved species by our id."""
    found, name, section = {}, None, None
    for raw in fetch_text(PHREEQC_URL + file, f"phreeqc/{file}").splitlines():
        line = raw.split("#")[0].strip()
        if re.fullmatch("[A-Z][A-Z_]{4,}", line):
            section = line
        if section != "SOLUTION_SPECIES" or not line:
            continue
        for part in filter(None, (p.strip() for p in line.split(";"))):
            if " = " in part and not part.startswith("-"):
                product = re.split(r"\s\+\s", part.split("=")[1].strip())[0]
                name = our_id(re.match(r"^(?:\d*\.?\d*)\s*(.+)$", product).group(1))
            elif name and part.split()[0].lower() == option:
                found.setdefault(name, [float(n) for n in part.split()[1:]])
    return found


def volume(charge, vm=None, millero=None, strength=STRENGTH):
    """The volume that a mole of a dissolved species adds at 25 °C and 1 atm, in cm3/mol.

    As calc_vm() in PHREEQC's prep.cpp, at an ionic strength in mol/kg. The slopes that belong to
    water come from calc_dielectrics() and calc_rho_0() in its utilities.cpp.
    """
    t, pressure = 298.15, 1.01325  # K, bar
    density, compressibility = WATER_DENSITY, 4.517e-5  # of water, g/cm3 and 1/atm
    d1000 = 342.79 * math.exp(t * (-5.0866e-3 + 9.469e-7 * t))
    c = -2.0525 + 3115.9 / (t - 182.89)
    b = -8032.5 + 4.2142e6 / t + 2.1417 * t
    dielectric = d1000 + c * math.log((b + pressure) / (b + 1000))
    bjerrum = 1.671008e-3 / (dielectric * t)  # cm
    debye = math.sqrt(8 * math.pi * AVOGADRO * 1e24 * bjerrum * density / 1000)  # 1/cm
    slope = debye * bjerrum * 82.0597 * t * (c / (b + pressure) * 1.01325 / dielectric
                                             - compressibility / 3)
    root = math.sqrt(strength)
    if millero:
        m = millero + [0.0] * 6
        return (m[0] + 25 * m[1] + 625 * m[2] + charge ** 2 * 0.5 * slope * root
                + (m[3] + 25 * m[4] + 625 * m[5]) * strength)
    a1, a2, a3, a4, born, ion_size, i1, i2, i3 = (vm + [0.0] * 9)[:9]
    i4 = vm[9] if len(vm) > 9 else 1.0
    result = 41.84004 * (a1 * 0.1 + a2 * 100 / (2600 + pressure)
                         + (a3 + a4 * 1e4 / (2600 + pressure)) / (t - 228.0)
                         - born * 1e5 * c / (b + pressure) / dielectric ** 2)
    if charge:
        result += (charge ** 2 * 0.5 * slope * root / (1 + ion_size * debye * 1e-8 * root)
                   + (i1 + i2 / (t - 228.0) + i3 * (t - 228.0)) * strength ** i4)
    return result


def phthalate_volume(mass):
    """What a mole of hydrogen phthalate ions adds to the volume of its potassium salt solution."""
    salt = (1000 + KHP_MOLALITY * molar_mass("KC8H5O4", mass)) / KHP_DENSITY - 1000 / WATER_DENSITY
    return salt / KHP_MOLALITY - supcrt("K+(aq)", "volume")[0]


def phthalate_heat_capacity():
    """Of solid potassium hydrogen phthalate at 25 °C, on a line through the points within 20 K."""
    page = fetch_text(f"https://trc.nist.gov/ThermoML/{KHP_PAPER}.xml", "thermoml/je900759f.xml")
    table = page[page.index("<PureOrMixtureData>"):page.index("</PureOrMixtureData>")]
    assert "Molar heat capacity at constant pressure, J/K/mol" in table
    points = [(float(t) - 298.15, float(cp)) for t, cp in re.findall(
        r"<nVarValue>([\d.]+)</nVarValue>.*?<nPropValue>([\d.]+)</nPropValue>", table, re.S)]
    near = [point for point in points if abs(point[0]) < 20]
    return statistics.linear_regression(*zip(*near)).intercept


def nasa(name):
    """Enthalpy of formation, entropy and heat capacity at 298.15 K from NASA's polynomials."""
    lines = fetch_text("https://raw.githubusercontent.com/nasa/cea/"
                       "985fd33368b2334c4162a586c499e0ab41d12bd3/data/thermo.inp",
                       "nasa/thermo.inp").splitlines()
    at = next(i for i, line in enumerate(lines) if line.startswith(name))
    enthalpy = float(lines[at + 1].split()[-1]) / 1000
    numbers = [[float(n.replace("D", "E")) for n in re.findall(r"[-+ ]\d\.\d{9}D[+-]\d\d", line)]
               for line in lines[at + 3:at + 5]]
    a = numbers[0] + numbers[1][:2]
    b2 = numbers[1][-1]
    t, r = 298.15, 8.314510  # the gas constant these polynomials were made with
    heat = r * sum(c * t ** (i - 2) for i, c in enumerate(a))
    entropy = r * (-a[0] / (2 * t ** 2) - a[1] / t + a[2] * math.log(t) + a[3] * t
                   + a[4] * t ** 2 / 2 + a[5] * t ** 3 / 3 + a[6] * t ** 4 / 4 + b2)
    return enthalpy, entropy, heat


def water_vapor():
    """Antoine constants for kPa and kelvin, fitted to the table in OpenStax from 0 to 100 °C."""
    page = fetch_text("https://openstax.org/books/chemistry-2e/pages/e-water-properties",
                      "openstax/e.html")
    table = next(t for t in re.findall("<table.*?</table>", page, re.S) if "Vapor Pressure" in t)
    points = []
    for row in re.findall("<tr.*?</tr>", table, re.S)[1:]:
        cells = [re.sub("<[^>]+>|\\s", "", c) for c in re.findall("<t[dh].*?</t[dh]>", row, re.S)]
        points.append((float(cells[0]) + 273.15, math.log10(float(cells[2]) / 1000)))

    def fit(c):
        xs, ys = [1 / (t + c) for t, _ in points], [y for _, y in points]
        mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
        slope = (sum((x - mx) * (y - my) for x, y in zip(xs, ys))
                 / sum((x - mx) ** 2 for x in xs))
        a = my - slope * mx
        return max(abs(a + slope * x - y) for x, y in zip(xs, ys)), a, -slope, c
    worst, a, b, c = min(fit(-c / 100) for c in range(2000, 6000))
    return a, b, c, 10 ** worst - 1, points[0][0], points[-1][0]


def transition_range(row):
    """Between which pH values the eye sees an indicator change color."""
    page = fetch_text(SOURCES["wikipedia_indicators"]["url"] + "&action=raw",
                      "wikipedia/ph_indicator.txt")
    for part in page.split("\n|-\n"):
        cells = [line.split("|")[-1].strip() for line in part.splitlines()]
        if cells[0] == row:
            _, below, lower, upper, above = cells
            return {"lower": float(lower), "upper": float(upper), "source": "wikipedia_indicators",
                    "note": f"The pH from the first to the last change of color that the eye sees, "
                            f"from {below} to {above}"}
    raise ValueError(f"the table of indicators has no row {row!r}")


def solid_facts(mass):
    """Density, color and appearance of every solid."""
    volumes = {"core10": ("phreeqc_core10", phase_volumes("core10.dat")),
               "kinec": ("phreeqc_kinec", phase_volumes("Kinec.v2.dat"))}
    facts = {}
    for line in SOLIDS.strip().splitlines():
        name, density, color, looks, words_from = [cell.strip() for cell in line.split("|")]
        formula = CRYSTAL_FORMULA.get(name, split_id(name)[0])
        weight = molar_mass(formula, mass)
        kind, *rest = density.split()
        if kind == "usgs":
            key, value = BULLETIN, weight / float(rest[0])
            note = f"Molar volume {rest[0]} cm3/mol"
        elif kind == "cod":
            entry, cell, units = rest
            key, value = "cod", int(units) * weight / (AVOGADRO * float(cell))
            note = f"Entry {entry}: {units} formula units in {cell} cubic ångström"
        elif kind == "handbook":
            key, value, note = "handbook_mineralogy", float(rest[1]), f"Measured, {rest[0]}.pdf"
        elif kind in volumes:
            key, table = volumes[kind]
            value, note = weight / table[rest[0]], f"Molar volume {table[rest[0]]:g} cm3/mol"
        else:
            quoted(name, kind, rest[0], rest[1])
            key, value, note = kind, float(rest[1]), f"CID {rest[0]}"
        if name in DENSITY_NOTES:
            note += ". " + DENSITY_NOTES[name]
        fact = {"density": quantity(float(f"{value:.4g}"), "g/cm3", key, note)}
        if color:
            fact["color"] = [float(c) for c in color.split()]
            kind, *rest = words_from.split()
            if kind == "handbook":
                key, note = "handbook_mineralogy", f"{rest[0]}.pdf"
            elif kind == "atsdr":
                key, note = "atsdr_silver", "Page 2"
            else:
                quoted(name, kind, rest[0], rest[1])
                key, note = kind, f"CID {rest[0]}"
            fact["appearance"] = {"text": looks, "source": key, "note": note}
        facts[name] = fact
    return facts


def dissolved_facts(names, mass):
    """Volume, heat capacity, activity parameters and absorptivity of every dissolved Substance."""
    vm, millero = species_numbers("phreeqc.dat", "-vm"), species_numbers("phreeqc.dat", "-millero")
    del vm["FeSO4(aq)"]  # the file gives it the numbers of NH3, rounded
    del vm["ZnCl4-2(aq)"]  # 145 cm3/mol at zero ionic strength, out of line with the other chlorides
    gamma = species_numbers("phreeqc.dat", "-gamma")
    facts = {}
    for name in names:
        formula, form = split_id(name)
        if form != "aq":
            continue
        charge = composition(formula)[1]
        fact = facts[name] = {}
        found = None if name in VOLUME_FROM else supcrt(name, "volume")
        if found:
            fact["molar_volume"] = quantity(round(found[0], 2), "cm3/mol", *found[1:])
        elif name == "AlSO4+(aq)":
            fact["molar_volume"] = quantity(
                round(volume(charge, species_numbers("Kinec.v2.dat", "-vm")[name], strength=0), 2),
                "cm3/mol", "phreeqc_kinec")
        elif name in vm or name in millero:
            fact["molar_volume"] = quantity(
                round(volume(charge, vm.get(name), millero.get(name)), 2), "cm3/mol", "phreeqc",
                f"At an ionic strength of {STRENGTH}")
        elif name == "C8H5O4-(aq)":
            fact["molar_volume"] = quantity(
                round(phthalate_volume(mass), 1), "cm3/mol", "nbs_rp1690",
                f"From the density of a solution with {KHP_MOLALITY} mol of the potassium salt per kg "
                f"of water, {KHP_DENSITY} g/cm3, less the volume of K+")
        found = supcrt(name, "heat_capacity")
        if found:
            fact["heat_capacity"] = quantity(round(found[0], 1), "J/(mol K)", *found[1:])
        if any(gamma.get(name, [])):
            a, b = (gamma[name] + [0.0])[:2]
            fact["activity"] = {"a": a, "b": b, "source": "phreeqc"}
        color = absorptivity(name)
        if color:
            fact["absorptivity"] = color
        if name in INDICATORS:
            fact["transition_range"] = transition_range(INDICATORS[name])
    return facts


def main():
    mass = masses()
    names = catalogue()
    solids, dissolved = solid_facts(mass), dissolved_facts(names, mass)
    measured = solubilities()
    hexane = {"C6H14(l)": nasa("C6H14(L),n-hexa"), "C6H14(g)": nasa("C6H14,n-hexane")}
    substances = []
    for name, entry in names.items():
        formula, form = split_id(name)
        body, charge = split_charge(formula)
        atoms, _ = composition(formula)
        item = {"id": name, "name": entry.name, "formula": body, "display": display(formula, form),
                "form": {"s": "solid", "l": "liquid", "g": "gas", "aq": "aqueous"}[form],
                "charge": charge, "composition": atoms}
        if name in hexane:
            values, key = [round(v, 2) for v in hexane[name]], "nasa_cea"
        elif entry.row:
            row = entry.row
            values = [None if v is None else round(v * entry.share, 4)
                      for v in (row.dHf, row.S, row.Cp)]
            key = row.source
        else:
            values, key = [None] * 3, None
        for field, value, unit in zip(("enthalpy_of_formation", "entropy", "heat_capacity"), values,
                                      ("kJ/mol", "J/(mol K)", "J/(mol K)")):
            if value is not None:
                item[field] = quantity(int(value) if value == int(value) else value, unit, key,
                                       f"Page {entry.row.page}" if key == BULLETIN else None)
        if name in SOLID_HEAT_CAPACITIES and "heat_capacity" not in item:
            value, key, note, *per_gram = SOLID_HEAT_CAPACITIES[name]
            if per_gram:
                value *= 4.184 * molar_mass(split_id(name)[0], mass)
            item["heat_capacity"] = quantity(round(value, 1), "J/(mol K)", key, note)
        elif name == "KC8H5O4(s)":
            item["heat_capacity"] = quantity(round(phthalate_heat_capacity(), 1), "J/(mol K)",
                                             "thermoml", f"DOI {KHP_PAPER}")
        # The heat capacities of the NBS tables go first.
        item = solids.get(name, {}) | dissolved.get(name, {}) | item
        item = {field: item[field] for field in FIELDS if field in item}
        if name in measured:
            m = measured[name]
            item["solubility"] = quantity(m.mol_per_kg, "mol/kg", m.source, m.note)
        if name in CHRIS:
            sheet, at_75, at_80, flash, lower, upper = CHRIS[name]
            value = (at_75 + (at_80 - at_75) * (77 - 75) / 5) * LB_PER_FT3
            item["density"] = quantity(round(value, 4), "g/cm3", "uscg_chris",
                                       f"At 25 °C, from the values at 75 and 80 °F, {sheet}.pdf")
            a, b, c, low, high = AP42[name]
            item["vapor_pressure"] = {
                "A": a, "B": b, "C": round(c - 273.15, 2), "min_K": round((low - 32) / 1.8 + 273.15, 2),
                "max_K": round((high - 32) / 1.8 + 273.15, 2), "unit": "mmHg", "source": "epa_ap42",
                "note": "log10(p) = A - B / (T + C), with T in kelvin"}
            item["flash_point"] = quantity(round((flash - 32) / 1.8, 1), "°C", "uscg_chris",
                                           f"{flash} °F, closed cup, {sheet}.pdf")
            item["flammable_range"] = {"lower": lower, "upper": upper, "unit": "%",
                                       "source": "uscg_chris", "note": f"Volume in air, {sheet}.pdf"}
            item["miscible_with_water"] = name == "C2H5OH(l)"
        elif name in CHRIS_GASES:
            sheet, lower, upper = CHRIS_GASES[name]
            item["flammable_range"] = {"lower": lower, "upper": upper, "unit": "%",
                                       "source": "uscg_chris", "note": f"Volume in air, {sheet}.pdf"}
        elif name == "H2SO4(l)":
            quoted(name, "doe_pac", "1118", "1.8302")
            item["density"] = quantity(1.8302, "g/cm3", "doe_pac", "CID 1118, at 25 °C")
            item["miscible_with_water"] = True
        elif name == "H2O(l)":
            a, b, c, worst, low, high = water_vapor()
            item["vapor_pressure"] = {
                "A": round(a, 5), "B": round(b, 3), "C": round(c, 2), "min_K": low, "max_K": high,
                "unit": "kPa", "source": "openstax_chemistry",
                "note": "log10(p) = A - B / (T + C), with T in kelvin. Fitted to the table in appendix "
                        f"E, which it matches within {100 * worst:.1f} %"}
        substances.append(item)
    missing = [n for n in names if split_id(n)[1] == "s" and n not in solids]
    if missing:
        raise ValueError(f"no density for {missing}")
    write_data("substances.json", {"substances": substances}, also_used=["openstax_chemistry"])
    print(f"{len(substances)} Substances")
    for field in ("enthalpy_of_formation", "entropy", "heat_capacity", "molar_volume", "color"):
        kinds = ("aqueous",) if field == "molar_volume" else ("solid",) if field == "color" else (
            "solid", "liquid", "gas", "aqueous")
        without = [s["id"] for s in substances if s["form"] in kinds and field not in s]
        print(f"without {field}: {len(without)}: {' '.join(without)}")


if __name__ == "__main__":
    main()
