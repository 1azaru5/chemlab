#!/usr/bin/env python3
"""Writes data/half_reactions.json from the electrode potentials in OpenStax Chemistry 2e.

    python3 tools/fetch_half_reactions.py

Every potential is compared with the one that Gibbs energies of formation give. Those are from the
NBS tables, and for the two iron ions from USGS Bulletin 2131. A difference of more than 10 mV gets
a note.
"""

import html
import re
import sys

sys.dont_write_bytecode = True
from fetch_catalogue import catalogue  # noqa: E402
from fetch_common import fetch_text, quantity, write_data  # noqa: E402

FARADAY = 96.48533212  # kJ/(mol V)

# id | our reaction | the row in appendix L
TABLE = """
Ag+/Ag     | Ag+ + e- = Ag(s)                    | Ag++e−⟶Ag
Al+3/Al    | Al+3 + 3 e- = Al(s)                 | Al3++3e−⟶Al
Cu+2/Cu+   | Cu+2 + e- = Cu+                     | Cu2++e−⟶Cu+
Cu+2/Cu    | Cu+2 + 2 e- = Cu(s)                 | Cu2++2e−⟶Cu
Cu+/Cu     | Cu+ + e- = Cu(s)                    | Cu++e−⟶Cu
Fe+2/Fe    | Fe+2 + 2 e- = Fe(s)                 | Fe2++2e−⟶Fe
Fe+3/Fe+2  | Fe+3 + e- = Fe+2                    | Fe3++e−⟶Fe2+
H+/H2      | 2 H+ + 2 e- = H2(g)                 | 2H3O++2e−⟶H2+2H2O
I2/I-      | I2(s) + 2 e- = 2 I-                 | I2+2e−⟶2I−
Mg+2/Mg    | Mg+2 + 2 e- = Mg(s)                 | Mg2++2e−⟶Mg
O2/H2O     | O2(g) + 4 H+ + 4 e- = 2 H2O(l)      | O2+4H++4e−⟶2H2O
Pb+2/Pb    | Pb+2 + 2 e- = Pb(s)                 | Pb2++2e−⟶Pb
Zn+2/Zn    | Zn+2 + 2 e- = Zn(s)                 | Zn2++2e−⟶Zn
"""


def side(text, sign):
    """One side of a reaction. A name without a form is an ion in water."""
    reaction = {}
    for part in text.split(" + "):
        count, name = re.match(r"(?:(\d+) )?(\S+)$", part).groups()
        if name != "e-" and not name.endswith(")"):
            name += "(aq)"
        reaction[name] = sign * int(count or 1)
    return reaction


def potentials():
    """The potential in volts by the text of the row in appendix L."""
    page = fetch_text("https://openstax.org/books/chemistry-2e/pages/"
                      "l-standard-electrode-half-cell-potentials", "openstax/l.html")
    result = {}
    for row in re.findall("<tr.*?</tr>", page, re.S):
        cells = [re.sub(r"\s", "", html.unescape(re.sub("<[^>]+>", "", cell)))
                 for cell in re.findall("<t[dh].*?</t[dh]>", row, re.S)]
        if len(cells) == 2 and re.fullmatch(r"[+−]?\d\.\d+", cells[1]):
            # The page has every formula twice: once to show and once for screen readers.
            result[cells[0][:len(cells[0]) // 2]] = float(cells[1].replace("−", "-"))
    return result


def main():
    names, table = catalogue(), potentials()
    result = []
    for line in TABLE.strip().splitlines():
        name, text, row = [cell.strip() for cell in line.split("|")]
        left, right = text.split(" = ")
        reaction = side(left, -1) | side(right, 1)
        electrons = -reaction["e-"]
        gibbs = sum(c * names[n].row.dGf for n, c in reaction.items() if n != "e-")
        implied = -gibbs / (electrons * FARADAY)
        note = None
        if abs(implied - table[row]) > 0.010:
            note = f"Gibbs energies of formation give {implied:.3f} V"
        result.append({"id": name, "reaction": reaction,
                       "standard_potential": quantity(table[row], "V", "openstax_chemistry", note)})
        print(f"{name:10} {table[row]:8.4f} V   from Gibbs energies {implied:8.4f} V")
    write_data("half_reactions.json", {"half_reactions": result})


if __name__ == "__main__":
    main()
