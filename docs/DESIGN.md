# ChemLab design

Status: agreed design, implementation started 2026-12-24.
Vocabulary: see [`GLOSSARY.md`](../GLOSSARY.md). How the parts fit together: see [`ARCHITECTURE.md`](ARCHITECTURE.md). Key decisions and their reasoning: see [`docs/adr/`](adr/).

## Vision

A realistic first-person 3D chemistry lab where high school students, university students and hobbyists do experiments with quantitatively accurate chemistry: correct products and stoichiometry, heat, pH, equilibria and kinetics. It should contain all the Elements and the apparatus of a real lab, built up in stages.

## Decisions

| Area | Decision |
|---|---|
| Audience | High school and university students, and hobbyists |
| Realism | High chemical realism and a full 3D lab |
| Platform | Desktop app (Windows/Mac/Linux) |
| Engine | Godot 4.8, Compatibility renderer with baked lighting ([ADR-0004](adr/0004-godot-4-on-a-minimum-spec-laptop.md), replacing Unreal Engine 5) |
| Minimum-spec target | Dell Latitude 7480: 2-core i5-6300U, 8 GB RAM, Intel HD Graphics 520, 1366×768. The full lab must run at 60 frames per second there (budgets in [`ARCHITECTURE.md`](ARCHITECTURE.md)) |
| Interaction | First-person: walk the lab and pick up, pour, heat and stir with a mouse-driven hand; close-up mode for precise tasks (burette dripping, meniscus reading) |
| Elements | All 118 Elements can be browsed in a periodic table with full properties. The shelf holds only realistically handleable Reagents (compounds, solutions, usable elemental forms); superheavy and highly radioactive elements appear in the table only |
| Modes | Sandbox first; Guided Experiments built on top as scripted paths through the same simulation |
| Reaction model | Substance data + Reaction Rules + equilibrium solver + Curated Reactions ([ADR-0003](adr/0003-data-plus-rules-plus-curated-reactions.md)) |
| Sim architecture | Separate C++ chemistry library with no engine dependency, unit-tested on its own; Godot wraps it as an extension ([ADR-0002](adr/0002-engine-free-chemistry-core.md)) |
| Container model | A Container's Contents are a set of Phases (gas headspace, one or more liquid layers, solids), each with its own Substances and amounts |
| Time | True speed by default, with fast-forward (e.g. 10×, 60×); reaction rates stay physically correct; a Hazard automatically stops fast-forward |
| Measurement | Real instrument resolution and noise (balance ±0.001 g, burette read to 0.05 mL at the meniscus, pH meter needs calibrating); students must do real error analysis |
| Hazards | Full Hazards: fire, toxic gas, splashes, thermal runaway, broken glassware. PPE and fume-hood rules enforced; Safety Score tracked |
| Hazard consequences | Escalating and recoverable: minor Hazards lower the Safety Score and leave a mess; the student can respond (fire extinguisher, eyewash, fume hood); a severe Hazard ends the Session with an Incident Report explaining what went wrong and the correct practice |
| Recording | Students write their own Lab Notebook in the lab. The simulation keeps a hidden Experiment Log of every action and value, used for grading and replay |
| Multi-user | Standalone, single-player, offline. Guided Experiments graded locally; the result can be exported as a report file |
| Distribution | Free and open source |
| Licence | MIT for code, CC-BY for assets. Godot is MIT-licensed too |
| Chemical data | Openly licensed sources only (PubChem, Wikidata, NASA/Burcat thermo polynomials, public-domain USGS/EPA/NBS tables, hand-checked textbook values); record a source for every value. Not the CRC Handbook |
| 3D assets | Made by us in Blender, released CC-BY. No Fab/Megascans in the repo |
| Content boundary | The reaction catalog is curated for teaching and leaves out synthesis routes for explosives, chemical weapons and drugs |

## First version scope

### Apparatus: general-chemistry bench
- Glassware: beaker, Erlenmeyer flask, test tube, burette, pipette, graduated cylinder
- Heat sources: Bunsen burner, hot plate
- Instruments: analytical balance, pH meter, thermometer
- Safety: fume hood, PPE (goggles, gloves, lab coat), fire extinguisher, eyewash
- Plus whatever the four Guided Experiments need (coffee-cup calorimeter, filter funnel and paper, drying oven, gas collection setup)

### Guided Experiments (all four ship in v1)
1. Acid-base titration: standardize NaOH against KHP with an indicator or pH meter (burette, meniscus, pH/equilibrium, error)
2. Calorimetry: enthalpy of neutralization or dissolution in a coffee-cup calorimeter (heat, temperature)
3. Precipitation / gravimetric analysis: precipitate, filter, dry and weigh a solid such as BaSO₄ (solubility, Phases, balance)
4. Gas evolution: Mg + HCl, collect H₂ and find its molar volume (gas Phase, ideal gas law, flammability Hazard)

## Deferred until later
- Organic lab kit (reflux, distillation, separatory funnel, recrystallization, TLC)
- Analytical instruments (spectrophotometer, chromatography, rotary evaporator, NMR)
- Instructor platform: accounts, classes, assignments, dashboards, LMS integration
- Multiplayer lab partners
- VR

## Decided during implementation
- Build system, test framework, data format and report export: [ADR-0005](adr/0005-cmake-doctest-and-json-data.md)
- Phases in one Container share a temperature: [ADR-0006](adr/0006-one-temperature-per-contents.md)
- Equilibrium solver approach: [ADR-0007](adr/0007-equilibrium-by-newton-solver-with-relaxation.md)
- Liquids are drawn by a fill-level shader: [ADR-0008](adr/0008-liquids-are-drawn-by-a-fill-level-shader.md)
