#!/usr/bin/env python3
"""Draw the ChemLab logo and write it to docs/pictures/logo/, and the icon of the game to game/screens/pictures/.

The mark is a C that is also a round glass seen from the side. The gap in the C is its mouth, and
the liquid stands just below the lower lip. Its surface curves down like a real meniscus, because
reading a meniscus is what a student does in ChemLab.

Needs fonttools, resvg-py and pillow, for example in a virtual environment:
    python3 -m venv /tmp/logo && /tmp/logo/bin/pip install fonttools resvg-py pillow
    /tmp/logo/bin/python art/logo/build.py
"""
import io
import math
import pathlib

import resvg_py
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "docs/pictures/logo"
GAME = ROOT / "game/screens/pictures"
FONT = TTFont(ROOT / "game/screens/fonts/SourceSans3-Semibold.ttf")

# From game/screens/lab_ui.gd: accent, cap, text, ground.
BLUE, NAVY, WHITE, GROUND = "#6fb8f2", "#17497a", "#f2f4f5", "#1a1d20"
MIDDLE = 256.0


def numbers(*values):
    return " ".join(f"{value:.2f}".rstrip("0").rstrip(".") for value in values)


def on_circle(radius, degrees):
    angle = math.radians(degrees)
    return MIDDLE + radius * math.cos(angle), MIDDLE + radius * math.sin(angle)


def glass(color, width, lip=2, top=316, radius=208):
    """The C: a ring from the lower lip clockwise to the upper end."""
    inner = radius - width
    return (f'<path fill="{color}" d="M{numbers(*on_circle(radius, lip))}A{radius} {radius} 0 1 1 {numbers(*on_circle(radius, top))}'
            f'L{numbers(*on_circle(inner, top))}A{inner} {inner} 0 1 0 {numbers(*on_circle(inner, lip))}Z"/>')


def liquid(color, radius, level, climb):
    """`level` is the bottom of the meniscus. At the glass the liquid climbs `climb` higher."""
    edge = level - climb
    half = math.sqrt(radius ** 2 - (edge - MIDDLE) ** 2)
    return (f'<path fill="{color}" d="M{numbers(MIDDLE - half, edge)}'
            f'C{numbers(MIDDLE - half * .9, edge + climb * .72, MIDDLE - half * .55, level, MIDDLE, level)}'
            f'S{numbers(MIDDLE + half * .9, edge + climb * .72, MIDDLE + half, edge)}'
            f'A{radius} {radius} 0 0 1 {numbers(MIDDLE - half, edge)}Z"/>')


def mark(line, fill):
    return glass(line, 46) + liquid(fill, 144, 308, 32)


def small_mark(line, fill):
    """For 32 pixels and less: a heavier glass, and no gap between it and the liquid."""
    return liquid(fill, 156, 300, 34) + glass(line, 56)


def words(text, x, baseline, cap_height, color):
    """Text as outlines, so that nobody needs the font. Returns the path and where it ends."""
    glyphs, names = FONT.getGlyphSet(), FONT.getBestCmap()
    scale = cap_height / FONT["OS/2"].sCapHeight
    pen = SVGPathPen(glyphs, lambda value: f"{value:.2f}".rstrip("0").rstrip("."))
    for letter in text:
        name = names[ord(letter)]
        glyphs[name].draw(TransformPen(pen, (scale, 0, 0, -scale, x, baseline)))
        x += glyphs[name].width * scale
    return f'<path fill="{color}" d="{pen.getCommands()}"/>', x


def svg(width, height, body, title="ChemLab"):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {numbers(width)} {numbers(height)}" role="img" aria-label="{title}">'
            f'<title>{title}</title>{body}</svg>\n')


def alone(line, fill):
    """The mark, cropped to its edges."""
    return svg(416, 416, f'<g transform="translate(-48 -48)">{mark(line, fill)}</g>')


def lockup(line, fill, text):
    """Mark and name. The name stands on the middle of the mark."""
    name, end = words("ChemLab", 486, 208 + 104, 208, text)
    return svg(end - 8, 416, f'<g transform="translate(-48 -48)">{mark(line, fill)}</g>{name}')


def icon(small=False):
    draw, scale = (small_mark, .96) if small else (mark, .8)
    shift = MIDDLE * (1 - scale)
    return svg(512, 512, f'<rect width="512" height="512" rx="112" fill="{GROUND}"/>'
                         f'<g transform="translate({numbers(shift, shift)}) scale({scale})">{draw(WHITE, BLUE)}</g>')


def picture(source, width, height=None):
    data = resvg_py.svg_to_bytes(svg_string=source, width=width, height=height or width)
    return Image.open(io.BytesIO(bytes(data))).convert("RGBA")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    files = {
        "logo.svg": lockup(NAVY, BLUE, GROUND), "logo-on-dark.svg": lockup(WHITE, BLUE, WHITE),
        "mark.svg": alone(NAVY, BLUE), "mark-on-dark.svg": alone(WHITE, BLUE),
        "mark-one-color.svg": alone(GROUND, GROUND),
        "icon.svg": icon(), "icon-small.svg": icon(small=True),
    }
    for name, source in files.items():
        (OUT / name).write_text(source, encoding="utf-8")
    sizes = {size: picture(icon(small=size <= 32), size) for size in (16, 24, 32, 48, 64, 128, 256, 512, 1024)}
    for size in (16, 32, 64, 256, 512, 1024):
        sizes[size].save(OUT / f"icon-{size}.png", optimize=True)
    windows = [sizes[size] for size in (256, 128, 64, 48, 32, 24, 16)]
    windows[0].save(OUT / "chemlab.ico", sizes=[one.size for one in windows], append_images=windows[1:])
    sizes[256].save(GAME / "icon.png", optimize=True)
    (GAME / "icon.ico").write_bytes((OUT / "chemlab.ico").read_bytes())
    print(f"wrote {len(list(OUT.iterdir()))} files to {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
