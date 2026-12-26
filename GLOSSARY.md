# ChemLab

A realistic 3D virtual chemistry laboratory where undergraduate students conduct experiments with quantitatively accurate chemistry.

## Language

### Matter

**Element**:
One of the 118 chemical elements, with its periodic-table properties. Every Element can be browsed, but not every Element is available as a Reagent.
_Avoid_: Atom (when meaning the entry), material

**Substance**:
A specific chemical species in a specific form that can occupy a container, such as an Element in a handleable form (Fe filings, O₂ gas) or a compound.
_Avoid_: Chemical, material, ingredient

**Reagent**:
A Substance as stocked on the lab shelf, with a defined form and concentration (e.g. "1 M HCl(aq)"). Only realistically handleable Substances are Reagents.
_Avoid_: Stock, supply, item

### Equipment

**Apparatus**:
Any piece of lab equipment the student can use: glassware, heat sources, instruments, safety equipment.
_Avoid_: Tool, item, prop

**Container**:
An Apparatus that can hold Contents (beaker, flask, test tube, burette).
_Avoid_: Vessel, glass

**Contents**:
Everything currently inside a Container, made up of one or more Phases.
_Avoid_: Mixture, solution (unless it really is a single solution)

**Phase**:
A physically distinct region of a Container's Contents (gas headspace, a liquid layer, a solid precipitate), with its own Substances and amounts.
_Avoid_: Layer (except for liquid Phases), state

### Chemistry

**Reaction**:
A chemical change that turns some Substances into others, with a defined stoichiometry and heat change.
_Avoid_: Interaction, combination

**Reaction Rule**:
A general class of Reaction (acid-base, precipitation, redox, gas evolution) whose outcome follows from the Substances' own data rather than being written out case by case.
_Avoid_: Generic reaction, formula

**Curated Reaction**:
A specific Reaction written out explicitly, used where Reaction Rules can't predict the outcome (e.g. organic chemistry, rate-dependent behaviour).
_Avoid_: Scripted reaction, recipe

### Working in the lab

**Session**:
One continuous stretch of a student working in the lab, in either the Sandbox or a Guided Experiment.
_Avoid_: Run, game, playthrough

**Sandbox**:
The open lab mode, where any Reagent can be used with any Apparatus and there are no goals.
_Avoid_: Free play, creative mode

**Guided Experiment**:
An authored lab procedure with an objective, steps and success checks, carried out inside the same simulated lab as the Sandbox.
_Avoid_: Level, mission, lesson

**Lab Notebook**:
The student's own in-lab record of observations and readings, written by the student.
_Avoid_: Journal, log

**Experiment Log**:
The simulation's complete, hidden, true record of every action and value in a Session, used for grading and replay. Students never see it directly.
_Avoid_: History, telemetry

### Safety

**Hazard**:
A dangerous event in the lab (fire, toxic gas release, splash, thermal runaway, broken glassware) that has consequences.
_Avoid_: Accident, danger

**Safety Score**:
A running measure of how safely the student is working, lowered by Hazards and by breaking safety rules.
_Avoid_: Health, penalty

**Incident Report**:
The explanation shown when a severe Hazard ends a Session: what went wrong, why, and what the correct practice is.
_Avoid_: Game over screen, death screen
