# Data that is not freely licensed

ChemLab is under the MIT licence. Every value in `data/` names its source, and `data/sources.json` has the licence of each source. `NOTICE` in the project root holds the credits and notices that the open sources ask for. This page says what was replaced, and lists the values whose source is not open.

A single measured number is a fact, and in most countries facts have no copyright. That is why these values are cited here and not left out. A collection of numbers can be protected, though, so ChemLab uses open sources for whole tables. This page is not legal advice.

## What was replaced in December 2026

| Old source | Values | Now from |
|---|---|---|
| NBS tables of 1982, copyright ACS and AIP | 429 | 427 from NBS Technical Notes 270-3, 270-4, 270-6 and 270-8 (public domain), the notes that the 1982 tables grew out of. Two were removed, see below |
| CHNOSZ OBIGT, GPL-3 | 192 | 151 from the WORM database in AqEquil (MIT), 17 from Thermoddem, 2 from PHREEQC databases, 22 removed |
| IUPAC Digitized pKa Dataset, CC BY-NC | 1 | Prideaux 1917, which quotes Tizard's measurement of 1910 |

The two removed values are the enthalpy of formation and the entropy of Al(OH)₄⁻. The Technical Note has an enthalpy that disagrees by 11 kJ/mol with the measured enthalpy of the reaction in `equilibria.json`. The library does not need the two values, because it takes heats from the reaction.

The WORM file comes from the group that published much of the SUPCRT data. It uses the column layout of OBIGT and says that part of its reference list comes from there. Its authors publish it under the MIT licence, and ChemLab relies on that.

## What was left out or estimated

The last restricted values were removed or estimated on 2026-12-25.

- **CHNOSZ OBIGT, 22 values: removed.** They were 16 heat capacities, 2 volumes and 4 reaction enthalpies of minor dissolved species, mostly metal carbonate complexes, and none of the four Guided Experiments depends on them. A missing heat capacity counts as 0, a missing volume is estimated by the library, and a reaction without an enthalpy gives no heat. `phreeqc.dat` has a volume for ZnCl₄²⁻, but it is out of line with the other zinc chlorides, so it is not used.
- **Shalaby and Mohamed 2020, 4 values: replaced by our own estimates.** They are the colors of both forms of methyl orange and bromothymol blue. The estimates use published peaks, not the curves of that paper, and `tools/fetch_spectra.py` shows how they are made:

| Dye form | Peak | Height, L/(mol cm) | Shape of the band |
|---|---|---|---|
| Methyl orange, yellow | 464 nm, CC BY paper PMC12304082 | 21600, same paper | From the range of 350 to 550 nm that Wikipedia gives |
| Methyl orange, red | 507 nm, PubChem | Our judgement: twice the yellow form | As the yellow form |
| Bromothymol blue, yellow | 433 nm, supplier specifications | From the absorbance that several suppliers specify at pH 5.8 | As methyl orange |
| Bromothymol blue, blue | 616 nm, supplier specifications | From the absorbance that several suppliers specify at pH 7.6 | As the measured band of phenolphthalein, a dye of the same family |

The supplier specifications were read from search results, not from the data sheets themselves.

## Other sources without an open licence

These were not part of the replacement, and stay. ChemLab cites single facts from each of them.

| Source | Values | Terms |
|---|---|---|
| `noaa_cameo` | 42 | Free for the safe handling of chemicals; part of the data belongs to others |
| `haz_map` | 37 | Copyright Haz-Map |
| `pubchem_ghs` | 27 | Collected by the US government from several authorities |
| `handbook_mineralogy` | 7 | Copyright Mineral Data Publishing, free to read |
| `bjerrum_1932` | 4 | Free download from the Royal Danish Academy |
| `tamura_1996` | 3 | Free access on J-STAGE; phenolphthalein, so the titration experiment depends on it |
| `iso_3819` | 3 | Copyright ISO; dimensions of beakers |
| `grevel_2012` | 1 | Copyright Mary Ann Liebert, free to read |
| Catalogues: `carolina_boat`, `dart_8j8`, `dwk_funnel`, `dwk_pyrex_4980`, `dwk_test_tube`, `fisher_ph`, `ohaus_ex423`, `whatman_42` | 9 | Copyright of the sellers; dimensions and specifications |

Values from Wikipedia are under CC BY-SA 4.0, which is open but asks that adapted material keeps the same licence. `prideaux_1917` is in the public domain in the United States because of its age; whether that holds in other countries was not checked.
