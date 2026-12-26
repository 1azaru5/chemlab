"""A small solver for chemical equilibrium in water at 25 °C.

fetch_equilibria.py uses it to work out a constant from a measured solubility, and check_data.py to
see whether the data gives the known pH of buffer solutions. The game does not use it: the C++
library has its own solver.

Amounts are in mol per kg of water, constants are log10, and the activity of water is 1.
"""

import math

DEBYE_HUCKEL_A, DEBYE_HUCKEL_B = 0.5092, 0.3283  # water at 25 °C, with the ion size in ångström


def log10_activity_coefficient(charge, strength, activity=None):
    """The equation PHREEQC uses: WATEQ with its two parameters, Davies without them."""
    root = math.sqrt(strength)
    if activity:
        a, b = activity
        return (-DEBYE_HUCKEL_A * charge ** 2 * root / (1 + DEBYE_HUCKEL_B * a * root)
                + b * strength)
    if charge == 0:
        return 0.1 * strength
    return -DEBYE_HUCKEL_A * charge ** 2 * (root / (1 + root) - 0.3 * strength)


class Speciation:
    """The dissolved species for given totals of the master species.

    `species` has an entry (reaction, log10_k, charge, activity) per dissolved Substance. The reaction
    is a dictionary of master species for one mole of it; a master species has itself, and 0.
    """

    def __init__(self, species, totals, highest_strength=math.inf):
        self.species = species
        self.masters = sorted(totals)
        used = {name: entry for name, entry in species.items() if set(entry[0]) <= set(totals)}
        self.used = used
        x = {m: math.log10(max(abs(totals[m]), 1e-7)) for m in self.masters}  # log10 of activity
        x["H+(aq)"] = -7.0
        strength = 0.1
        for _ in range(400):
            gamma = {name: log10_activity_coefficient(e[2], min(strength, highest_strength), e[3])
                     for name, e in used.items()}
            step = self._step(x, gamma, totals)
            for m, change in step.items():
                x[m] += max(-1.0, min(1.0, change))
            new = min(1e3, 0.5 * sum(n * used[name][2] ** 2 for name, n in self.molality.items()))
            settled = abs(new - strength) < 1e-10 * max(new, 1e-6)
            strength = new if settled else 0.5 * (strength + new)
            if settled and all(abs(change) < 1e-10 for change in step.values()):
                break
        else:
            raise ArithmeticError("the equilibrium did not settle")
        self.activity = x
        self.strength = strength
        self.ph = -x["H+(aq)"]

    def _step(self, x, gamma, totals):
        """One Newton step. Leaves the molalities of all species in self.molality."""
        n = len(self.masters)
        off = [-totals[m] for m in self.masters]
        slope = [[0.0] * n for _ in range(n)]
        self.molality = {}
        for name, (reaction, log10_k, _, _) in self.used.items():
            log10_m = log10_k - gamma[name] + sum(c * x[m] for m, c in reaction.items())
            amount = 10 ** min(log10_m, 6.0)
            self.molality[name] = amount
            counts = [reaction.get(m, 0) for m in self.masters]
            for i, ci in enumerate(counts):
                if ci:
                    off[i] += ci * amount
                    for j, cj in enumerate(counts):
                        slope[i][j] += ci * cj * amount * math.log(10)
        return dict(zip(self.masters, _solve(slope, [-v for v in off])))

    def log10_ion_product(self, reaction):
        """Of a reaction written in master species."""
        return sum(c * self.activity[m] for m, c in reaction.items() if m in self.activity)


def _solve(matrix, right):
    """Gaussian elimination with row swaps."""
    n = len(right)
    rows = [row[:] + [value] for row, value in zip(matrix, right)]
    for i in range(n):
        best = max(range(i, n), key=lambda r: abs(rows[r][i]))
        rows[i], rows[best] = rows[best], rows[i]
        for r in range(i + 1, n):
            factor = rows[r][i] / rows[i][i]
            for c in range(i, n + 1):
                rows[r][c] -= factor * rows[i][c]
    result = [0.0] * n
    for i in reversed(range(n)):
        result[i] = (rows[i][n] - sum(rows[i][c] * result[c] for c in range(i + 1, n))) / rows[i][i]
    return result
