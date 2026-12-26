"""The sounds of bench work, designed layer by layer: no recordings, everything is synthesized.

Writes a project file for the program sfx (MIT licence, needs NumPy), which renders it. Fetch it once:

    git clone https://github.com/owoevan-dev/sfx-skill .tools/sfx
    git -C .tools/sfx checkout d03796ab90a04088f92f037d23a3ba3906d3da16

Then:

    python3 art/sounds/bench.py build/sounds/bench.json
    python3 .tools/sfx/skills/sound-effects/scripts/sfx.py render build/sounds/bench.json --output build/sounds/render_1

Then listen to build/sounds/render_1/audition.html. docs/ARCHITECTURE.md says how a render gets into the game.

Times are in seconds, pitches in Hz, levels in dB.
"""

import random
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / ".tools/sfx/skills/sound-effects/scripts"))

from sfxkit import bp, decay, hp, lp, modal, noise, save, sound, thump, tone  # noqa: E402

# A glass vessel rings like a wine glass, 1 : 2.3 : 4.3 : 6.6, and never quite evenly.
VESSEL = [1, 1.07, 2.32, 2.47, 4.25, 6.63]
# A solid glass rod or a splinter: a bar free at both ends.
SPLINTER = [1, 2.76, 5.4, 8.93]

# The hand turns a flask at 9 radians a second (game/lab/hand.gd), so eight turns make a loop.
TURN_HZ = 9.0 / 6.28318530718
SWIRL_S = round(8 / TURN_HZ, 3)


def bubbles(start, length, rate, smallest, largest, slope, gain=0.0, env=None, filt=None, tremolo=None, depth=10):
    """Liquid falling into liquid: bubbles of these radii in mm. A low slope sounds like a stream, a high one like rain."""
    layer = {"source": {"type": "drops", "rate": rate, "r_min_mm": smallest, "r_max_mm": largest, "size_slope": slope,
                        "depth": depth},
             "start": start, "length": length, "gain_db": gain}
    for name, value in (("env", env), ("filter", filt), ("tremolo", tremolo)):
        if value is not None:
            layer[name] = value
    return layer


def touch(start, hz, gain, ring=22.0, length=0.09, hardness=0.6):
    """Glass meeting the worktop: the bench takes the ring away at once."""
    return modal(start, length, hz, ring, modes=6, hardness=hardness, gain=gain, detune=25, ratios=VESSEL)


def put_down(hz, weight_hz, weight, second, third):
    """The base lands on one edge, rocks onto the other and settles."""
    return [
        noise(0.0, 0.006, "white", env=decay(0.006, 0.0004), filt=bp(3200, 0.7), gain=-9),
        touch(0.0, hz, -5),
        thump(0.0, weight_hz * 1.7, weight_hz, 0.07, gain=weight, glide=0.03),
        noise(0.0, 0.045, "pink", env=decay(0.045, 0.001), filt=bp(weight_hz * 3.2, 0.9), gain=weight + 9),
        touch(second, hz * 1.04, -14, hardness=0.5),
        noise(second, 0.02, "pink", env=decay(0.02, 0.001), filt=bp(weight_hz * 3.6, 0.9), gain=weight - 2),
        touch(third, hz * 0.98, -22, hardness=0.4),
    ]


def shards(seed):
    """Glass gives way, then its pieces fall and thin out. Each piece is its own size."""
    dice = random.Random(seed)
    layers = [
        noise(0.0, 0.012, "white", env=decay(0.012, 0.0003), filt=hp(1800), gain=2),
        noise(0.0, 0.16, "white", env=decay(0.16, 0.001), filt=hp(3800), gain=-7),
        noise(0.0, 0.05, "pink", env=decay(0.05, 0.001), filt=bp(900, 0.8), gain=4),
        modal(0.0, 0.16, 1450, 45, modes=6, hardness=0.95, gain=-4, detune=60, ratios=VESSEL),
        modal(0.004, 0.14, 2130, 45, modes=6, hardness=0.95, gain=-6, detune=60, ratios=VESSEL),
    ]
    # Pieces land in uneven clusters, not one after another in step: some together, then a gap.
    at = 0.016
    for cluster in range(9):
        for _ in range(dice.choice((1, 2, 3, 5))):
            when = at + dice.uniform(0.0, 0.022 + 0.004 * cluster)
            layers.append(modal(round(when, 4), 0.09, round(dice.uniform(2300, 7600)), round(dice.uniform(22, 75)), modes=4,
                                hardness=0.95, gain=round(-6 - 21.0 * when - dice.uniform(0.0, 9.0), 1), detune=45,
                                ratios=SPLINTER))
        at += dice.expovariate(1.0 / (0.030 + 0.011 * cluster)) + 0.008
    return layers


def plink(hz, tick=-21):
    """One drop: a faint tick as it hits, then the bubble it traps, which rises in pitch as it closes."""
    return [
        noise(0.0, 0.004, "white", env=decay(0.004, 0.0005), filt=bp(5200, 0.8), gain=tick),
        tone(0.012, 0.075, [[0, hz, "exp"], [0.075, hz * 1.34]], env=decay(0.075, 0.0015), gain=-6),
        tone(0.017, 0.035, [[0, hz * 1.9, "exp"], [0.035, hz * 2.3]], env=decay(0.035, 0.001), gain=-20),
    ]


def slosh(depth):
    return {"rate_hz": TURN_HZ, "depth": depth}


SOUNDS = [
    sound("glass_down_small", "foley",
          "A flask, test tube or small beaker is put down on the bench. It should sound like glass, but not ring like a bell.",
          put_down(2650, 190, -13, 0.031, 0.058), variants=5,
          vary={"pitch_cents": 90, "time_pct": 14, "gain_db": 2.0}, trim_db=-5),

    sound("glass_down_large", "foley",
          "A large beaker or a full reagent bottle is put down: lower and heavier than the small one.",
          put_down(1480, 118, -6, 0.042, 0.081), variants=5,
          vary={"pitch_cents": 90, "time_pct": 14, "gain_db": 2.0}, trim_db=-3),

    sound("drop", "foley",
          "One drop from the burette, or one click while pouring. Heard hundreds of times in a titration, so short and quiet.",
          plink(1320), variants=8, vary={"pitch_cents": 260, "time_pct": 12, "gain_db": 1.5}, trim_db=-11),

    sound("pour_trickle", "foley",
          "A thin stream into a Container: a careful pour, or the burette wide open. Loops while it runs.",
          [bubbles(0, 5.0, 300, 0.9, 3.8, 2.4, gain=0, depth=6),
           bubbles(0, 5.0, 900, 0.4, 1.2, 2.5, gain=-13),
           noise(0, 5.0, "pink", filt=bp(2600, 0.7), gain=-24)],
          use="loop", loop={"seconds": 5.0}, variants=1, trim_db=-13),

    sound("pour_stream", "foley",
          "A full pour, close to splashing. Loops while it runs; the game can blend it with the trickle.",
          # Few big bubbles, of spread sizes: many of one size would sound like a steady note.
          [bubbles(0, 6.0, 1700, 1.0, 4.6, 2.4, gain=0, depth=6),
           bubbles(0, 6.0, 90, 3.4, 8.5, 2.6, gain=-7, depth=5),
           bubbles(0, 6.0, 5000, 0.4, 1.6, 2.5, gain=-10),
           noise(0, 6.0, "pink", filt=bp(1500, 0.5), gain=-13),
           noise(0, 6.0, "brown", filt=bp(240, 0.7), gain=-11)],
          use="loop", loop={"seconds": 6.0}, variants=1, trim_db=-9),

    sound("pour_solid", "foley",
          "Solid grains running into glass, from the bottle or the spatula: dry, with no water in it. Loops while it runs.",
          [bubbles(0, 5.0, 420, 0.28, 0.6, 1.0, gain=0, filt=hp(3500), depth=7),
           bubbles(0, 5.0, 1600, 0.2, 0.36, 1.0, gain=-9, filt=hp(6000), depth=7),
           noise(0, 5.0, "white", filt=bp(7000, 0.8), gain=-27)],
          use="loop", loop={"seconds": 5.0}, variants=1, trim_db=-15, crackle=True),

    sound("swirl", "foley",
          "Liquid going round in a flask that is swirled or stirred, about one and a half turns a second. Loops while R is held.",
          [noise(0, SWIRL_S, "pink", filt=bp(620, 0.8), gain=-4) | {"tremolo": slosh(0.75)},
           noise(0, SWIRL_S, "brown", filt=bp(260, 0.8), gain=0) | {"tremolo": slosh(0.6)},
           bubbles(0, SWIRL_S, 26, 1.6, 4.2, 1.5, gain=-9, tremolo=slosh(0.6), depth=4)],
          use="loop", loop={"seconds": SWIRL_S}, variants=1, trim_db=-17),

    sound("rod_touch", "foley",
          "The stirring rod lightly touches the inside of the glass. The game would play it now and then while stirring.",
          [modal(0.0, 0.17, 3350, 70, modes=6, hardness=0.55, gain=-6, detune=25, ratios=VESSEL),
           modal(0.0, 0.05, 5100, 40, modes=3, hardness=0.6, gain=-15, detune=20, ratios=SPLINTER[:3]),
           noise(0.0, 0.004, "white", env=decay(0.004, 0.0004), filt=bp(4500, 0.8), gain=-18)],
          variants=6, vary={"pitch_cents": 140, "time_pct": 10, "gain_db": 2.5}, trim_db=-12),

    sound("burner_light", "foley",
          "The Bunsen burner is lit: a breath of gas, then the soft whoomp as it catches.",
          [noise(0.0, 0.26, "white", env=[[0, 0, "cos"], [0.05, 0.6], [0.2, 0.7, "cos"], [0.26, 0]], filt=hp(3000), gain=-19),
           thump(0.17, 150, 62, 0.26, gain=-5, glide=0.12),
           noise(0.17, 0.42, "pink", env=[[0, 0, "cos"], [0.035, 1, "db"], [0.42, 0]],
                 filt={"type": "lowpass", "cutoff": [[0, 1700, "exp"], [0.3, 380]], "q": 0.7}, gain=2),
           noise(0.24, 0.75, "pink", env=[[0, 0, "cos"], [0.12, 1, "cos"], [0.75, 0]], filt=bp(520, 0.6), gain=-7)],
          variants=3, vary={"pitch_cents": 80, "time_pct": 7, "cutoff_cents": 120, "gain_db": 1.0}, trim_db=-4),

    sound("burner_flame", "foley",
          "The burner's steady flame: a soft roar with no note in it. Loops while it burns, louder at a higher setting.",
          [noise(0, 6.0, "pink", filt=bp(430, 0.5), gain=-2),
           noise(0, 6.0, "brown", filt=lp(170), gain=-7),
           noise(0, 6.0, "white", filt=bp(3600, 0.6), gain=-24),
           {"source": {"type": "wind", "band_hz": 210, "turbulence": 0.13, "gust_hz": 2.0}, "start": 0, "length": 6.0,
            "gain_db": -8}],
          use="loop", loop={"seconds": 6.0}, variants=1, trim_db=-18),

    sound("burner_out", "foley",
          "The gas is turned off: a small soft pop and the flame is gone.",
          [noise(0.0, 0.07, "pink", env=[[0, 0, "cos"], [0.02, 1, "cos"], [0.07, 0]], filt=bp(480, 0.6), gain=-6),
           thump(0.055, 235, 105, 0.09, gain=-5, glide=0.04),
           noise(0.055, 0.03, "pink", env=decay(0.03, 0.001), filt=bp(900, 0.7), gain=0)],
          variants=3, vary={"pitch_cents": 90, "time_pct": 8, "gain_db": 1.0}, trim_db=-8),

    sound("glass_break", "foley",
          "Glass breaks, dropped or cracked by heat, and the pieces scatter. The loudest sound of the set, so that it is noticed.",
          shards(7), variants=4, vary={"pitch_cents": 160, "time_pct": 16, "gain_db": 4.0}, trim_db=2, crackle=True),
]

FLOWS = [
    {"name": "drop by drop", "sounds": ["drop"] * 6, "gap": 0.45},
    {"name": "clearing the bench", "sounds": ["glass_down_small", "glass_down_large", "glass_down_small", "glass_down_small"],
     "gap": 0.5},
    {"name": "stirring with the rod", "sounds": ["rod_touch"] * 5, "gap": 0.35},
    {"name": "burner on and off", "sounds": ["burner_light", "burner_out"], "gap": 0.6},
]

if __name__ == "__main__":
    target = Path(sys.argv[1])
    target.parent.mkdir(parents=True, exist_ok=True)
    save(str(target), "ChemLab: bench work", SOUNDS, seed=20261226, flows=FLOWS,
         level={"mode": "match", "ceiling_dbtp": -1, "limit_db": 6, "target_lufs": -20},
         style={"space": {"size": 0.7, "decay": 0.35, "mix": 0.06}},
         notes="A quiet school laboratory. Realistic, close and unexaggerated. Black worktops, thin borosilicate glass.")
    print(f"{target}: {len(SOUNDS)} sounds")
