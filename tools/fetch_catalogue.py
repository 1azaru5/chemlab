"""Every Substance ChemLab knows: its id, its name, and its row in NBS Technical Notes 270.

Shared by fetch_equilibria.py, fetch_half_reactions.py and fetch_substances.py. This file holds
only choices. Numbers come from the sources those scripts read.

The third column names the NBS row as "formula, state". "=" is the row with the same formula in the
usual state for the form: "ao" for (aq), "cr" for (s), "g" and "l". "-" means that the tables do not
have it, or that it should not be used: the rows of dissolved iron complexes rest on values for Fe+2
and Fe+3 that fetch_nbs_tables.py replaces, those of the ion pairs MgSO4 and ZnSO4 contradict the heats
that the same tables give for solutions of the two salts, and that of Al(OH)4- has a heat 11 kJ/mol
away from the measured change of its constant with temperature. "2 x" in front means that the row is
for two of our formula units.
"""

from collections import namedtuple

from fetch_common import composition, split_id
from fetch_nbs_tables import lookup

CATALOGUE = """
# ---- Water, and the ions and molecules that everything else is made from (master species)
H2O(l)               | water                                   | =
H+(aq)               | hydrogen ion                            | =
Na+(aq)              | sodium ion                              | =
K+(aq)               | potassium ion                           | =
NH4+(aq)             | ammonium ion                            | =
Mg+2(aq)             | magnesium ion                           | =
Ca+2(aq)             | calcium ion                             | =
Ba+2(aq)             | barium ion                              | =
Zn+2(aq)             | zinc ion                                | =
Cu+2(aq)             | copper(II) ion                          | =
Cu+(aq)              | copper(I) ion                           | =
Fe+2(aq)             | iron(II) ion                            | =
Fe+3(aq)             | iron(III) ion                           | =
Al+3(aq)             | aluminum ion                            | =
Ag+(aq)              | silver ion                              | =
Pb+2(aq)             | lead(II) ion                            | =
Cl-(aq)              | chloride ion                            | =
I-(aq)               | iodide ion                              | =
NO3-(aq)             | nitrate ion                             | NO3-, ai (HNO3)
SO4-2(aq)            | sulfate ion                             | =
CO3-2(aq)            | carbonate ion                           | =
PO4-3(aq)            | phosphate ion                           | =
CH3COO-(aq)          | acetate ion                             | =
C8H4O4-2(aq)         | phthalate ion                           | -
O2(aq)               | dissolved oxygen                        | =
H2(aq)               | dissolved hydrogen                      | =
N2(aq)               | dissolved nitrogen                      | -
I2(aq)               | dissolved iodine                        | =
C2H5OH(aq)           | dissolved ethanol                       | =

# ---- Acids and bases
OH-(aq)              | hydroxide ion                           | =
HSO4-(aq)            | hydrogen sulfate ion                    | =
NH3(aq)              | dissolved ammonia                       | =
HCO3-(aq)            | hydrogen carbonate ion                  | =
CO2(aq)              | dissolved carbon dioxide                | =
HPO4-2(aq)           | hydrogen phosphate ion                  | =
H2PO4-(aq)           | dihydrogen phosphate ion                | =
H3PO4(aq)            | phosphoric acid                         | =
CH3COOH(aq)          | acetic acid                             | =
C8H5O4-(aq)          | hydrogen phthalate ion                  | -
C8H6O4(aq)           | dissolved phthalic acid                 | -

# ---- Complexes with hydroxide
MgOH+(aq)            | hydroxomagnesium ion                    | =
CaOH+(aq)            | hydroxocalcium ion                      | =
BaOH+(aq)            | hydroxobarium ion                       | =
AlOH+2(aq)           | hydroxoaluminum ion                     | =
Al(OH)2+(aq)         | dihydroxoaluminum ion                   | -
Al(OH)3(aq)          | dissolved aluminum hydroxide            | -
Al(OH)4-(aq)         | tetrahydroxoaluminate ion               | -
ZnOH+(aq)            | hydroxozinc ion                         | =
Zn(OH)2(aq)          | dissolved zinc hydroxide                | =
Zn(OH)3-(aq)         | trihydroxozincate ion                   | =
Zn(OH)4-2(aq)        | tetrahydroxozincate ion                 | =
FeOH+(aq)            | hydroxoiron(II) ion                     | -
Fe(OH)2(aq)          | dissolved iron(II) hydroxide            | -
Fe(OH)3-(aq)         | trihydroxoferrate(II) ion               | -
FeOH+2(aq)           | hydroxoiron(III) ion                    | -
Fe(OH)2+(aq)         | dihydroxoiron(III) ion                  | -
Fe(OH)3(aq)          | dissolved iron(III) hydroxide           | -
Fe(OH)4-(aq)         | tetrahydroxoferrate(III) ion            | -
Fe2(OH)2+4(aq)       | dihydroxodiiron(III) ion                | -
CuOH+(aq)            | hydroxocopper(II) ion                   | -
Cu(OH)2(aq)          | dissolved copper(II) hydroxide          | -
Cu(OH)3-(aq)         | trihydroxocuprate(II) ion               | -
Cu(OH)4-2(aq)        | tetrahydroxocuprate(II) ion             | -
Cu2(OH)2+2(aq)       | dihydroxodicopper(II) ion               | -
AgOH(aq)             | dissolved silver hydroxide              | =
Ag(OH)2-(aq)         | dihydroxoargentate(I) ion               | =
PbOH+(aq)            | hydroxolead(II) ion                     | =
Pb(OH)2(aq)          | dissolved lead(II) hydroxide            | Pb(OH)2, ao (H2PbO2)
Pb(OH)3-(aq)         | trihydroxoplumbate(II) ion              | =
Pb(OH)4-2(aq)        | tetrahydroxoplumbate(II) ion            | -

# ---- Complexes with ammonia
CuNH3+2(aq)          | amminecopper(II) ion                    | =
Cu(NH3)2+2(aq)       | diamminecopper(II) ion                  | =
Cu(NH3)3+2(aq)       | triamminecopper(II) ion                 | =
Cu(NH3)4+2(aq)       | tetraamminecopper(II) ion               | =
AgNH3+(aq)           | amminesilver(I) ion                     | =
Ag(NH3)2+(aq)        | diamminesilver(I) ion                   | =
ZnNH3+2(aq)          | amminezinc ion                          | =
Zn(NH3)2+2(aq)       | diamminezinc ion                        | =
Zn(NH3)3+2(aq)       | triamminezinc ion                       | =
Zn(NH3)4+2(aq)       | tetraamminezinc ion                     | =

# ---- Ion pairs and complexes with sulfate
NaSO4-(aq)           | sodium sulfate ion pair                 | =
KSO4-(aq)            | potassium sulfate ion pair              | =
NH4SO4-(aq)          | ammonium sulfate ion pair               | -
MgSO4(aq)            | magnesium sulfate ion pair              | -
Mg(SO4)2-2(aq)       | disulfatomagnesate ion                  | -
CaSO4(aq)            | calcium sulfate ion pair                | -
ZnSO4(aq)            | zinc sulfate ion pair                   | -
Zn(SO4)2-2(aq)       | disulfatozincate ion                    | -
CuSO4(aq)            | copper(II) sulfate ion pair             | =
FeSO4(aq)            | iron(II) sulfate ion pair               | -
FeSO4+(aq)           | sulfatoiron(III) ion                    | -
Fe(SO4)2-(aq)        | disulfatoferrate(III) ion               | -
AlSO4+(aq)           | sulfatoaluminum ion                     | -
Al(SO4)2-(aq)        | disulfatoaluminate ion                  | -
AgSO4-(aq)           | silver sulfate ion pair                 | =
PbSO4(aq)            | dissolved lead(II) sulfate              | -

# ---- Complexes with chloride and iodide
ZnCl+(aq)            | chlorozinc ion                          | =
ZnCl2(aq)            | dissolved zinc chloride                 | =
ZnCl3-(aq)           | trichlorozincate ion                    | =
ZnCl4-2(aq)          | tetrachlorozincate ion                  | =
CuCl+(aq)            | chlorocopper(II) ion                    | =
CuCl2(aq)            | dissolved copper(II) chloride           | =
CuCl2-(aq)           | dichlorocuprate(I) ion                  | =
FeCl+2(aq)           | chloroiron(III) ion                     | -
FeCl2+(aq)           | dichloroiron(III) ion                   | -
PbCl+(aq)            | chlorolead(II) ion                      | =
PbCl2(aq)            | dissolved lead(II) chloride             | =
PbCl3-(aq)           | trichloroplumbate(II) ion               | =
PbCl4-2(aq)          | tetrachloroplumbate(II) ion             | -
AgCl(aq)             | dissolved silver chloride               | =
AgCl2-(aq)           | dichloroargentate(I) ion                | =
AgCl3-2(aq)          | trichloroargentate(I) ion               | -
PbI+(aq)             | iodolead(II) ion                        | =
PbI2(aq)             | dissolved lead(II) iodide               | =
PbI3-(aq)            | triiodoplumbate(II) ion                 | =
PbI4-2(aq)           | tetraiodoplumbate(II) ion               | =
AgI(aq)              | dissolved silver iodide                 | =
AgI2-(aq)            | diiodoargentate(I) ion                  | =
AgI3-2(aq)           | triiodoargentate(I) ion                 | =
AgI4-3(aq)           | tetraiodoargentate(I) ion               | =
I3-(aq)              | triiodide ion                           | =
PbNO3+(aq)           | lead(II) nitrate ion pair               | =

# ---- Ion pairs and complexes with carbonate
NaHCO3(aq)           | sodium hydrogen carbonate ion pair      | =
KHCO3(aq)            | potassium hydrogen carbonate ion pair   | -
MgCO3(aq)            | magnesium carbonate ion pair            | -
MgHCO3+(aq)          | magnesium hydrogen carbonate ion pair   | =
CaCO3(aq)            | calcium carbonate ion pair              | -
CaHCO3+(aq)          | calcium hydrogen carbonate ion pair     | -
BaCO3(aq)            | barium carbonate ion pair               | -
BaHCO3+(aq)          | barium hydrogen carbonate ion pair      | -
ZnCO3(aq)            | zinc carbonate ion pair                 | -
ZnHCO3+(aq)          | zinc hydrogen carbonate ion pair        | -
CuCO3(aq)            | copper(II) carbonate ion pair           | -
CuHCO3+(aq)          | copper(II) hydrogen carbonate ion pair  | -
Cu(CO3)2-2(aq)       | dicarbonatocuprate(II) ion              | -
FeHCO3+(aq)          | iron(II) hydrogen carbonate ion pair    | -
FeCO3(aq)            | iron(II) carbonate ion pair             | -
PbCO3(aq)            | lead(II) carbonate ion pair             | -
PbHCO3+(aq)          | lead(II) hydrogen carbonate ion pair    | -
Pb(CO3)2-2(aq)       | dicarbonatoplumbate(II) ion             | -

# ---- Ion pairs and complexes with phosphate
NaHPO4-(aq)          | sodium hydrogen phosphate ion pair      | -
KHPO4-(aq)           | potassium hydrogen phosphate ion pair   | -
MgPO4-(aq)           | magnesium phosphate ion pair            | -
MgHPO4(aq)           | magnesium hydrogen phosphate ion pair   | -
MgH2PO4+(aq)         | magnesium dihydrogen phosphate ion pair | -
CaPO4-(aq)           | calcium phosphate ion pair              | -
CaHPO4(aq)           | calcium hydrogen phosphate ion pair     | -
CaH2PO4+(aq)         | calcium dihydrogen phosphate ion pair   | -
FeHPO4(aq)           | iron(II) hydrogen phosphate ion pair    | -
FeH2PO4+(aq)         | iron(II) dihydrogen phosphate ion pair  | -
FeHPO4+(aq)          | hydrogenphosphatoiron(III) ion          | -
FeH2PO4+2(aq)        | dihydrogenphosphatoiron(III) ion        | -

# ---- Complexes with acetate and phthalate
MgCH3COO+(aq)        | acetatomagnesium ion                    | =
CaCH3COO+(aq)        | acetatocalcium ion                      | =
BaCH3COO+(aq)        | acetatobarium ion                       | -
ZnCH3COO+(aq)        | acetatozinc ion                         | -
Zn(CH3COO)2(aq)      | dissolved zinc acetate                  | -
CuCH3COO+(aq)        | acetatocopper(II) ion                   | =
Cu(CH3COO)2(aq)      | dissolved copper(II) acetate            | =
AgCH3COO(aq)         | dissolved silver acetate                | =
PbCH3COO+(aq)        | acetatolead(II) ion                     | =
Pb(CH3COO)2(aq)      | dissolved lead(II) acetate              | =
FeCH3COO+(aq)        | acetatoiron(II) ion                     | -
FeCH3COO+2(aq)       | acetatoiron(III) ion                    | -
Fe(CH3COO)2+(aq)     | diacetatoiron(III) ion                  | -
Fe(CH3COO)3(aq)      | dissolved iron(III) acetate             | -
NaC8H4O4-(aq)        | sodium phthalate ion pair               | -
KC8H4O4-(aq)         | potassium phthalate ion pair            | -
MgC8H4O4(aq)         | magnesium phthalate ion pair            | -
CaC8H4O4(aq)         | calcium phthalate ion pair              | -
BaC8H4O4(aq)         | barium phthalate ion pair               | -
ZnC8H4O4(aq)         | dissolved zinc phthalate                | -
CuC8H4O4(aq)         | dissolved copper(II) phthalate          | -
PbC8H4O4(aq)         | dissolved lead(II) phthalate            | -
AlC8H4O4+(aq)        | phthalatoaluminum ion                   | -

# ---- Indicators
C20H14O4(aq)         | phenolphthalein, colorless acid form    | -
C20H13O4-(aq)        | phenolphthalein, colorless middle form  | -
C20H12O4-2(aq)       | phenolphthalein, pink base form         | -
C14H15N3O3S(aq)      | methyl orange, red acid form            | -
C14H14N3O3S-(aq)     | methyl orange, yellow base form         | -
C27H27Br2O5S-(aq)    | bromothymol blue, yellow acid form      | -
C27H26Br2O5S-2(aq)   | bromothymol blue, blue base form        | -

# ---- Metals
Mg(s)                | magnesium                               | =
Al(s)                | aluminum                                | =
Zn(s)                | zinc                                    | =
Fe(s)                | iron                                    | =
Pb(s)                | lead                                    | =
Cu(s)                | copper                                  | =
Ag(s)                | silver                                  | =

# ---- Oxides and hydroxides
NaOH(s)              | sodium hydroxide                        | =
MgO(s)               | magnesium oxide                         | MgO, cr macrocrystal (periclase)
Mg(OH)2(s)           | magnesium hydroxide                     | =
Ca(OH)2(s)           | calcium hydroxide                       | =
Ba(OH)2:8H2O(s)      | barium hydroxide octahydrate            | =
Al(OH)3(s)           | aluminum hydroxide                      | Al(OH)3, am
Zn(OH)2(s)           | zinc hydroxide                          | Zn(OH)2, cr3 epsilon
Fe(OH)2(s)           | iron(II) hydroxide                      | Fe(OH)2, cr precipitated
Fe(OH)3(s)           | iron(III) hydroxide                     | Fe(OH)3, cr precipitated
CuO(s)               | copper(II) oxide                        | =
Cu(OH)2(s)           | copper(II) hydroxide                    | =
Ag2O(s)              | silver oxide                            | =
Pb(OH)2(s)           | lead(II) hydroxide                      | Pb(OH)2, cr2 precipitated

# ---- Chlorides and iodides
NaCl(s)              | sodium chloride                         | =
KCl(s)               | potassium chloride                      | =
NH4Cl(s)             | ammonium chloride                       | =
CaCl2(s)             | calcium chloride                        | =
BaCl2:2H2O(s)        | barium chloride dihydrate               | =
FeCl3:6H2O(s)        | iron(III) chloride hexahydrate          | =
KI(s)                | potassium iodide                        | KI, cr
AgCl(s)              | silver chloride                         | =
AgI(s)               | silver iodide                           | =
PbCl2(s)             | lead(II) chloride                       | =
PbI2(s)              | lead(II) iodide                         | =
CuCl(s)              | copper(I) chloride                      | =
CuI(s)               | copper(I) iodide                        | =
I2(s)                | iodine                                  | =
Cu2(OH)3Cl(s)        | basic copper(II) chloride               | -
Zn5(OH)8Cl2(s)       | basic zinc chloride                     | -
PbOHCl(s)            | basic lead(II) chloride                 | PbClOH, cr

# ---- Nitrates
AgNO3(s)             | silver nitrate                          | =
Pb(NO3)2(s)          | lead(II) nitrate                        | =
NaNO3(s)             | sodium nitrate                          | =
KNO3(s)              | potassium nitrate                       | =
Ba(NO3)2(s)          | barium nitrate                          | =

# ---- Sulfates
Na2SO4(s)            | sodium sulfate                          | Na2SO4, cr
Na2SO4:10H2O(s)      | sodium sulfate decahydrate              | Na2SO4:10H2O, cr
K2SO4(s)             | potassium sulfate                       | K2SO4, cr
(NH4)2SO4(s)         | ammonium sulfate                        | =
MgSO4:7H2O(s)        | magnesium sulfate heptahydrate          | =
CaSO4:2H2O(s)        | calcium sulfate dihydrate               | CaSO4:2H2O, cr selenite
BaSO4(s)             | barium sulfate                          | =
ZnSO4:7H2O(s)        | zinc sulfate heptahydrate               | =
FeSO4:7H2O(s)        | iron(II) sulfate heptahydrate           | =
CuSO4:5H2O(s)        | copper(II) sulfate pentahydrate         | =
Ag2SO4(s)            | silver sulfate                          | =
PbSO4(s)             | lead(II) sulfate                        | =
KAl(SO4)2:12H2O(s)   | potassium alum                          | =
Cu4(OH)6SO4(s)       | basic copper(II) sulfate                | CuSO4:3Cu(OH)2, cr brochantite
Zn4(OH)6SO4(s)       | basic zinc sulfate                      | -

# ---- Carbonates
Na2CO3(s)            | sodium carbonate                        | Na2CO3, cr
Na2CO3:10H2O(s)      | sodium carbonate decahydrate            | Na2CO3:10H2O, cr
NaHCO3(s)            | sodium hydrogen carbonate               | NaHCO3, cr
MgCO3:3H2O(s)        | magnesium carbonate trihydrate          | MgCO3:3H2O, cr nesquehonite
CaCO3(s)             | calcium carbonate                       | CaCO3, cr calcite
BaCO3(s)             | barium carbonate                        | BaCO3, cr witherite
ZnCO3(s)             | zinc carbonate                          | =
FeCO3(s)             | iron(II) carbonate                      | FeCO3, cr siderite
Ag2CO3(s)            | silver carbonate                        | =
PbCO3(s)             | lead(II) carbonate                      | =
Pb3(CO3)2(OH)2(s)    | basic lead(II) carbonate                | -
Cu2CO3(OH)2(s)       | basic copper(II) carbonate              | CuCO3:Cu(OH)2, cr malachite

# ---- Phosphates
KH2PO4(s)            | potassium dihydrogen phosphate          | =
Na2HPO4(s)           | disodium hydrogen phosphate             | =
Na2HPO4:12H2O(s)     | disodium hydrogen phosphate dodecahydrate | =
MgHPO4:3H2O(s)       | magnesium hydrogen phosphate trihydrate | -
Mg3(PO4)2:8H2O(s)    | magnesium phosphate octahydrate         | -
MgNH4PO4:6H2O(s)     | magnesium ammonium phosphate hexahydrate | =
CaHPO4:2H2O(s)       | calcium hydrogen phosphate dihydrate    | =
Ca3(PO4)2(s)         | calcium phosphate                       | Ca3(PO4)2, cr beta, low temp. form
Ca5(PO4)3OH(s)       | hydroxyapatite                          | 2 x Ca10(PO4)6(OH)2, cr hydroxyapatite
BaHPO4(s)            | barium hydrogen phosphate               | =
AlPO4:2H2O(s)        | aluminum phosphate dihydrate            | -
FePO4:2H2O(s)        | iron(III) phosphate dihydrate           | FePO4:2H2O, cr strengite
Fe3(PO4)2:8H2O(s)    | iron(II) phosphate octahydrate          | -
Zn3(PO4)2:4H2O(s)    | zinc phosphate tetrahydrate             | -
Cu3(PO4)2(s)         | copper(II) phosphate                    | -
Ag3PO4(s)            | silver phosphate                        | =
Pb3(PO4)2(s)         | lead(II) phosphate                      | =
PbHPO4(s)            | lead(II) hydrogen phosphate             | =
Pb5(PO4)3Cl(s)       | lead(II) chloride phosphate             | -
Pb5(PO4)3OH(s)       | lead(II) hydroxide phosphate            | -

# ---- Organic solids
KC8H5O4(s)           | potassium hydrogen phthalate            | -
C8H6O4(s)            | phthalic acid                           | -
CH3COONa:3H2O(s)     | sodium acetate trihydrate               | NaCH3COO:3H2O, cr
CH3COOAg(s)          | silver acetate                          | AgCH3COO, cr

# ---- Liquids
C2H5OH(l)            | ethanol                                 | =
C6H14(l)             | hexane                                  | -
H2SO4(l)             | sulfuric acid                           | =

# ---- Gases
H2(g)                | hydrogen                                | =
O2(g)                | oxygen                                  | =
N2(g)                | nitrogen                                | =
CO2(g)               | carbon dioxide                          | =
NH3(g)               | ammonia                                 | =
HCl(g)               | hydrogen chloride                       | =
SO2(g)               | sulfur dioxide                          | =
H2O(g)               | water vapor                             | =
C2H5OH(g)            | ethanol vapor                           | =
C6H14(g)             | hexane vapor                            | -
"""

Entry = namedtuple("Entry", "id name row share")
_STATE = {"aq": "ao", "s": "cr", "l": "l", "g": "g"}


def catalogue():
    """Every Substance by id. `row` is its NBS row or None; `share` is what to multiply it by."""
    table = lookup()
    result = {}
    for line in CATALOGUE.strip().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        substance_id, name, where = [cell.strip() for cell in line.split("|")]
        formula, form = split_id(substance_id)
        row, share = None, 1
        if where != "-":
            if where.startswith("2 x "):
                where, share = where[4:], 0.5
            key = (formula, _STATE[form]) if where == "=" else tuple(where.split(", ", 1))
            row = table[key]
            ours, theirs = composition(formula), composition(row.formula)
            if theirs != ({k: n / share for k, n in ours[0].items()}, ours[1] / share):
                raise ValueError(f"{substance_id} is matched with the NBS row for {row.formula}")
        if substance_id in result:
            raise ValueError(f"{substance_id} is listed twice")
        result[substance_id] = Entry(substance_id, name, row, share)
    return result


if __name__ == "__main__":
    entries = catalogue()
    print(f"{len(entries)} Substances, {sum(e.row is not None for e in entries.values())} in the "
          "NBS tables")
