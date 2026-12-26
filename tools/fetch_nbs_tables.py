"""Rows read from the NBS Technical Notes 270, "Selected Values of Chemical Thermodynamic Properties".

The scanned notes have no usable text layer (only 270-8 has one), so these rows were read from the
page images by eye and typed in. Each row keeps its note and printed page number, and running this
file checks every complete row against G = H - T*S, which catches a misread digit in any of the three
columns.

    python3 tools/fetch_nbs_tables.py

Source: Wagman, Evans, Parker, Schumm and others, NBS Technical Notes 270-3 (1968), 270-4 (1969),
270-6 (1971) and 270-8 (1981), https://nvlpubs.nist.gov/nistpubs/Legacy/TN/nbstechnicalnote270-3.pdf
and so on. The appendix of 270-8 corrects the earlier notes. Two of its corrections are used here: the
Gibbs energies of H2PO4- (printed as -260.17 in 270-3) and of PbClOH (-114.8 there).

Columns: formula | state | note-page | dHf | dGf | S | Cp, exactly as printed, in kcal/mol and
cal/(mol K), all at 298.15 K and 1 atm. "-" is a blank cell in the table. State "ao" is a single ion or
an undissociated species in water at infinite dilution, "ai" the ionized solute, "cr" a crystal, "am"
amorphous.

lookup() turns them into kJ/mol and J/(mol K) at 0.1 MPa, the standard pressure of the other sources.
That changes the entropy of a gas by 0.11 J/(mol K), and the Gibbs energies by 0.03 kJ/mol per mole
of gas that takes part in the formation.

A few rows are wrong or incomplete. The second table, INSTEAD, has better ones, most of them from
USGS Bulletin 2131. Every script gets those.
"""

import math
import sys
from collections import namedtuple

sys.dont_write_bytecode = True
from fetch_common import PUBLIC_DOMAIN, composition, source  # noqa: E402

NBS_SOURCE = "nbs_tn270"
source(NBS_SOURCE, "D. D. Wagman, W. H. Evans, V. B. Parker, R. H. Schumm and others, Selected Values "
       "of Chemical Thermodynamic Properties, NBS Technical Notes 270-3 (1968), 270-4 (1969), 270-6 "
       "(1971) and 270-8 (1981)",
       "https://nvlpubs.nist.gov/nistpubs/Legacy/TN/nbstechnicalnote270-3.pdf", PUBLIC_DOMAIN,
       "The other notes have 270-4, 270-6 and 270-8 in the address. Read from the page images; "
       "tools/fetch_nbs_tables.py gives the page and the printed number of every row. Converted from "
       "calories (4.184 J) and from 1 atm to 0.1 MPa. All values at 298.15 K",
       retrieved="2026-12-25")

BULLETIN = "usgs_b2131"
source(BULLETIN, "R. A. Robie and B. S. Hemingway, Thermodynamic Properties of Minerals and Related "
       "Substances at 298.15 K, US Geological Survey Bulletin 2131 (1995)",
       "https://pubs.usgs.gov/bul/2131/report.pdf", PUBLIC_DOMAIN,
       "Typed from the scanned tables: molar volumes, and heat data where the NBS tables have none "
       "or are wrong. The volumes were compared with densities in PubChem")

T = 298.15
HALF_S_H2 = 0.5 * 130.684  # J/(mol K): the entropy that S(H+) = 0 leaves with each electron

CALORIE = 4.184  # J
# What a gas gains in entropy, J/(mol K), when its standard pressure goes from 1 atm to 0.1 MPa
PER_GAS = 8.31446261815324 * math.log(1.01325)

TABLE = """
O2|g|3-11|0|0|49.003|7.016
O2|ao|3-11|-2.8|3.9|26.5|-
H+|ao|3-12|0|0|0|0
H2|g|3-12|0|0|31.208|6.889
H2|ao|3-12|-1.0|4.2|13.8|-
OH-|ao|3-12|-54.970|-37.594|-2.57|-35.5
H2O|l|3-13|-68.315|-56.687|16.71|17.995
H2O|g|3-13|-57.796|-54.634|45.104|8.025
Cl-|ao|3-24|-39.952|-31.372|13.5|-32.6
Cl2|g|3-24|0|0|53.288|8.104
HCl|g|3-25|-22.062|-22.777|44.646|6.96
SO2|g|3-45|-70.944|-71.748|59.30|9.53
I-|ao|3-36|-13.19|-12.33|26.6|-34.0
I2|cr|3-36|0|0|27.757|13.011
I2|ao|3-36|5.4|3.92|32.8|-
I3-|ao|3-37|-12.3|-12.3|57.2|-
S|cr|3-43|0|0|7.60|5.41
SO4-2|ao|3-47|-217.32|-177.97|4.8|-70.
HSO4-|ao|3-48|-212.08|-180.69|31.5|-20.
H2SO4|l|3-49|-194.548|-164.938|37.501|33.20
N2|g|3-61|0|0|45.77|6.961
NO3-|ai (HNO3)|3-61|-49.56|-26.61|35.0|-20.7
NH3|g|3-62|-11.02|-3.94|45.97|8.38
NH3|ao|3-62|-19.19|-6.35|26.6|-
NH4+|ao|3-63|-31.67|-18.97|27.1|19.1
NH4Cl|cr|3-72|-75.15|-48.51|22.6|20.1
(NH4)2SO4|cr|3-81|-282.23|-215.56|52.6|44.81
P|cr white|3-84|0|0|9.82|5.698
HPO4-2|ao|3-86|-308.83|-260.34|-8.0|-
H2PO4-|ao|3-86|-309.82|-270.17|21.6|-
PO4-3|ao|3-86|-305.3|-243.5|-53.|-
H3PO4|ao|3-86|-307.92|-273.10|37.8|-
C|cr graphite|3-106|0|0|1.372|2.038
CO2|g|3-106|-94.051|-94.254|51.06|8.87
CO2|ao|3-106|-98.90|-92.26|28.1|-
CO3-2|ao|3-107|-161.84|-126.17|-13.6|-
HCO3-|ao|3-107|-165.39|-140.26|21.8|-
CH3COO-|ao|3-133|-116.16|-88.29|20.7|-1.5
CH3COOH|ao|3-133|-116.10|-94.78|42.7|-
C2H5OH|l|3-136|-66.37|-41.80|38.4|26.64
C2H5OH|g|3-136|-56.19|-40.29|67.54|15.64
C2H5OH|ao|3-136|-68.9|-43.44|35.5|-
Pb|cr|3-187|0|0|15.49|6.32
Pb+2|ao|3-187|-0.4|-5.83|2.5|-
PbOH+|ao|3-187|-|-54.1|-|-
Pb(OH)2|cr2 precipitated|3-187|-123.3|-|-|-
Pb(OH)2|ao (H2PbO2)|3-188|-|-95.8|-|-
Pb(OH)3-|ao|3-188|-|-137.6|-|-
PbCl+|ao|3-188|-|-39.39|-|-
PbCl2|cr|3-188|-85.90|-75.08|32.5|-
PbCl2|ao|3-188|-|-71.03|-|-
PbCl3-|ao|3-188|-|-101.9|-|-
PbClOH|cr|8-116|-|-93.5|-|-
PbI+|ao|3-190|-|-20.8|-|-
PbI2|cr|3-190|-41.94|-41.50|41.79|18.49
PbI2|ao|3-190|-|-34.3|-|-
PbI3-|ao|3-190|-|-47.5|-|-
PbI4-2|ao|3-190|-|-60.9|-|-
PbSO4|cr|3-190|-219.87|-194.36|35.51|24.667
PbNO3+|ao|3-191|-|-33.9|-|-
Pb(NO3)2|cr|3-191|-108.0|-|-|-
Pb3(PO4)2|cr|3-193|-|-|84.4|61.25
PbHPO4|cr|3-193|-|-287.5|-|-
PbCO3|cr|3-193|-167.1|-149.5|31.3|20.89
PbCH3COO+|ao|3-194|-|-97.1|-|-
Pb(CH3COO)2|ao|3-194|-|-186.4|-|-
Al|cr|3-207|0|0|6.77|5.82
Al+3|ao|3-207|-127.|-116.|-76.9|-
AlOH+2|ao|3-208|-|-165.9|-|-
Al(OH)3|am|3-208|-305.|-|-|-
Zn|cr|3-233|0|0|9.95|6.07
Zn+2|ao|3-233|-36.78|-35.14|-26.8|11.
ZnOH+|ao|3-233|-|-78.9|-|-
Zn(OH)2|cr3 epsilon|3-233|-153.74|-132.68|19.5|17.3
Zn(OH)2|ao|3-234|-|-124.95|-|-
Zn(OH)3-|ao|3-234|-|-165.95|-|-
Zn(OH)4-2|ao|3-234|-|-205.23|-|-
ZnCl+|ao|3-234|-|-65.8|-|-
ZnCl2|ao|3-234|-|-96.5|-|-
ZnCl3-|ao|3-235|-|-129.2|-|-
ZnCl4-2|ao|3-235|-|-159.2|-|-
ZnSO4:7H2O|cr|3-239|-735.60|-612.59|92.9|91.64
ZnNH3+2|ao|3-242|-|-44.4|-|-
Zn(NH3)2+2|ao|3-242|-|-53.8|-|-
Zn(NH3)3+2|ao|3-242|-|-63.2|-|-
Zn(NH3)4+2|ao|3-242|-127.5|-72.2|72.|-
ZnCO3|cr|3-244|-194.26|-174.85|19.7|19.05
Cu|cr|4-13|0|0|7.923|5.840
Cu+|ao|4-13|17.13|11.95|9.7|-
Cu+2|ao|4-13|15.48|15.66|-23.8|-
CuO|cr|4-13|-37.6|-31.0|10.19|10.11
Cu(OH)2|cr|4-13|-107.5|-|-|-
CuCl|cr|4-14|-32.8|-28.65|20.6|11.6
CuCl+|ao|4-14|-|-16.3|-|-
CuCl2|ao|4-14|-|-47.3|-|-
CuCl2-|ao|4-15|-|-57.4|-|-
CuI|cr|4-16|-16.2|-16.6|23.1|12.92
CuSO4|ao|4-16|-|-165.45|-|-
CuSO4:5H2O|cr|4-18|-544.85|-449.344|71.8|67.
CuSO4:3Cu(OH)2|cr brochantite|4-18|-|-434.5|-|-
CuNH3+2|ao|4-20|-9.3|3.72|2.9|-
Cu(NH3)2+2|ao|4-20|-34.0|-7.28|26.6|-
Cu(NH3)3+2|ao|4-20|-58.7|-17.48|47.7|-
Cu(NH3)4+2|ao|4-20|-83.3|-26.60|65.4|-
CuCH3COO+|ao|4-24|-|-75.67|-|-
Cu(CH3COO)2|ao|4-24|-|-165.87|-|-
CuCO3:Cu(OH)2|cr malachite|4-24|-251.3|-213.6|44.5|-
Ag|cr|4-29|0|0|10.17|6.059
Ag+|ao|4-29|25.234|18.433|17.37|5.2
Ag2O|cr|4-29|-7.42|-2.68|29.0|15.74
AgOH|ao|4-29|-|-22.0|-|-
Ag(OH)2-|ao|4-29|-|-62.2|-|-
AgCl|cr|4-30|-30.370|-26.244|23.0|12.14
AgCl|ao|4-30|-17.4|-17.4|36.8|-
AgCl2-|ao|4-30|-58.6|-51.5|55.3|-
AgI|cr|4-31|-14.78|-15.82|27.6|13.58
AgI|ao|4-31|-|-2.9|-|-
AgI2-|ao|4-32|-|-20.8|-|-
AgI3-2|ao|4-32|-43.5|-36.8|60.5|-
AgI4-3|ao|4-32|-|-50.1|-|-
AgSO4-|ao|4-32|-190.6|-161.3|32.|-
Ag2SO4|cr|4-32|-171.10|-147.82|47.9|31.40
AgNO3|cr|4-33|-29.73|-8.00|33.68|22.24
AgNH3+|ao|4-34|-|7.56|-|-
Ag(NH3)2+|ao|4-34|-26.60|-4.12|58.6|-
Ag3PO4|cr|4-36|-|-210.|-|-
Ag2CO3|cr|4-36|-120.9|-104.4|40.0|26.83
AgCH3COO|cr|4-36|-95.3|-73.56|35.8|-
AgCH3COO|ao|4-36|-|-70.85|-|-
FeCl3:6H2O|cr|4-77|-531.5|-|-|-
Fe|cr|4-74|0|0|6.52|6.00
Fe+2|ao|4-74|-21.3|-18.85|-32.9|-
Fe+3|ao|4-74|-11.6|-1.1|-75.5|-
Fe(OH)2|cr precipitated|4-74|-136.0|-116.3|21.|-
Fe(OH)3|cr precipitated|4-75|-196.7|-|-|-
FeSO4:7H2O|cr|4-80|-720.50|-599.97|97.8|94.28
FeCO3|cr siderite|4-84|-177.00|-159.35|22.2|19.63
FePO4:2H2O|cr strengite|4-84|-451.3|-396.2|40.93|43.15
Mg|cr|6-9|0|0|7.81|5.95
Mg+2|ao|6-9|-111.58|-108.7|-33.0|-
MgO|cr macrocrystal (periclase)|6-10|-143.81|-136.10|6.44|8.88
MgOH+|ao|6-10|-|-149.8|-|-
Mg(OH)2|cr|6-10|-220.97|-199.23|15.10|18.41
MgSO4:7H2O|cr|6-18|-809.92|-686.4|89.|-
MgNH4PO4:6H2O|cr|6-22|-880.0|-|-|-
MgCO3:3H2O|cr nesquehonite|6-23|-|-412.6|-|-
MgHCO3+|ao|6-23|-|-250.3|-|-
MgCH3COO+|ao|6-23|-|-198.7|-|-
Ca|cr alpha|6-30|0|0|9.90|6.05
Ca+2|ao|6-30|-129.74|-132.30|-12.7|-
CaOH+|ao|6-31|-|-171.7|-|-
Ca(OH)2|cr|6-31|-235.68|-214.76|19.93|20.91
CaCl2|cr|6-31|-190.2|-178.8|25.0|17.35
CaSO4:2H2O|cr selenite|6-38|-483.42|-429.60|46.4|44.46
Ca3(PO4)2|cr beta, low temp. form|6-43|-984.9|-928.5|56.4|54.45
CaHPO4:2H2O|cr|6-44|-574.47|-515.00|45.28|47.10
Ca10(PO4)6(OH)2|cr hydroxyapatite|6-45|-3221.|-3030.|186.6|184.0
CaCO3|cr calcite|6-45|-288.46|-269.80|22.2|19.57
CaCH3COO+|ao|6-46|-|-222.1|-|-
Ba|cr|6-78|0|0|15.0|6.71
Ba+2|ao|6-78|-128.50|-134.02|2.3|-
BaOH+|ao|6-79|-|-174.6|-|-
Ba(OH)2:8H2O|cr|6-79|-798.8|-667.6|102.|-
BaCl2:2H2O|cr|6-82|-348.98|-309.86|48.5|38.71
BaSO4|cr|6-87|-352.1|-325.6|31.6|24.32
Ba(NO3)2|cr|6-89|-237.11|-190.42|51.1|36.18
BaHPO4|cr|6-92|-433.7|-|-|-
BaCO3|cr witherite|6-93|-290.7|-271.9|26.8|20.40
Na+|ao|8-23|-57.39|-62.593|14.1|11.1
Na|cr|8-23|0|0|12.24|6.75
NaOH|cr|8-23|-101.723|-90.709|15.405|14.23
NaCl|cr|8-25|-98.268|-91.815|17.24|12.07
NaSO4-|ao|8-31|-273.59|-241.56|26.0|-
Na2SO4|cr|8-31|-331.52|-303.59|35.75|30.64
Na2SO4:10H2O|cr|8-32|-1034.24|-871.75|141.5|-
NaNO3|cr|8-35|-111.82|-87.73|27.85|22.20
Na2HPO4|cr|8-37|-417.8|-384.4|35.97|32.34
Na2HPO4:12H2O|cr|8-37|-1266.2|-1068.0|151.49|-
Na2CO3|cr|8-38|-270.24|-249.64|32.26|26.84
Na2CO3:10H2O|cr|8-39|-975.46|-819.36|134.8|131.53
NaHCO3|cr|8-39|-227.25|-203.4|24.3|20.94
NaHCO3|ao|8-39|-225.6|-203.1|27.2|-
NaCH3COO:3H2O|cr|8-40|-383.2|-317.6|58.|-
K+|ao|8-54|-60.32|-67.70|24.5|5.2
K|cr|8-54|0|0|15.34|7.07
KCl|cr|8-56|-104.385|-97.79|19.74|12.26
KI|cr|8-59|-78.370|-77.651|25.41|12.65
KSO4-|ao|8-61|-276.63|-246.69|36.1|-
K2SO4|cr|8-62|-343.64|-315.83|41.96|31.42
KNO3|cr|8-64|-118.22|-94.39|31.80|23.04
KH2PO4|cr|8-65|-374.84|-338.42|32.23|27.86
KAl(SO4)2:12H2O|cr|8-71|-1448.8|-1228.9|164.3|155.6
"""

# Rows that take the place of a row above, with their source at the end.
#   Fe+2, Fe+3: the NBS Gibbs energies are 11 and 12 kJ/mol higher and the entropies 31 and 36
#     J/(mol K) lower than these newer ones. With the ions here, the NBS rows for Fe(OH)2,
#     FeSO4:7H2O and FePO4:2H2O give the constants in the PHREEQC databases within 0.5, and Fe+2/Fe
#     comes within 0.02 V of the textbook. With the NBS ions they are 1.6 to 2.4 and 0.04 V off. The
#     dissolved complexes of iron in the NBS tables rest on the old ions, so fetch_catalogue.py
#     does not use them.
#   Fe(OH)3: its Gibbs energy and entropy in the NBS tables, -166.5 kcal/mol and 25.5 cal/(mol K) on
#     page 4-75, give the constants in the databases only together with the old Fe+3, so they are left
#     out of the first table.
#   FeCO3: with the NBS enthalpy, -740.57 kJ/mol, it gives off 26 kJ/mol when it dissolves. The databases
#     say 10 to 22.
#   MgCO3:3H2O: the NBS tables have only a Gibbs energy.
#   Malachite: its enthalpy of formation from calorimetry, -1051.4 kJ/mol there and -1054.0 in the bulletin,
#     contradicts its solubility. With the entropy here the solubility asks for -1064.6. So it is
#     left out, and the C++ library works it out from the enthalpy of the equilibrium.
INSTEAD = """
Fe+2|ao|7|-91.1|-90.0|-107.1|-|usgs_b2131
Fe+3|ao|7|-49.9|-16.7|-280.0|-|usgs_b2131
FeCO3|cr siderite|25|-755.9|-682.8|95.5|-|usgs_b2131
MgCO3:3H2O|cr nesquehonite|25|-1977.3|-1723.8|195.6|-|usgs_b2131
CuCO3:Cu(OH)2|cr malachite|25|-|-|166.3|-|usgs_b2131
"""

# Crystals and gases the tables take as the reference state of their Element.
REFERENCE = {
    "O2": "g", "H2": "g", "Cl2": "g", "N2": "g", "I2": "cr", "S": "cr", "P": "cr white",
    "C": "cr graphite", "Pb": "cr", "Al": "cr", "Zn": "cr", "Cu": "cr", "Ag": "cr", "Fe": "cr",
    "Mg": "cr", "Ca": "cr alpha", "Ba": "cr", "Na": "cr", "K": "cr",
}

# Salts, acids and a base dissolved in so many mol of water per mol, about as strong as students make
# them, in kcal/mol. The page is that of the solution; "in an infinite amount" is the row "std. state,
# m = 1" of the same table, which is the sum of the ions. Only for NH4Al(SO4)2 is it the sum itself,
# because the note rounds that row to -593.
# name | what it splits into | mol of water | page | dHf there | dHf in an infinite amount of water
SOLUTIONS = """
HCl         | H+ + Cl-               | 500 | 3-26 | -39.812  | -39.952
NaOH        | Na+ + OH-              | 500 | 8-24 | -112.256 | -112.360
NH4Cl       | NH4+ + Cl-             | 500 | 3-72 | -71.528  | -71.62
KNO3        | K+ + NO3-              | 500 | 8-65 | -109.928 | -109.88
H2SO4       | 2 H+ + SO4-2           | 500 | 3-51 | -212.833 | -217.32
H3PO4       | 3 H+ + PO4-3           | 500 | 3-88 | -308.403 | -305.3
Na2SO4      | 2 Na+ + SO4-2          | 500 | 8-31 | -331.879 | -332.10
K2SO4       | 2 K+ + SO4-2           | 500 | 8-62 | -337.72  | -337.96
(NH4)2SO4   | 2 NH4+ + SO4-2         | 500 | 3-81 | -280.242 | -280.66
MgSO4       | Mg+2 + SO4-2           | 500 | 6-18 | -327.93  | -328.90
ZnSO4       | Zn+2 + SO4-2           | 500 | 3-238 | -253.108 | -254.10
CuSO4       | Cu+2 + SO4-2           | 500 | 4-17 | -200.619 | -201.84
FeSO4       | Fe+2 + SO4-2           | 200 | 4-80 | -237.1   | -238.6
NH4Al(SO4)2 | NH4+ + Al+3 + 2 SO4-2  | 500 | 3-214 | -591.24 | -593.31
Na2CO3      | 2 Na+ + CO3-2          | 500 | 8-38 | -276.052 | -276.62
NaHCO3      | Na+ + HCO3-            | 500 | 8-39 | -222.691 | -222.78
Na2HPO4     | 2 Na+ + HPO4-2         | 500 | 8-37 | -423.954 | -423.61
CaCl2       | Ca+2 + 2 Cl-           | 500 | 6-32 | -209.162 | -209.64
BaCl2       | Ba+2 + 2 Cl-           | 500 | 6-81 | -207.963 | -208.40
ZnCl2       | Zn+2 + 2 Cl-           | 500 | 3-235 | -115.72 | -116.68
FeCl3       | Fe+3 + 3 Cl-           | 600 | 4-76 | -126.9   | -131.5
Pb(NO3)2    | Pb+2 + 2 NO3-          | 400 | 3-191 | -100.7  | -99.5
"""

Row = namedtuple("Row", "formula state page dHf dGf S Cp source")
Solution = namedtuple("Solution", "ions water page heat")  # heat: kJ/mol above infinite dilution


def _to_joules(formula, state, numbers):
    """A row in kcal/mol and cal/(mol K) at 1 atm as kJ/mol and J/(mol K) at 0.1 MPa."""
    heat, gibbs, entropy, capacity = [None if n is None else n * CALORIE for n in numbers]
    atoms, charge = composition(formula)
    if gibbs:
        # Gas that appears less gas that is used up. An ion of charge z is made along with z/2 H2.
        used = sum(atoms.get(element, 0) for element in ("H", "N", "O", "Cl")) / 2
        gibbs -= T * PER_GAS / 1000 * ((state == "g") - used + charge / 2)
    if entropy is not None and state == "g":
        entropy += PER_GAS
    return [None if n is None else round(n, digits) + 0.0
            for n, digits in zip((heat, gibbs, entropy, capacity), (3, 3, 2, 2))]


def rows(table=TABLE):
    """Every row of a table in kJ/mol and J/(mol K), with blanks as None."""
    result = []
    for line in table.strip().splitlines():
        formula, state, page, *numbers = [cell.strip() for cell in line.split("|")]
        key = numbers.pop() if len(numbers) > 4 else None
        numbers = [None if n == "-" else float(n) for n in numbers]
        if key is None:
            key, numbers = NBS_SOURCE, _to_joules(formula, state, numbers)
        result.append(Row(formula, state, page, *numbers, key))
    return result


def lookup():
    """The row to use for each (formula, state)."""
    result = {(row.formula, row.state): row for row in rows()}
    for row in rows(INSTEAD):
        if (row.formula, row.state) not in result:
            raise ValueError(f"there is no row for {row.formula} ({row.state}) to replace")
        result[row.formula, row.state] = row
    return result


def solutions():
    """What the tables say about dissolved salts, with the ions under our ids."""
    result = {}
    for line in SOLUTIONS.strip().splitlines():
        salt, ions, water, page, there, infinite = [cell.strip() for cell in line.split("|")]
        parts = [part.rpartition(" ") for part in ions.split(" + ")]
        result[salt] = Solution({f"{ion}(aq)": int(count or 1) for count, _, ion in parts},
                                int(water), page,
                                (float(there) - float(infinite)) * CALORIE)
    return result


def element_entropies():
    """Entropy of each Element in its reference state, per mole of atoms, in J/(mol K)."""
    entropies = {}
    for row in rows():
        if REFERENCE.get(row.formula) == row.state:
            (element, count), = composition(row.formula)[0].items()
            entropies[element] = row.S / count
    return entropies


def implied_gibbs_energy(row, entropies):
    """dGf in kJ/mol from the row's own dHf and S."""
    atoms, charge = composition(row.formula)
    entropy = row.S - sum(entropies[e] * n for e, n in atoms.items()) + charge * HALF_S_H2
    return row.dHf - T * entropy / 1000


def main():
    entropies = element_entropies()
    every = rows() + rows(INSTEAD)
    complete = [r for r in every if None not in (r.dHf, r.dGf, r.S)]
    off = sorted(((r.dGf - implied_gibbs_energy(r, entropies), r) for r in complete),
                 key=lambda pair: -abs(pair[0]))
    print(f"{len(every)} rows, {len(complete)} complete enough to check against G = H - TS")
    print("rows that differ by more than 0.25 kJ/mol:")
    for difference, row in off:
        if abs(difference) > 0.25:
            print(f"  {difference:+7.2f}  {row.formula} ({row.state}), {row.source}, page {row.page}")


if __name__ == "__main__":
    main()
