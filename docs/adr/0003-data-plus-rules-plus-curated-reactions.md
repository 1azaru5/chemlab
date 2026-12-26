# Reactions come from Substance data, Reaction Rules, and Curated Reactions

Outcomes of mixing are not hand-written per combination. Each Substance carries thermodynamic and chemical data (ΔHf°, S°, solubility, pKa, E°). General Reaction Rules (acid-base, precipitation, redox, gas evolution) plus an equilibrium solver derive products, amounts, pH and heat from that data. Curated Reactions are written by hand only where the rules can't predict the outcome (organic chemistry, rate-dependent behaviour).

## Considered Options

- **Curated database only:** predictable, but any combination nobody wrote out does nothing, which breaks the Sandbox.
- **First-principles prediction (quantum chemistry or ML):** too slow and unreliable for real-time use.

## Consequences

- Every data value needs an openly licensed, recorded source (PubChem, Wikidata, NASA/Burcat polynomials, hand-checked textbook values), not the CRC Handbook.
- The reaction catalog is deliberately curated for teaching: no synthesis routes for explosives, chemical weapons or drugs.
