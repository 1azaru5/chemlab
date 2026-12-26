#!/usr/bin/env python3
"""How strongly coloured dissolved Substances absorb light, from published spectra.

    python3 tools/fetch_spectra.py           print the three numbers per Substance
    python3 tools/fetch_spectra.py --trace   read the curves from the published figures again

Used by fetch_substances.py. A monitor has three colours, so each spectrum becomes three decadic
molar absorptivities: the means over 600-700 nm (red), 500-600 nm (green) and 400-500 nm (blue).

No openly licensed spectra of methyl orange and bromothymol blue were found. ESTIMATES says how theirs
are estimated from published peaks. Two of the other spectra are printed as tables. The rest were read from figures by the code at the end
of this file, which needs Pillow and the program pdftoppm. Its output is kept in SPECTRA, so
nothing else depends on those two. Reading a curve adds an error of about 2 % of its peak.
"""

import io
import math
import subprocess
import sys
import zipfile

sys.dont_write_bytecode = True
from fetch_common import CACHE, PUBLIC_DOMAIN, fetch, source  # noqa: E402

source("chemlab_estimate", "ChemLab estimate", "docs/ARCHITECTURE.md", "MIT, our own",
       "No open source was found. The note of the entry says how the value was reached",
       retrieved="2026-12-24")
source("tamura_1996", "Z. Tamura, S. Abe, K. Ito and M. Maeda, Spectrophotometric Analysis of the "
       "Relationship between Dissociation and Coloration, and of the Structural Formulas of "
       "Phenolphthalein in Aqueous Solution, Analytical Sciences 12 (1996) 927",
       "https://www.jstage.jst.go.jp/article/analsci1985/12/6/12_6_927/_article",
       "Free access on J-STAGE; facts are cited",
       "Spectra in Fig. 1, 1e-5 mol/L in 1 cm; constants for 0.2 mol/L phosphate at 25 °C")
source("pai_2024", "S.-C. Pai, C.-H. Li and B. M. Stephens, Colorimetric Determination of Dissolved "
       "Oxygen: Assessment of Methodological Influences on Iodine Spectra, Isosbestic Point, "
       "Precision and Accuracy, ACS Omega 9 (2024) 47350, doi:10.1021/acsomega.4c09084",
       "https://europepmc.org/article/PMC/PMC11603272", "CC BY 4.0",
       "Molar absorptivities at 25 °C in Table 3, scans from 400 to 700 nm in Fig. 3a")
source("bjerrum_1932", "J. Bjerrum, Untersuchungen über Kupferammoniakverbindungen II, Det Kgl. "
       "Danske Videnskabernes Selskab, Mathematisk-fysiske Meddelelser XI, 10 (1932)",
       "https://gymarkiv.sdu.dk/MFM/kdvs/mfm%2010-19/mfm-11-10.pdf",
       "Free download from the Royal Danish Academy; facts are cited",
       "Tables 14 and 26: molar extinctions of each copper-ammonia ion")
source("nbs_circular_484", "K. S. Gibson, Spectrophotometry (200 to 1,000 millimicrons), National "
       "Bureau of Standards Circular 484 (1949)",
       "https://nvlpubs.nist.gov/nistpubs/Legacy/circ/nbscircular484.pdf", PUBLIC_DOMAIN,
       "Table 4, copper sulfate standard: 20.000 g CuSO4:5H2O and 10.0 mL H2SO4 per litre, 1 cm, "
       "25 °C")

FROM_400 = tuple(range(400, 701, 10))

# Absorbance of the NBS copper sulfate standard, 400 to 700 nm in steps of 10 nm. It holds 99.7 %
# of the copper that its mass says.
COPPER_STANDARD = (
    .0023, .0019, .0016, .0014, .0012, .0011, .0011, .0012, .0014, .0018, .0026, .0038, .0055,
    .0079, .0111, .0155, .0216, .0292, .0390, .0518, .0680, .0885, .1125, .143, .180, .224, .274,
    .332, .392, .459, .527)
COPPER_STANDARD_MOL_PER_L = 20.000 / 249.685 * 0.997

# Substance: (source, note, wavelengths in nm, molar absorptivities in L/(mol cm))
SPECTRA = {
    "Cu+2(aq)": (
        "nbs_circular_484", "", FROM_400,
        tuple(a / COPPER_STANDARD_MOL_PER_L for a in COPPER_STANDARD)),
    # Table 26, in 2 mol/L NH4NO3; at 480 and 465 nm the tail of the tetraammine ion (Table 14)
    # scaled to each ion's own value at 520 nm.
    "CuNH3+2(aq)": (
        "bjerrum_1932", "", (400, 546, 578, 590, 610, 630, 650, 676, 700),
        (0, 0, 1.9, 3.3, 5.0, 8.0, 10.9, 14.6, 18.0)),
    "Cu(NH3)2+2(aq)": (
        "bjerrum_1932", "Below 520 nm with the tail of the tetraammine ion",
        (400, 450, 465, 480, 520, 546, 578, 590, 610, 630, 650, 676, 700),
        (0, 0, 0.62, 1.13, 4.0, 6.8, 10.8, 13.1, 18.7, 23.0, 26.9, 29.2, 28.4)),
    "Cu(NH3)3+2(aq)": (
        "bjerrum_1932", "Below 520 nm with the tail of the tetraammine ion",
        (400, 450, 465, 480, 520, 546, 578, 590, 610, 630, 650, 676, 700),
        (0, 0, 1.01, 1.83, 6.5, 13.8, 27.8, 33.1, 37.7, 40.9, 39.6, 37.7, 36.4)),
    "Cu(NH3)4+2(aq)": (
        "bjerrum_1932", "In water",
        (400, 450, 465, 480, 530, 546, 574, 600, 620, 640, 660, 690, 700),
        (0, 0, 4.3, 7.8, 32.4, 40.3, 50.4, 51.6, 48.5, 43.6, 38.6, 31.3, 28.8)),
    # Table 3 up to 476 nm, then Fig. 3a scaled to 722 L/(mol cm) at 460 nm for iodine. The scan of
    # triiodide leaves the figure below 432 nm; the value at 400 nm continues the straight line of
    # log(absorptivity) through 430 and 456 nm.
    "I2(aq)": (
        "pai_2024", "", (400, 410, 420, 430, 456, 460, 466, 470, 476, 490, 500, 510, 520, 530,
                            540, 550, 560, 570, 580, 590, 600, 620, 650, 700),
        (222, 317, 426, 540, 717, 722, 717, 706, 680, 584, 499, 411, 326, 251, 190, 141, 99, 79,
         62, 50, 40, 23, 14, 8)),
    "I3-(aq)": (
        "pai_2024", "Between 400 and 430 nm continued on a logarithmic scale",
        (400, 415, 430, 456, 460, 466, 470, 476, 490, 500, 510, 520, 530, 540, 550, 560, 570, 580,
         590, 600, 620, 650, 700),
        (5913, 3833, 2484, 1171, 1022, 819, 703, 556, 316, 224, 177, 150, 132, 119, 105, 95, 79, 62,
         50, 40, 23, 14, 8)),
    "C20H12O4-2(aq)": (
        "tamura_1996", "Read from Fig. 1, the curve at pH 11.5", (400, 420, 430, 440, 450, 460, 470,
                                                               480, 490, 500, 510, 520, 530, 540,
                                                               550, 560, 570, 580, 590, 600, 610,
                                                               620, 700),
        (0, 500, 1000, 1500, 2000, 2900, 4000, 5600, 7900, 10800, 14500, 18700, 23800, 30600, 36600,
         34000, 20500, 9200, 3800, 1500, 400, 0, 0)),
}


def mean(wavelengths, values, start, end):
    """The mean of a curve given at points, over a band of wavelengths."""
    def at(x):
        for (a, fa), (b, fb) in zip(points, points[1:]):
            if a <= x <= b:
                return fa + (fb - fa) * (x - a) / (b - a)
        raise ValueError(f"{x} nm is outside the spectrum")
    points = list(zip(wavelengths, values))
    inside = [start, *(x for x in wavelengths if start < x < end), end]
    return sum((at(a) + at(b)) / 2 * (b - a) for a, b in zip(inside, inside[1:])) / (end - start)


# ---- Estimated spectra -------------------------------------------------------------------

# Each dye has one band in visible light. Its peak is published, its shape is not, so the shape is
# estimated: half widths at half height towards violet and towards red, in 1/cm.
#
# Methyl orange absorbs from 350 to 550 nm (Wikipedia). Taking the ends of that range as 2 % of the
# peak gives the two half widths of its yellow form.
_TO_TWO_PERCENT = math.sqrt(math.log(50) / math.log(2))
_AZO = ((1e7 / 350 - 1e7 / 464) / _TO_TWO_PERCENT, (1e7 / 464 - 1e7 / 550) / _TO_TWO_PERCENT)

# Bromothymol blue. Suppliers specify the absorbance of 1 % (10 g/L) in 1 cm: 260 to 300 at 433 nm and
# pH 5.8, and 470 to 520 at 616 nm and pH 7.6. The middle of each range, times 62.44 for 624.4 g/mol,
# is divided by the share of the dye that has this form at that pH with the constant of
# avdeef_2023, 7.12 at an ionic strength of 0.1 mol/L.
_BLUE_PK = 7.12
_YELLOW_PEAK = 280 * 62.44 / (1 / (1 + 10 ** (5.8 - _BLUE_PK)))
_BLUE_PEAK = 495 * 62.44 / (1 / (1 + 10 ** (_BLUE_PK - 7.6)))


def _band(peak_nm, height, to_violet, to_red):
    def at(nm):
        away = 1e7 / nm - 1e7 / peak_nm
        return height * 0.5 ** ((away / (to_violet if away > 0 else to_red)) ** 2)
    return tuple(at(nm) for nm in FROM_400)


def _like_phenolphthalein(peak_nm, height):
    """The measured band of the pink form of phenolphthalein, a dye of the same family, moved."""
    _, _, wavelengths, values = SPECTRA["C20H12O4-2(aq)"]
    points = sorted((1e7 / nm - 1e7 / 550, value / max(values)) for nm, value in zip(wavelengths, values))

    def at(nm):
        away = 1e7 / nm - 1e7 / peak_nm
        for (a, fa), (b, fb) in zip(points, points[1:]):
            if a <= away <= b:
                return height * (fa + (fb - fa) * (away - a) / (b - a))
        return 0.0
    return tuple(at(nm) for nm in FROM_400)


ESTIMATES = {
    "C14H14N3O3S-(aq)": (
        "ESTIMATE. Peak of 21600 L/(mol cm) at 464 nm from the CC BY paper PMC12304082; band width from "
        "the range of 350 to 550 nm that Wikipedia gives", _band(464, 21600, *_AZO)),
    "C14H15N3O3S(aq)": (
        "ESTIMATE. Peak at 507 nm (PubChem). Its height is our judgement: twice that of the yellow form, "
        "because the red form is plainly the stronger colored one. Band as wide as that of the yellow form",
        _band(507, 2 * 21600, *_AZO)),
    "C27H27Br2O5S-(aq)": (
        "ESTIMATE. Peak at 433 nm, its height from the absorbance that suppliers specify at pH 5.8; band as "
        "wide as that of methyl orange", _band(433, _YELLOW_PEAK, *_AZO)),
    "C27H26Br2O5S-2(aq)": (
        "ESTIMATE. Peak at 616 nm, its height from the absorbance that suppliers specify at pH 7.6; band "
        "shaped like the measured one of phenolphthalein", _like_phenolphthalein(616, _BLUE_PEAK)),
}
for _name, (_note, _values) in ESTIMATES.items():
    SPECTRA[_name] = ("chemlab_estimate", _note, FROM_400, _values)


def absorptivity(substance_id):
    """The entry for substances.json, or None for a Substance without a spectrum."""
    if substance_id not in SPECTRA:
        return None
    key, note, wavelengths, values = SPECTRA[substance_id]
    rgb = [float(f"{mean(wavelengths, values, start, start + 100):.3g}") for start in (600, 500, 400)]
    result = {"rgb": rgb, "unit": "L/(mol cm)", "source": key}
    if note:
        result["note"] = note
    return result


# ---- Reading the curves from the figures -------------------------------------------------


def _image(data):
    from PIL import Image
    return Image.open(io.BytesIO(data)).convert("RGB")


def trace_iodine():
    """Fig. 3a of pai_2024: the upper and the lower curve at each wavelength, in absorbance."""
    archive = fetch("https://www.ebi.ac.uk/europepmc/webservices/rest/PMC11603272/supplementaryFiles"
                    "?includeInlineImage=true", "spectra/PMC11603272.zip")
    image = _image(zipfile.ZipFile(io.BytesIO(archive)).read("ao4c09084_0003.jpg"))
    pixels = image.load()
    # The frame of Fig. 3a in the picture: 400 nm at column 353, 4.21 columns per nm; zero at row
    # 1084, 2110 rows per unit of absorbance.
    for nm in range(400, 701, 10):
        x, ys = round(353 + (nm - 400) * 4.21), []
        for y in range(20, 1083):
            p = pixels[x, y]
            if sum(p) < 620 and max(p) - min(p) > 25:
                ys.append(y)
        print(nm, sorted({round((1084 - y) / 2110, 3) for y in ys}, reverse=True))


def trace_phenolphthalein():
    """Fig. 1 of tamura_1996: the outer curve, corrected for the tilt of the scanned page."""
    pdf = CACHE / "spectra" / "tamura_1996.pdf"
    fetch("https://www.jstage.jst.go.jp/article/analsci1985/12/6/12_6_927/_pdf",
          "spectra/tamura_1996.pdf")
    subprocess.run(["pdftoppm", "-r", "170", "-f", "2", "-l", "2", "-png", str(pdf),
                    str(CACHE / "spectra" / "tamura")], check=True)
    image = _image(next((CACHE / "spectra").glob("tamura-*.png")).read_bytes())
    pixels = image.load()
    dark = lambda x, y: sum(pixels[x, y]) < 450  # noqa: E731
    points, edge = [], 564
    for x in range(400, 562):
        rows = [y for y in range(321, 606) if dark(x, y)]
        if rows:
            points.append((x, rows[0]))
    for y in range(330, 600):
        ends = [x for x in range(555, 640) if dark(x, y) and not dark(x + 1, y)]
        if ends and min(abs(x - edge) for x in ends) <= 4:
            edge = min(ends, key=lambda x: abs(x - edge))
            points.append((edge, y))
    curve = []
    for x, y in points:
        zero = 605 - (x - 172) * 4 / 513
        curve.append((240 + (x + (zero - y) * 0.0225 - 173.7) / 1.2515, (zero - y) / 744 / 1e-5))
    curve.sort()
    for nm in range(430, 611, 10):
        print(nm, round(min(curve, key=lambda c: abs(c[0] - nm))[1], -2))


if __name__ == "__main__":
    if "--trace" in sys.argv:
        trace_iodine()
        trace_phenolphthalein()
    else:
        for name in SPECTRA:
            print(f"{name:20} red, green, blue {absorptivity(name)['rgb']}")
