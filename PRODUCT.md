# Product

## Platform

ChemLab is a desktop program made with Godot 4.8, not a website and not a phone app. The interface is GDScript in `game/screens/` and `game/lab/prompt.gd`, with one Theme in `game/screens/lab_ui.gd`.

## Users

High school students, university students and hobbyists who work alone at a laptop with keyboard and mouse. They prepare for a lab course, repeat an experiment from it, or try something out. What they know ranges from high school chemistry to a first-year university course, and they may never have played a first-person game.

## Product Purpose

A first-person 3D chemistry lab with quantitatively accurate chemistry. The student takes glassware and Reagents, pours, heats, titrates and weighs, reads the instruments, and writes the readings down. Success is a student who can carry out the procedure, read a burette, work out the result with its error, and work safely.

## Positioning

The amounts, heat, pH, solubility and speed of every Reaction are calculated while the student works, from published data, with a recorded source for every value. No Reaction is a scripted animation.

## Operating Context

- Two ways to work: the Sandbox without goals, and four Guided Experiments with steps, a Lab Notebook, a grade and a report file.
- The student switches all the time between the lab in 3D, where the HUD must not cover the work, and full screens: catalog, Lab Notebook with calculator, periodic table, instructions, report.
- The room is bright: white walls, light wood, black benches. The HUD has to be readable over all of them.
- Offline, single player, no accounts.

## Capabilities and Constraints

- Minimum computer: 2-core i5-6300U, 8 GB, Intel HD 520, 1366×768, at 60 frames per second. No blur, no moving decoration, few draw calls.
- Windows from 1024×768 to 1920×1080 and text sizes up to 1.3 times.
- The words of `GLOSSARY.md` are binding on screen.
- What is hidden from the student stays hidden: the Experiment Log, true values, and which response to a Hazard is right.
- Code is MIT, assets are CC BY. One bundled font family under an open licence is allowed. Other downloaded assets are not.

## Brand Commitments

- The name ChemLab. The logo is a C that is also a round glass with liquid in it. Its files are in `docs/pictures/logo/`, and `art/logo/build.py` draws them. Use them as they are, `logo.svg` on light and `logo-on-dark.svg` on dark backgrounds.
- Voice: plain, short sentences that say what happens and what to do. No jokes, no exclamation marks, no gamification.

## Evidence on Hand

- The lab itself: pictures in `docs/pictures/`, and the real room and Apparatus in `game/assets/`.
- Real content for every screen in `data/`: 118 Elements, 46 Reagents, 37 Apparatus, 4 Guided Experiments.
- There are no users, testimonials, partner schools or results to quote.

## Product Principles

1. The student reads the instrument. The interface never gives away a value the student should read.
2. The work stays in view. Whatever floats over the lab keeps to the edges.
3. The colour and form of a Hazard are used only for Hazards and errors.
4. Every number can be traced to its source.
5. It runs well on an old laptop.

## Accessibility & Inclusion

- Everything works by keyboard alone, with a focus that is always visible.
- Text can be enlarged. No meaning is carried by colour alone.
- Text contrast of at least 4.5:1.
