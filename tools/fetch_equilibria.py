#!/usr/bin/env python3
"""Writes data/equilibria.json: one reaction for each Substance that is not a master species.

    python3 tools/fetch_equilibria.py

The table below says where each constant comes from. The numbers are read from the PHREEQC
databases, or worked out from Gibbs energies in the NBS tables (Technical Notes 270), and rewritten
in master species: dissolved species as they form, solids and gases as they dissolve.

Three rules decided which database to use when several have a constant:
  * phreeqc.dat for the sulfates of Na, K, Mg, Ca and Zn, for NaCl, KCl and for hydrogen phosphate
    and hydrogen carbonate with Na and K. Its constants were fitted together with its activity
    coefficients, so they hold in salty water where the others drift away.
  * MINTEQA2 version 4 for most of the rest. Its constants are the critically chosen ones from
    NIST database 46.
  * wateq4f.dat, Thermoddem and the NBS tables where those two have nothing or are wrong.

The indicators are in none of them, so their constants come from papers. Four solids have no constant
there, or one that contradicts their solubility; theirs is worked out from the measured solubility.
The enthalpies of ion pairs were compared with the heat that the NBS tables give for solutions of the
salts, and taken from another database, or worked out from that heat, where they did not agree.
"""

import functools
import html
import math
import re
import sys
from collections import namedtuple

sys.dont_write_bytecode = True
from fetch_catalogue import catalogue  # noqa: E402
from fetch_common import (PHREEQC_URL, USGS_NOTICE, composition, fetch_text, quantity,  # noqa: E402
                          source, split_id, write_data)
from fetch_nbs_tables import NBS_SOURCE, solutions  # noqa: E402
from fetch_solubility import masses, molar_mass, solubilities  # noqa: E402
from fetch_speciation import Speciation, log10_activity_coefficient  # noqa: E402
import fetch_spectra  # noqa: E402,F401  (has the sources of the indicators)

T = 298.15
R = 8.31446261815324e-3  # kJ/(mol K)
RT_LN10 = R * T * math.log(10)

DATABASES = {
    "phreeqc": ("phreeqc.dat", "USGS PHREEQC database phreeqc.dat", ""),
    "minteq_v4": ("minteq.v4.dat", "EPA MINTEQA2 version 4 database, minteq.v4.dat, as distributed "
                  "with USGS PHREEQC", "Constants chosen by NIST (database 46), corrected to zero "
                  "ionic strength"),
    "wateq4f": ("wateq4f.dat", "USGS WATEQ4F database wateq4f.dat, as distributed with PHREEQC", ""),
    "thermoddem": ("PHREEQC_ThermoddemV1.10_15Dec2020.dat", "BRGM Thermoddem database version 1.10, "
                   "as distributed with USGS PHREEQC", "From the French geological survey, "
                   "https://thermoddem.brgm.fr/"),
}
for _key, (_file, _title, _note) in DATABASES.items():
    source(_key, _title, PHREEQC_URL + _file,
           USGS_NOTICE if _key != "thermoddem" else "Published by BRGM for free use with "
           "acknowledgement; distributed by the USGS under its User Rights Notice", _note)
source("prideaux_1917", "E. B. R. Prideaux, The Theory and Use of Indicators, D. Van Nostrand Company, "
       "New York (1917)", "https://archive.org/details/theoryuseofindic00prid",
       "Public domain in the United States, published there before 1931",
       "Methyl orange, page 146: K = 4.25 x 10^-4 at 25 °C, measured by H. T. Tizard, J. Chem. Soc. 97, "
       "2477 (1910)",
       retrieved="2026-12-25")
source("avdeef_2023", "A. Avdeef, Anomalous salting-out, self-association and pKa effects in the "
       "practically-insoluble bromothymol blue, ADMET and DMPK 11 (2023), doi:10.5599/admet.1822",
       "https://europepmc.org/article/PMC/PMC10567066", "CC BY 4.0")

# Where each measured pKa can be read, and the words there. The script stops if they are gone.
PKA_WORDS = {
    "tamura_1996": ("https://www.jstage.jst.go.jp/article/analsci1985/12/6/12_6_927/_article",
                    "tamura_1996.html", "pK1=9.05, and pK2=9.50"),
    "avdeef_2023": ("https://www.ebi.ac.uk/europepmc/webservices/rest/PMC10567066/fullTextXML",
                    "avdeef_2023.xml", "value of 7.12 at ionic strength, I = 0.1 M"),
    # The text layer has a raised decimal point as "*", and the powers of ten badly.
    "prideaux_1917": ("https://archive.org/download/theoryuseofindic00prid/theoryuseofindic00prid_djvu.txt",
                      "prideaux_1917.txt", "Tizard, 4*25 X 10-4"),
}

# Substance | database | name there | enthalpy | note
#   enthalpy: "db" from the same database, "nbs" from the enthalpies of formation in that
#   table, "DATABASE:NAME" from another database, "-" not known. "~ 4 Zn(OH)2(s)" is an estimate:
#   4 times the enthalpy of that reaction. "as HPO4-2(aq)" is for a step with no known enthalpy, here
#   the one from HPO4-2. It is taken as 0, as PHREEQC does, which leaves the enthalpy of HPO4-2.
#   "solution (NH4)2SO4" works it out from the heat of that salt in water, which is in
#   fetch_nbs_tables.py. A number is in kJ/mol and explained in the note.
#   A * after the Substance marks a solid that dissolves but does not form from solution in the
#   time a student has.
#   The database "pka:KEY" gives a measured pKa from the source KEY and the ionic strength it was
#   measured at; "solubility" takes the constant from the table in fetch_solubility.py.
SELECTION = """
# ---- Water, acids and bases
OH-(aq)            | minteq_v4  | OH-            | db
HSO4-(aq)          | minteq_v4  | HSO4-          | db
NH3(aq)            | minteq_v4  | NH3            | db
HCO3-(aq)          | minteq_v4  | HCO3-          | db
CO2(aq)            | phreeqc    | CO2            | db
HPO4-2(aq)         | minteq_v4  | HPO4-2         | nbs
H2PO4-(aq)         | minteq_v4  | H2PO4-         | nbs | With the enthalpies of the phosphate ions from heat data, the pH of the two NBS phosphate buffers changes by -0.0029 per °C. Measured is -0.0028 (Bates, J. Res. NBS 66A, 179, 1962)
H3PO4(aq)          | minteq_v4  | H3PO4          | nbs
CH3COOH(aq)        | minteq_v4  | H(Acetate)     | db
C8H5O4-(aq)        | minteq_v4  | H(Phthalate)-  | db
C8H6O4(aq)         | minteq_v4  | H2(Phthalate)  | db

# ---- Complexes with hydroxide
MgOH+(aq)          | minteq_v4  | MgOH+          | db
CaOH+(aq)          | minteq_v4  | CaOH+          | db
BaOH+(aq)          | minteq_v4  | BaOH+          | db
AlOH+2(aq)         | phreeqc    | AlOH+2         | db
Al(OH)2+(aq)       | phreeqc    | Al(OH)2+       | db
Al(OH)3(aq)        | phreeqc    | Al(OH)3        | db
Al(OH)4-(aq)       | phreeqc    | Al(OH)4-       | minteq_v4:Al(OH)4-
ZnOH+(aq)          | minteq_v4  | ZnOH+          | db
Zn(OH)2(aq)        | minteq_v4  | Zn(OH)2        | thermoddem:ZnO
Zn(OH)3-(aq)       | minteq_v4  | Zn(OH)3-       | thermoddem:HZnO2-
Zn(OH)4-2(aq)      | minteq_v4  | Zn(OH)4-2      | thermoddem:ZnO2-2
FeOH+(aq)          | phreeqc    | FeOH+          | db  | minteq.v4, WATEQ4F and Thermoddem agree within 0.1. The NBS tables give -6.77 together with their old value for Fe+2, and are not used
Fe(OH)2(aq)        | phreeqc    | Fe(OH)2        | db
Fe(OH)3-(aq)       | phreeqc    | Fe(OH)3-       | db
FeOH+2(aq)         | phreeqc    | FeOH+2         | db
Fe(OH)2+(aq)       | phreeqc    | Fe(OH)2+       | db
Fe(OH)3(aq)        | phreeqc    | Fe(OH)3        | db
Fe(OH)4-(aq)       | phreeqc    | Fe(OH)4-       | db
Fe2(OH)2+4(aq)     | phreeqc    | Fe2(OH)2+4     | db
CuOH+(aq)          | minteq_v4  | CuOH+          | db
Cu(OH)2(aq)        | minteq_v4  | Cu(OH)2        | thermoddem:CuO
Cu(OH)3-(aq)       | minteq_v4  | Cu(OH)3-       | thermoddem:HCuO2-
Cu(OH)4-2(aq)      | minteq_v4  | Cu(OH)4-2      | thermoddem:CuO2-2
Cu2(OH)2+2(aq)     | minteq_v4  | Cu2(OH)2+2     | db
AgOH(aq)           | minteq_v4  | AgOH           | thermoddem:AgOH
Ag(OH)2-(aq)       | minteq_v4  | Ag(OH)2-       | thermoddem:Ag(OH)2-
PbOH+(aq)          | minteq_v4  | PbOH+          | thermoddem:PbOH+
Pb(OH)2(aq)        | minteq_v4  | Pb(OH)2        | thermoddem:PbO
Pb(OH)3-(aq)       | minteq_v4  | Pb(OH)3-       | thermoddem:HPbO2-
Pb(OH)4-2(aq)      | minteq_v4  | Pb(OH)4-2      | thermoddem:Pb(OH)4-2

# ---- Complexes with ammonia
CuNH3+2(aq)        | nbs        | Cu+2 + NH4+ - H+       | nbs
Cu(NH3)2+2(aq)     | nbs        | Cu+2 + 2 NH4+ - 2 H+   | nbs
Cu(NH3)3+2(aq)     | nbs        | Cu+2 + 3 NH4+ - 3 H+   | nbs
Cu(NH3)4+2(aq)     | nbs        | Cu+2 + 4 NH4+ - 4 H+   | nbs
AgNH3+(aq)         | minteq_v4  | AgNH3+         | 32.4 | minteq.v4 gives an enthalpy of -72 kJ/mol. As for Ag(NH3)2+, the -52.2 kJ/mol of making NH4+ was added there with the wrong sign; it is corrected here
Ag(NH3)2+(aq)      | minteq_v4  | Ag(NH3)2+      | nbs | The enthalpy in minteq.v4, -160 kJ/mol, has the heat of making 2 NH4+ added with the wrong sign
Zn(NH3)4+2(aq)     | nbs        | Zn+2 + 4 NH4+ - 4 H+   | nbs
ZnNH3+2(aq)        | nbs        | Zn+2 + NH4+ - H+       | ~ 0.25 Zn(NH3)4+2(aq)
Zn(NH3)2+2(aq)     | nbs        | Zn+2 + 2 NH4+ - 2 H+   | ~ 0.5 Zn(NH3)4+2(aq)
Zn(NH3)3+2(aq)     | nbs        | Zn+2 + 3 NH4+ - 3 H+   | ~ 0.75 Zn(NH3)4+2(aq)

# ---- With sulfate
NaSO4-(aq)         | phreeqc    | NaSO4-         | db
KSO4-(aq)          | phreeqc    | KSO4-          | db
NH4SO4-(aq)        | phreeqc    | NH4SO4-        | solution (NH4)2SO4 | An apparent value, good only for a library without heat of dilution. phreeqc.dat's enthalpy of -6.33 gives (NH4)2SO4 in 500 mol of water -2.9 kJ/mol, where 1.75 were measured. In 100 mol of water this one gives 2.3 against 1.1
MgSO4(aq)          | phreeqc    | MgSO4          | minteq_v4:MgSO4 | Neither phreeqc.dat's enthalpy of 19.0 nor the 20.1 of the NBS row for this ion pair agrees with the heat that the NBS tables give for solutions of MgSO4. With this one they hold 3.1 kJ/mol in 500 mol of water and 3.4 in 100, where 4.1 and 5.5 were measured. The library has no heat of dilution of its own
Mg(SO4)2-2(aq)     | phreeqc    | Mg(SO4)2-2     | 5.4 | The enthalpy is the sum of the two steps in phreeqc.dat, 19.0 and -13.6
CaSO4(aq)          | phreeqc    | CaSO4          | minteq_v4:CaSO4 | With phreeqc.dat's enthalpy of 24.4, 17.2 mmol of gypsum would dissolve in 1 kg of water at 40 °C. Measured are 15.4 mmol/L (Hulett and Allen 1902, in Seidell 1919), and this enthalpy gives 15.5 mmol/kg. It is less good at 0 and 55 °C, with 14.0 and 16.1 against 12.9 and 14.8
ZnSO4(aq)          | phreeqc    | ZnSO4          | minteq_v4:ZnSO4 | Neither phreeqc.dat's enthalpy of 16.15 nor the 15.5 of the NBS row for this ion pair agrees with the heat that the NBS tables give for solutions of ZnSO4. With this one they hold 2.8 kJ/mol in 500 mol of water and 3.9 in 100, where 4.2 and 5.0 were measured. The library has no heat of dilution of its own
Zn(SO4)2-2(aq)     | phreeqc    | Zn(SO4)2-2     | db
CuSO4(aq)          | minteq_v4  | CuSO4          | db
FeSO4(aq)          | minteq_v4  | FeSO4          | db
FeSO4+(aq)         | minteq_v4  | FeSO4+         | db
Fe(SO4)2-(aq)      | minteq_v4  | Fe(SO4)2-      | db
AlSO4+(aq)         | minteq_v4  | AlSO4+         | phreeqc:AlSO4+ | With the enthalpies of 28 here and 11.9 for Al(SO4)2- from minteq.v4.dat, NH4Al(SO4)2 in 500 mol of water would hold 23.0 kJ/mol. Measured are 8.7 (NBS tables), and with this one it is 10.8. In 3500 mol of water it is still 10.0, against 3.2
Al(SO4)2-(aq)      | minteq_v4  | Al(SO4)2-      | phreeqc:Al(SO4)2-
AgSO4-(aq)         | minteq_v4  | AgSO4-         | db
PbSO4(aq)          | minteq_v4  | PbSO4          | thermoddem:PbSO4

# ---- With chloride, iodide and nitrate
ZnCl+(aq)          | minteq_v4  | ZnCl+          | db
ZnCl2(aq)          | minteq_v4  | ZnCl2          | db
ZnCl3-(aq)         | minteq_v4  | ZnCl3-         | db
ZnCl4-2(aq)        | minteq_v4  | ZnCl4-2        | db
CuCl+(aq)          | minteq_v4  | CuCl+          | db
CuCl2(aq)          | minteq_v4  | CuCl2          | db
CuCl2-(aq)         | minteq_v4  | CuCl2-         | db
FeCl+2(aq)         | minteq_v4  | FeCl+2         | db  | WATEQ4F and Thermoddem have nearly the same constant and enthalpy. The NBS tables give 35.4 kJ/mol, and are not used
FeCl2+(aq)         | minteq_v4  | FeCl2+         | thermoddem:FeCl2+
PbCl+(aq)          | minteq_v4  | PbCl+          | db
PbCl2(aq)          | minteq_v4  | PbCl2          | db
PbCl3-(aq)         | minteq_v4  | PbCl3-         | db
PbCl4-2(aq)        | minteq_v4  | PbCl4-2        | db
AgCl(aq)           | minteq_v4  | AgCl           | db
AgCl2-(aq)         | minteq_v4  | AgCl2-         | db
AgCl3-2(aq)        | minteq_v4  | AgCl3-2        | thermoddem:AgCl3-2
PbI+(aq)           | minteq_v4  | PbI+           | db
PbI2(aq)           | minteq_v4  | PbI2           | db
PbI3-(aq)          | nbs        | Pb+2 + 3 I-            | -
PbI4-2(aq)         | nbs        | Pb+2 + 4 I-            | -
AgI(aq)            | wateq4f    | AgI            | db
AgI2-(aq)          | wateq4f    | AgI2-          | db
AgI3-2(aq)         | wateq4f    | AgI3-2         | nbs
AgI4-3(aq)         | wateq4f    | AgI4-3         | db
I3-(aq)            | nbs        | I2 + I-                | nbs
PbNO3+(aq)         | minteq_v4  | PbNO3+         | solution Pb(NO3)2 | An apparent value, good only for a library without heat of dilution. minteq.v4.dat's enthalpy of 2 gives Pb(NO3)2 in 400 mol of water 0.9 kJ/mol, where -5.0 were measured. With this one its solubility from 0 to 40 °C, relative to 25 °C, is within 5 % of Mulder's measurements (in Seidell 1919)

# ---- With carbonate
NaHCO3(aq)         | phreeqc    | NaHCO3         | nbs | phreeqc.dat gives an enthalpy of -3.2 kJ/mol, which it fits to the solubility of calcite in NaCl. It is not used, because the heats of NaHCO3 solutions measured up to 1.4 mol/kg (NBS Technical Note 270-8, page 39) fall with the concentration, as the NBS value for the ion pair says, and do not rise
KHCO3(aq)          | phreeqc    | KHCO3          | db
MgCO3(aq)          | minteq_v4  | MgCO3          | db
MgHCO3+(aq)        | minteq_v4  | MgHCO3+        | db
CaCO3(aq)          | minteq_v4  | CaCO3          | db
CaHCO3+(aq)        | minteq_v4  | CaHCO3+        | db
BaCO3(aq)          | minteq_v4  | BaCO3          | db
BaHCO3+(aq)        | minteq_v4  | BaHCO3+        | db
ZnCO3(aq)          | minteq_v4  | ZnCO3          | -
ZnHCO3+(aq)        | minteq_v4  | ZnHCO3+        | thermoddem:ZnHCO3+
CuCO3(aq)          | minteq_v4  | CuCO3          | thermoddem:CuCO3
CuHCO3+(aq)        | minteq_v4  | CuHCO3+        | thermoddem:CuHCO3+
Cu(CO3)2-2(aq)     | minteq_v4  | Cu(CO3)2-2     | -
FeHCO3+(aq)        | minteq_v4  | FeHCO3+        | thermoddem:FeHCO3+
FeCO3(aq)          | phreeqc    | FeCO3          | thermoddem:FeCO3
PbCO3(aq)          | minteq_v4  | PbCO3          | thermoddem:Pb(CO3)
PbHCO3+(aq)        | minteq_v4  | PbHCO3+        | -
Pb(CO3)2-2(aq)     | minteq_v4  | Pb(CO3)2-2     | -

# ---- With phosphate
NaHPO4-(aq)        | phreeqc    | NaHPO4-        | as HPO4-2(aq)
KHPO4-(aq)         | phreeqc    | KHPO4-         | as HPO4-2(aq)
MgPO4-(aq)         | phreeqc    | MgPO4-         | db
MgHPO4(aq)         | phreeqc    | MgHPO4         | db
MgH2PO4+(aq)       | phreeqc    | MgH2PO4+       | db
CaPO4-(aq)         | phreeqc    | CaPO4-         | db
CaHPO4(aq)         | phreeqc    | CaHPO4         | db
CaH2PO4+(aq)       | phreeqc    | CaH2PO4+       | db
FeHPO4(aq)         | minteq_v4  | FeHPO4         | as HPO4-2(aq)
FeH2PO4+(aq)       | minteq_v4  | FeH2PO4+       | as H2PO4-(aq)
FeHPO4+(aq)        | minteq_v4  | FeHPO4+        | db
FeH2PO4+2(aq)      | minteq_v4  | FeH2PO4+2      | as H2PO4-(aq)

# ---- With acetate and phthalate
MgCH3COO+(aq)      | minteq_v4  | Mg(Acetate)+   | db
CaCH3COO+(aq)      | minteq_v4  | Ca(Acetate)+   | db
BaCH3COO+(aq)      | minteq_v4  | Ba(Acetate)+   | db
ZnCH3COO+(aq)      | minteq_v4  | Zn(Acetate)+   | db
Zn(CH3COO)2(aq)    | minteq_v4  | Zn(Acetate)2   | db
CuCH3COO+(aq)      | minteq_v4  | Cu(Acetate)+   | db
Cu(CH3COO)2(aq)    | minteq_v4  | Cu(Acetate)2   | db
AgCH3COO(aq)       | minteq_v4  | Ag(Acetate)    | db
PbCH3COO+(aq)      | minteq_v4  | Pb(Acetate)+   | db
Pb(CH3COO)2(aq)    | minteq_v4  | Pb(Acetate)2   | db
FeCH3COO+(aq)      | minteq_v4  | Fe(Acetate)+   | db
FeCH3COO+2(aq)     | minteq_v4  | Fe(Acetate)+2  | db
Fe(CH3COO)2+(aq)   | minteq_v4  | Fe(Acetate)2+  | db
Fe(CH3COO)3(aq)    | minteq_v4  | Fe(Acetate)3   | db
NaC8H4O4-(aq)      | minteq_v4  | Na(Phthalate)- | db
KC8H4O4-(aq)       | minteq_v4  | K(Phthalate)-  | db
MgC8H4O4(aq)       | minteq_v4  | Mg(Phthalate)  | db
CaC8H4O4(aq)       | minteq_v4  | Ca(Phthalate)  | db
BaC8H4O4(aq)       | minteq_v4  | Ba(Phthalate)  | db
ZnC8H4O4(aq)       | minteq_v4  | Zn(Phthalate)  | db
CuC8H4O4(aq)       | minteq_v4  | Cu(Phthalate)  | db
PbC8H4O4(aq)       | minteq_v4  | Pb(Phthalate)  | db
AlC8H4O4+(aq)      | minteq_v4  | Al(Phthalate)+ | db

# ---- Indicators
C20H13O4-(aq)      | pka:tamura_1996 | C20H12O4-2 + H+ ; 9.50 ; 0.6 | -
C20H14O4(aq)       | pka:tamura_1996 | C20H13O4- + H+ ; 9.05 ; 0.6 | -
C14H15N3O3S(aq)    | pka:prideaux_1917 | C14H14N3O3S- + H+ ; 4.25 ; 0 | - | Measured as K = 4.25 x 10^-4 at 25 °C, in very dilute hydrochloric acid
C27H27Br2O5S-(aq)  | pka:avdeef_2023 | C27H26Br2O5S-2 + H+ ; 7.12 ; 0.1 | -

# ---- Oxides and hydroxides
NaOH(s)            | nbs        | Na+ + H2O - H+         | nbs | The solid that forms at room temperature is NaOH:H2O, which is not in the list; this one stands for it
MgO(s) *           | minteq_v4  | Periclase      | db
Mg(OH)2(s)         | minteq_v4  | Brucite        | db
Ca(OH)2(s)         | minteq_v4  | Portlandite    | db
Ba(OH)2:8H2O(s)    | solubility | Ba+2 + 10 H2O - 2 H+   | nbs | The NBS tables, minteq.v4 and llnl.dat give 24.4, and the enthalpies and entropies 24.15. Those would let less than a third of the measured amount dissolve
Al(OH)3(s)         | minteq_v4  | Al(OH)3(am)    | db  | The amorphous solid that forms first
Zn(OH)2(s)         | minteq_v4  | Zn(OH)2(epsilon) | db
Fe(OH)2(s)         | minteq_v4  | Fe(OH)2        | nbs | Thermoddem gives 12.85 and llnl.dat 13.90
Fe(OH)3(s)         | minteq_v4  | Ferrihydrite   | nbs | The rust-brown solid that forms first. It turns into goethite over days. Enthalpies in the databases go from -73 kJ/mol in minteq.v4 to -84 in llnl.dat; the measured one is used
CuO(s) *           | minteq_v4  | Tenorite       | db
Cu(OH)2(s)         | minteq_v4  | Cu(OH)2        | db
Ag2O(s)            | minteq_v4  | Ag2O           | db
Pb(OH)2(s)         | openstax   | 1.2e-15        | nbs | Thermoddem gives 13.51. phreeqc.dat gives 8.15, which would make it much less soluble than lead(II) oxide

# ---- Chlorides and iodides
NaCl(s)            | phreeqc    | Halite         | nbs
KCl(s)             | phreeqc    | Sylvite        | nbs
NH4Cl(s)           | nbs        | NH4+ + Cl-             | nbs
CaCl2(s)           | nbs        | Ca+2 + 2 Cl-           | nbs | The solid that forms at room temperature is CaCl2:6H2O, which is not in the list; this one stands for it
BaCl2:2H2O(s)      | nbs        | Ba+2 + 2 Cl- + 2 H2O   | nbs
FeCl3:6H2O(s)      | thermoddem | FeCl3:6H2O     | nbs
KI(s)              | nbs        | K+ + I-                | nbs
AgCl(s)            | minteq_v4  | Cerargyrite    | db
AgI(s)             | minteq_v4  | Iodyrite       | db
PbCl2(s)           | minteq_v4  | Cotunnite      | nbs | With the enthalpy from heat data, the solubility between 0 and 65 °C is closer to Lichty's measurements (in Seidell 1919) than with 26.17 from minteq.v4.dat
PbI2(s)            | minteq_v4  | PbI2           | db
CuCl(s)            | minteq_v4  | Nantokite      | db
CuI(s)             | minteq_v4  | CuI            | db
I2(s)              | nbs        | I2                     | nbs
Cu2(OH)3Cl(s)      | thermoddem | Atacamite      | db
Zn5(OH)8Cl2(s)     | minteq_v4  | Zn5(OH)8Cl2    | ~ 4 Zn(OH)2(s)
PbOHCl(s)          | thermoddem | Laurionite     | db

# ---- Nitrates
AgNO3(s)           | nbs        | Ag+ + NO3-             | nbs
Pb(NO3)2(s)        | solubility | Pb+2 + 2 NO3-          | nbs
NaNO3(s)           | nbs        | Na+ + NO3-             | nbs
KNO3(s)            | nbs        | K+ + NO3-              | nbs
Ba(NO3)2(s)        | nbs        | Ba+2 + 2 NO3-          | nbs

# ---- Sulfates
Na2SO4(s)          | phreeqc    | Thenardite     | nbs | phreeqc.dat fits the constant to the measured solubility, with the activity coefficients that are used here too; the NBS tables give -0.18. Its enthalpy, -23.1 kJ/mol, is part of that fit and not the heat of dissolving, which was measured and is used here. With it 3.8 mol/kg dissolves at 40 °C; 3.4 was measured
Na2SO4:10H2O(s)    | phreeqc    | Mirabilite     | nbs | phreeqc.dat fits the constant to the measured solubility, with the activity coefficients that are used here too; the NBS tables give -1.12. Its enthalpy, 124 kJ/mol, is part of that fit and not the heat of dissolving, which was measured and is used here. With it 0.9 mol/kg dissolves at 10 °C and 2.5 at 30 °C; 0.6 and 2.9 were measured
K2SO4(s)           | phreeqc    | Arcanite       | nbs
(NH4)2SO4(s)       | nbs        | 2 NH4+ + SO4-2         | nbs
MgSO4:7H2O(s)      | phreeqc    | Epsomite       | db
CaSO4:2H2O(s)      | phreeqc    | Gypsum         | nbs | phreeqc.dat gives an enthalpy of -6.7 kJ/mol, the other databases -2 to 1
BaSO4(s)           | wateq4f    | Barite         | db
ZnSO4:7H2O(s)      | minteq_v4  | Goslarite      | db
FeSO4:7H2O(s)      | phreeqc    | Melanterite    | nbs | phreeqc.dat gives an enthalpy of 20.5 kJ/mol, Thermoddem 12.5
CuSO4:5H2O(s)      | minteq_v4  | Chalcanthite   | db
Ag2SO4(s)          | minteq_v4  | Ag2SO4         | db
PbSO4(s)           | minteq_v4  | Anglesite      | db
KAl(SO4)2:12H2O(s) | nbs        | K+ + Al+3 + 2 SO4-2 + 12 H2O | nbs | The measured solubility fits this constant. minteq.v4 and WATEQ4F give -5.17, which would make alum far too soluble
Cu4(OH)6SO4(s)     | thermoddem | Brochantite    | db
Zn4(OH)6SO4(s)     | minteq_v4  | Zn4(OH)6SO4    | ~ 3 Zn(OH)2(s)

# ---- Carbonates
Na2CO3(s) *        | nbs        | 2 Na+ + CO3-2          | nbs
Na2CO3:10H2O(s)    | minteq_v4  | Natron         | db
NaHCO3(s)          | nbs        | Na+ + CO3-2 + H+       | nbs | Thermoddem has the same constant. WATEQ4F gives -10.88, which fits the measured solubility less well
MgCO3:3H2O(s)      | thermoddem | Nesquehonite(alpha) | db
CaCO3(s)           | wateq4f    | Calcite        | db
BaCO3(s)           | minteq_v4  | Witherite      | db
ZnCO3(s)           | minteq_v4  | Smithsonite    | db
FeCO3(s)           | phreeqc    | Siderite       | db  | WATEQ4F has the same constant, Thermoddem gives -10.60 and minteq.v4 -10.24. The heat data of the solid, known within 5.5 kJ/mol, give -11.39
Ag2CO3(s)          | minteq_v4  | Ag2CO3         | db
PbCO3(s)           | minteq_v4  | Cerussite      | nbs
Pb3(CO3)2(OH)2(s)  | minteq_v4  | Hydrocerussite | thermoddem:Hydrocerussite
Cu2CO3(OH)2(s)     | wateq4f    | Malachite      | thermoddem:Malachite | minteq.v4 and Thermoddem agree within 0.15. With the measured entropy of the solid this constant asks for an enthalpy of -55 kJ/mol. WATEQ4F gives -68, from an enthalpy of formation that contradicts the solubility

# ---- Phosphates
KH2PO4(s)          | nbs        | K+ + PO4-3 + 2 H+      | nbs
Na2HPO4(s) *       | nbs        | 2 Na+ + PO4-3 + H+     | nbs | Thermoddem gives -10.32
Na2HPO4:12H2O(s)   | nbs        | 2 Na+ + PO4-3 + H+ + 12 H2O | nbs
MgHPO4:3H2O(s)     | minteq_v4  | MgHPO4:3H2O    | as HPO4-2(aq)
Mg3(PO4)2:8H2O(s)  | thermoddem | Bobbierite     | db
MgNH4PO4:6H2O(s)   | openstax   | 3e-13          | nbs
CaHPO4:2H2O(s)     | thermoddem | Brushite       | db
Ca3(PO4)2(s)       | minteq_v4  | Ca3(PO4)2(beta) | nbs | As measured by Gregory and others 1974, doi:10.6028/jres.078A.042; Thermoddem gives -29.00. The NBS tables give -32.88. Their phosphate ion explains 2.2 to 2.4 of the difference: it is 6.3 to 6.9 kJ/mol per phosphorus atom above CODATA, which is more reliable according to Rard and Wolery 2007, doi:10.1007/s10953-007-9205-7. It is used here all the same, because the measured heats of the phosphate salts go with it. The change of the solubility with temperature gives an enthalpy of -55 kJ/mol
Ca5(PO4)3OH(s) *   | minteq_v4  | Hydroxylapatite | nbs | The best value according to McDowell and others 1977, doi:10.6028/jres.081A.017; Thermoddem gives -44.34 and phreeqc.dat -40.46. The NBS tables give -48.94, and as for Ca3(PO4)2 their phosphate ion explains 3.3 to 3.6 of the difference. The change of the solubility with temperature gives an enthalpy of -66 kJ/mol, the databases -107 to -148
BaHPO4(s)          | minteq_v4  | BaHPO4         | nbs
AlPO4:2H2O(s)      | thermoddem | Variscite      | db
FePO4:2H2O(s)      | minteq_v4  | Strengite      | db  | WATEQ4F has the same constant, Thermoddem gives -24.81
Fe3(PO4)2:8H2O(s)  | minteq_v4  | Vivianite      | db
Zn3(PO4)2:4H2O(s)  | minteq_v4  | Zn3(PO4)2:4H2O | thermoddem:Hopeite(alpha)
Cu3(PO4)2(s)       | minteq_v4  | Cu3(PO4)2      | thermoddem:Cu3(PO4)2
Ag3PO4(s)          | minteq_v4  | Ag3PO4         | db
Pb3(PO4)2(s)       | minteq_v4  | Pb3(PO4)2      | thermoddem:Pb3(PO4)2
PbHPO4(s)          | minteq_v4  | PbHPO4         | thermoddem:PbHPO4
Pb5(PO4)3Cl(s)     | minteq_v4  | Pyromorphite   | db
Pb5(PO4)3OH(s)     | minteq_v4  | Hydroxylpyromorphite | db

# ---- Organic solids and sulfuric acid
KC8H5O4(s)         | solubility | K+ + C8H4O4-2 + H+     | as C8H5O4-(aq)
C8H6O4(s)          | solubility | C8H4O4-2 + 2 H+        | as C8H6O4(aq)
CH3COONa:3H2O(s)   | nbs        | Na+ + CH3COO- + 3 H2O  | nbs
CH3COOAg(s)        | nbs        | Ag+ + CH3COO-          | nbs
H2SO4(l)           | nbs        | 2 H+ + SO4-2           | nbs

# ---- Gases
CO2(g)             | phreeqc    | CO2(g)         | db
O2(g)              | phreeqc    | O2(g)          | db
H2(g)              | phreeqc    | H2(g)          | db
N2(g)              | phreeqc    | N2(g)          | db
NH3(g)             | phreeqc    | NH3(g)         | db
HCl(g)             | nbs        | H+ + Cl-               | nbs
"""

Constant = namedtuple("Constant", "reaction log10_k enthalpy")


# ---- Reading a PHREEQC database ----------------------------------------------------------

_SECTIONS = ("SOLUTION_SPECIES", "PHASES")
_OTHER_SECTION = re.compile(r"^[A-Z][A-Z_]{4,}$")
_TERM = re.compile(r"^(\d*\.?\d*)\s*(.+)$")
_JOULES = {"kcal": 4.184, "kj": 1.0, "cal": 0.004184, "j": 0.001}


def _side(text, sign, reaction):
    for term in re.split(r"\s\+\s", text.strip()):
        count, name = _TERM.match(term.strip()).groups()
        reaction[name] = reaction.get(name, 0) + sign * float(count or 1)


@functools.cache
def read_database(key):
    """Reactions of a PHREEQC database: dissolved species by name, and phases by name.

    The Constant of a phase has the phase itself under the name "phase".
    """
    text = fetch_text(PHREEQC_URL + DATABASES[key][0], f"phreeqc/{DATABASES[key][0]}")
    species, phases = {}, {}
    section = phase = entry = None

    def finish():
        if not entry:
            return
        fit = entry.get("analytic")
        log10_k, enthalpy = entry.get("log_k"), entry.get("delta_h")
        if fit:
            a = fit + [0.0] * (6 - len(fit))
            at_25 = (a[0] + a[1] * T + a[2] / T + a[3] * math.log10(T) + a[4] / T ** 2
                     + a[5] * T ** 2)
            slope = (a[1] - a[2] / T ** 2 + a[3] / (T * math.log(10)) - 2 * a[4] / T ** 3
                     + 2 * a[5] * T)
            if log10_k is None:
                log10_k = at_25
            if enthalpy is None:
                enthalpy = slope * T ** 2 * R * math.log(10)
        constant = Constant(entry["reaction"], log10_k, enthalpy)
        if entry["phase"]:
            phases.setdefault(entry["phase"], constant)
        else:
            species.setdefault(entry["product"], constant)

    for raw in text.splitlines():
        line = raw.split("#")[0].strip()
        if not line:
            continue
        if line in _SECTIONS or _OTHER_SECTION.match(line) or line == "END":
            finish()
            section, entry, phase = line, None, None
            continue
        if section not in _SECTIONS:
            continue
        for part in filter(None, (p.strip() for p in line.split(";"))):
            word, *rest = part.split()
            option = word.lstrip("-").lower()
            if option in ("log_k", "logk") and entry:
                entry["log_k"] = float(rest[0])
            elif option in ("delta_h", "deltah") and entry:
                # PHREEQC takes kJ when there is no unit. The MINTEQA2 file writes 0 or -0 for
                # "not known", because the program it was made for has no empty cells.
                unit = rest[1].lower().split("/")[0] if len(rest) > 1 else "kj"
                value = float(rest[0]) * _JOULES[unit]
                entry["delta_h"] = value if value else None
            elif option.startswith("analytic") and entry:
                entry["analytic"] = [float(n) for n in rest]
            elif " = " in f" {part} " and not part.startswith("-"):
                finish()
                left, right = part.split("=")
                reaction = {}
                _side(left, -1, reaction)
                _side(right, 1, reaction)
                entry = {"reaction": reaction, "phase": phase if section == "PHASES" else None,
                         "product": _TERM.match(re.split(r"\s\+\s", right.strip())[0]).group(2)}
                if section == "PHASES":
                    solid = _TERM.match(re.split(r"\s\+\s", left.strip())[0]).group(2)
                    entry["reaction"]["phase"] = entry["reaction"].pop(solid, -1)
                    if solid in right.split():  # a gas and its dissolved form, "O2 = O2"
                        entry["reaction"].update({"phase": -1, solid: 1})
            elif section == "PHASES" and not part.startswith("-"):
                # Some names have the number of the entry in WATEQ4F behind them.
                finish()
                entry, phase = None, re.sub(r"\s+\d+$", "", part)
    finish()
    return species, phases


# ---- Writing reactions in master species -------------------------------------------------

def our_id(name):
    """The id of a dissolved species or water that a database calls `name`."""
    if name == "H2O":
        return "H2O(l)"
    name = re.sub(r"^H\(Acetate\)$", "CH3COOH", name)
    name = re.sub(r"^H\(Phthalate\)-$", "C8H5O4-", name)
    name = re.sub(r"^H2\(Phthalate\)$", "C8H6O4", name)
    name = re.sub(r"\(Acetate\)(?=\d)", "(CH3COO)", name)
    name = re.sub(r"\(Acetate\)|Acetate", "CH3COO", name)
    name = re.sub(r"\(Phthalate\)|Phthalate", "C8H4O4", name)
    return f"{name}(aq)"


def tidy(value, digits):
    value = round(value, digits)
    return int(value) if value == int(value) else value


def in_master_species(reaction, log10_k, enthalpy, own, definitions):
    """Adds the definition of every species that has one, except `own`, so that it cancels out."""
    while True:
        name = next((n for n in reaction if n != own and n in definitions), None)
        if name is None:
            return {n: c for n, c in reaction.items() if abs(c) > 1e-9}, log10_k, enthalpy
        definition = definitions[name]
        times = -reaction[name] / definition.reaction[name]
        for other, count in definition.reaction.items():
            reaction[other] = reaction.get(other, 0) + times * count
        del reaction[name]
        log10_k += times * definition.log10_k
        if enthalpy is not None:
            enthalpy = (None if definition.enthalpy is None
                        else enthalpy + times * definition.enthalpy)


def written_out(text):
    """"Cu+2 + 2 NH4+ - 2 H+" as a reaction."""
    reaction = {}
    sign = 1
    for part in re.split(r"\s([+-])\s", text):
        if part in "+-":
            sign = 1 if part == "+" else -1
        else:
            count, name = _TERM.match(part.strip()).groups()
            reaction[our_id(name)] = sign * float(count or 1)
    return reaction


def ion_product(substance_id):
    """The solids whose constant comes from a textbook, as the product of ions it stands for."""
    return {"Pb(OH)2(s)": {"Pb+2(aq)": 1, "OH-(aq)": 2},
            "MgNH4PO4:6H2O(s)": {"Mg+2(aq)": 1, "NH4+(aq)": 1, "PO4-3(aq)": 1, "H2O(l)": 6},
            }[substance_id]


def check_pka(key, pka):
    """Stops if the source no longer gives this pKa."""
    url, file, words = PKA_WORDS[key]
    text = fetch_text(url, f"pka/{file}")
    if not file.endswith(".txt"):
        text = re.sub("<[^>]+>", "", text)
    text = html.unescape(" ".join(text.split()))
    printed = pka.replace(".", "*") if key == "prideaux_1917" else pka
    if printed not in words or words not in text:
        raise ValueError(f"{url} does not give the pKa {pka} in the words {words!r}")


def dissolve(totals, definitions):
    """The equilibrium in 1 kg of water with so many mol of each master species in it."""
    totals = {"H+(aq)": 0.0, **totals}
    species = {m: ({m: 1}, 0, composition(split_id(m)[0])[1], None) for m in totals}
    for other, made in definitions.items():
        if split_id(other)[1] == "aq":
            # Reactants are negative in the reaction, and what the species is made of here.
            parts = {m: -c for m, c in made.reaction.items() if m not in (other, "H2O(l)")}
            if set(parts) <= set(totals):
                species[other] = (parts, made.log10_k, composition(split_id(other)[0])[1], None)
    # The Davies equation goes astray above an ionic strength of 1.
    return Speciation(species, totals, highest_strength=1)


def from_solubility(name, reaction, definitions):
    """log10 of the constant of a solid that dissolves up to a measured amount."""
    amount = solubilities()[name].mol_per_kg
    totals = {m: c * amount for m, c in reaction.items() if m not in (name, "H2O(l)")}
    return dissolve(totals, definitions).log10_ion_product(reaction)


def from_solution(name, salt, definitions):
    """Enthalpy of forming an ion pair that gives a solution of the salt its measured heat.

    It is an apparent value. The library has no heat of dilution of its own, so all of it lands on
    the ion pair. If the library ever gets one, subtract it here and in check_data.py.
    """
    solution = solutions()[salt]
    amount = 1000 / molar_mass("H2O", masses()) / solution.water  # mol of salt per kg of water
    molality = dissolve({ion: c * amount for ion, c in solution.ions.items()}, definitions).molality
    others = sum(n * (definitions[other].enthalpy or 0) for other, n in molality.items()
                 if other in definitions and other != name)
    return ((solution.heat * amount - others) / molality[name],
            f"Worked out from the heat of {salt} in {solution.water} mol of water per mol, page "
            f"{solution.page}")


def from_database(name, key, where):
    """What a database gives for a Substance: reaction in our ids, constant and enthalpy."""
    species, phases = read_database(key)
    dissolved = split_id(name)[1] == "aq"
    constant = (species if dissolved else phases)[where]
    # Thermoddem writes atacamite as Cu4Cl2(OH)6.
    units = 2 if name == "Cu2(OH)3Cl(s)" else 1
    reaction = {our_id(other): count / units for other, count in constant.reaction.items()
                if other != "phase"}
    if not dissolved:
        reaction[name] = constant.reaction["phase"]
    return (reaction, constant.log10_k / units,
            None if constant.enthalpy is None else constant.enthalpy / units)


def main():
    names = catalogue()

    def from_nbs(reaction, field):
        total = 0
        for name, count in reaction.items():
            entry = names[name]
            value = getattr(entry.row, field) if entry.row else None
            if value is None:
                return None
            total += count * value * entry.share
        return total

    def not_from_nbs(reaction):
        """Names the Substances whose heat data fetch_nbs_tables.py takes from somewhere else."""
        others = [n for n in reaction if names[n].row and names[n].row.source != NBS_SOURCE]
        return f"With {' and '.join(others)} from USGS Bulletin 2131" if others else None

    definitions, enthalpy_keys = {}, {}
    equilibria = []
    notes = {}
    for line in SELECTION.strip().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        cells = [cell.strip() for cell in line.split("|")]
        name, database, where, enthalpy_from = cells[:4]
        forms = not name.endswith("*")
        name = name.rstrip(" *")
        if len(cells) > 4:
            notes[name] = cells[4]
        dissolved = split_id(name)[1] == "aq"
        sign = 1 if dissolved else -1  # what the Substance itself counts in its reaction

        if database == "nbs":
            reaction = {n: c * -sign for n, c in written_out(where).items()} | {name: sign}
            log10_k = -from_nbs(reaction, "dGf") / RT_LN10
            enthalpy = None
        elif database.startswith("pka:"):
            made_from, pka, strength = [cell.strip() for cell in where.split(";")]
            check_pka(database[4:], pka)
            reaction = {n: -c for n, c in written_out(made_from).items()} | {name: 1}
            # The book has the constant itself, in units of 10^-4.
            log10_k = (round(4 - math.log10(float(pka)), 2) if database == "pka:prideaux_1917"
                       else float(pka))
            enthalpy = None
            if float(strength):
                # The pH was measured, the rest is a ratio of concentrations.
                for other, count in reaction.items():
                    if other != "H+(aq)":
                        log10_k += count * log10_activity_coefficient(
                            composition(split_id(other)[0])[1], float(strength))
                notes[name] = (f"Measured as pKa {pka} at an ionic strength of about {strength}, "
                               "brought to 0 with the Davies equation")
            database = database[4:]
        elif database == "solubility":
            reaction = {**written_out(where), name: -1}
            log10_k, enthalpy = from_solubility(name, reaction, definitions), None
            notes[name] = ". ".join(["Worked out from the measured solubility with the Davies "
                                     "equation, taken at an ionic strength of at most 1",
                                     *cells[4:]])
        elif database == "openstax":
            reaction = {**ion_product(name), name: -1}
            log10_k, enthalpy = math.log10(float(where)), None
        else:
            reaction, log10_k, enthalpy = from_database(name, database, where)
        reaction, log10_k, enthalpy = in_master_species(reaction, log10_k, enthalpy, name,
                                                        definitions)
        key = {"nbs": NBS_SOURCE, "openstax": "openstax_chemistry"}.get(database, database)
        if database == "solubility":
            key = solubilities()[name].source
        enthalpy_key, enthalpy_note = key, None
        if enthalpy_from == "nbs":
            enthalpy, enthalpy_key = from_nbs(reaction, "dHf"), NBS_SOURCE
            enthalpy_note = not_from_nbs(reaction)
        elif enthalpy_from.startswith("~"):
            _, times, other = enthalpy_from.split()
            enthalpy = float(times) * definitions[other].enthalpy
            enthalpy_key = enthalpy_keys[other]
            enthalpy_note = f"Not measured. An estimate: {times} times that of {other}"
        elif enthalpy_from.startswith("as "):
            other = enthalpy_from.removeprefix("as ")
            enthalpy, enthalpy_key = sign * definitions[other].enthalpy, enthalpy_keys[other]
            enthalpy_note = (f"No measurement found. Taken from {other}, as if no heat came from the "
                             "step between the two")
        elif enthalpy_from.startswith("solution "):
            enthalpy, enthalpy_note = from_solution(
                name, enthalpy_from.removeprefix("solution "),
                definitions | {name: Constant(reaction, log10_k, None)})
            enthalpy_key = NBS_SOURCE
        elif ":" in enthalpy_from:
            enthalpy_key, other = enthalpy_from.split(":", 1)
            enthalpy = in_master_species(*from_database(name, enthalpy_key, other), name,
                                         definitions)[2]
        elif enthalpy_from == "-":
            enthalpy = None
        elif enthalpy_from != "db":
            enthalpy = float(enthalpy_from)
        enthalpy_keys[name] = enthalpy_key
        definitions[name] = Constant(reaction, log10_k, enthalpy)

        entry = {"id": name.rsplit("(", 1)[0] + {"aq": "", "s": " solid", "l": " liquid",
                                                 "g": " gas"}[split_id(name)[1]],
                 "defines": name,
                 "reaction": {n: tidy(c, 6) for n, c in
                              sorted(reaction.items(), key=lambda item: (item[1] > 0, item[0]))},
                 "log10_k": quantity(tidy(log10_k, 4), None, key)}
        if enthalpy is not None:
            entry["enthalpy"] = quantity(tidy(enthalpy, 2), "kJ/mol", enthalpy_key, enthalpy_note)
        if not forms:
            entry["precipitates"] = False
        if name in notes:
            entry["note"] = notes[name]
        equilibria.append(entry)
        atoms = {}
        for other, count in reaction.items():
            parts, charge = composition(split_id(other)[0])
            for part, n in [*parts.items(), ("charge", charge)]:
                atoms[part] = atoms.get(part, 0) + count * n
        if any(abs(n) > 1e-6 for n in atoms.values()):
            raise ValueError(f"{name} does not balance: {atoms}")
    write_data("equilibria.json", {"equilibria": equilibria})
    print(f"{len(equilibria)} equilibria")


if __name__ == "__main__":
    main()
