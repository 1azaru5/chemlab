# One Newton solver for aqueous equilibrium, with relaxation for slow steps

Each aqueous Phase is solved as a set of master species with mass-balance equations and formation constants, the method used by MINEQL and PHREEQC. A damped Newton iteration on the logarithms of the concentrations finds the composition. Acid-base, complexation and solubility are therefore the same calculation instead of separate rules that can disagree. Fast steps (acid-base, complexation) are always at equilibrium. Slow steps (precipitation, dissolving, gas exchange) move toward the solver's answer at a rate, so the end point is exact and the path takes realistic time.

Activity coefficients are on by default. Without them a 0.05 M potassium hydrogen phthalate buffer comes out noticeably above its certified pH of about 4.01, and students calibrating a pH meter would see the error. The solver can also run with ideal activities, so results can be compared with textbook problems that ignore them.

## Considered Options

- **Closed-form pH formulas for each case:** easy to check, but they fail as soon as a student mixes something the formulas did not expect, which breaks the Sandbox.
- **Gibbs energy minimisation:** more general, but slower, and it needs consistent free energies for every Substance.

## Consequences

- Constants come from public-domain databases distributed with USGS PHREEQC wherever they cover the Substance.
- The activity model is only trustworthy up to an ionic strength of about 1 mol/L. Concentrated stock acids are handled as Reagents with measured properties, not by extrapolating the model.
