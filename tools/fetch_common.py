"""Shared by the tools/fetch_*.py scripts: downloads, formulas, sources and writing data files.

Only the standard library is used. Raw downloads are kept in a cache folder outside the project,
$FETCH_CACHE or data-fetch in the system's temporary folder. Delete it to fetch everything again.
"""

import http.client
import json
import os
import re
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "data"
CACHE = Path(os.environ.get("FETCH_CACHE") or Path(tempfile.gettempdir()) / "data-fetch")
USER_AGENT = "data-fetch/1.0"  # says what this is, and nothing about who runs it
SECONDS_BETWEEN_REQUESTS = 0.5  # PubChem allows five a second; the others ask only for restraint
SECONDS_OF_SILENCE = 20  # after which a download is started again

RETRIEVED = "2026-12-24"
PHREEQC_COMMIT = "c58ac3ff80ae9b7fe3634fc946bf7158e98170cc"
PHREEQC_URL = f"https://raw.githubusercontent.com/usgs-coupled/phreeqc3/{PHREEQC_COMMIT}/database/"

USGS_NOTICE = ("USGS software User Rights Notice: free to use, copy, modify and distribute. "
               "Acknowledge the USGS, state modifications, and pass the notice on")
PUBLIC_DOMAIN = "US government work, public domain"

# Every source this team of scripts can cite. Only the ones in use are written to sources.json.
SOURCES = {}


def source(key, title, url, licence, note="", retrieved=RETRIEVED):
    SOURCES[key] = {"title": title, "url": url, "licence": licence, "retrieved": retrieved,
                    "note": note}


# Several scripts read this one.
source("openstax_chemistry", "P. Flowers, K. Theopold, R. Langley, W. R. Robinson, Chemistry 2e, "
       "OpenStax (2019), appendices", "https://openstax.org/details/books/chemistry-2e", "CC BY 4.0",
       "Appendix E (vapor pressure of water), appendix J (solubility products) and appendix L "
       "(standard electrode potentials)")


# ---- Downloads --------------------------------------------------------------------------

_last_request = 0.0


def fetch(url, name, data=None, headers=None):
    """The bytes behind a URL, from the cache when they are there. A missing page is b""."""
    global _last_request
    path = CACHE / name
    if path.exists():
        return path.read_bytes()
    print(f"downloading {name}", file=sys.stderr)
    request = urllib.request.Request(url, data=data,
                                     headers={"User-Agent": USER_AGENT, **(headers or {})})
    for attempt in range(4):
        time.sleep(max(0.0, _last_request + SECONDS_BETWEEN_REQUESTS - time.monotonic()))
        _last_request = time.monotonic()
        try:
            with urllib.request.urlopen(request, timeout=SECONDS_OF_SILENCE) as response:
                body = response.read()
            break
        except urllib.error.HTTPError as error:
            if error.code == 404:
                body = b""
                break
            if attempt == 3 or error.code not in (429, 500, 502, 503, 504):
                raise
            time.sleep(5 * (attempt + 1))
        except (urllib.error.URLError, http.client.HTTPException, OSError):
            if attempt == 3:
                raise
            time.sleep(5 * (attempt + 1))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(body)
    return body


def fetch_text(url, name, **options):
    return fetch(url, name, **options).decode("utf-8", "replace")


def fetch_json(url, name, **options):
    body = fetch(url, name, **options)
    return json.loads(body) if body else None


def wikidata(query, name):
    """Rows of a Wikidata query, as plain dictionaries of text."""
    body = urllib.parse.urlencode({"query": query}).encode()
    reply = fetch_json("https://query.wikidata.org/sparql", name, data=body,
                       headers={"Accept": "application/sparql-results+json"})
    return [{key: cell["value"] for key, cell in row.items()}
            for row in reply["results"]["bindings"]]


# ---- Formulas ---------------------------------------------------------------------------

_CHARGE = re.compile(r"([+-])(\d*)$")
_COUNT = re.compile(r"\d+(?:\.\d+)?")
_SYMBOL = re.compile(r"[A-Z][a-z]?")


def split_charge(formula):
    """"SO4-2" gives ("SO4", -2)."""
    found = _CHARGE.search(formula)
    if not found:
        return formula, 0
    size = int(found.group(2) or 1)
    return formula[:found.start()], size if found.group(1) == "+" else -size


def composition(formula):
    """Atoms and charge of a formula in PHREEQC style, such as "CuSO4:5H2O" or "Cu(NH3)4+2"."""
    body, charge = split_charge(formula)
    total = {}

    def number(text, i):
        found = _COUNT.match(text, i)
        if not found:
            return 1, i
        value = float(found.group())
        return int(value) if value == int(value) else value, found.end()

    def group(text, i, times):
        while i < len(text):
            if text[i] == "(":
                depth, end = 1, i + 1
                while depth:
                    depth += {"(": 1, ")": -1}.get(text[end], 0)
                    end += 1
                count, after = number(text, end)
                group(text[i + 1:end - 1], 0, times * count)
                i = after
            else:
                found = _SYMBOL.match(text, i)
                if not found:
                    raise ValueError(f"cannot read the formula {formula!r} at {text[i:]!r}")
                count, i = number(text, found.end())
                total[found.group()] = total.get(found.group(), 0) + times * count

    for part in body.split(":"):
        times, start = number(part, 0)
        group(part, start, times)
    return {k: int(v) if v == int(v) else v for k, v in total.items()}, charge


def split_id(substance_id):
    """"SO4-2(aq)" gives ("SO4-2", "aq")."""
    found = re.fullmatch(r"(.+)\((aq|s|l|g)\)", substance_id)
    if not found:
        raise ValueError(f"{substance_id!r} does not end in (s), (l), (g) or (aq)")
    return found.group(1), found.group(2)


_SUBSCRIPT = str.maketrans("0123456789", "₀₁₂₃₄₅₆₇₈₉")
_SUPERSCRIPT = str.maketrans("0123456789", "⁰¹²³⁴⁵⁶⁷⁸⁹")


def display(formula, form):
    """"CuSO4:5H2O", "s" gives "CuSO₄·5H₂O(s)"."""
    body, charge = split_charge(formula)
    parts = []
    for part in body.split(":"):
        found = _COUNT.match(part)
        lead = found.group() if found else ""
        rest = part[len(lead):]
        parts.append(lead + re.sub(r"\d+", lambda m: m.group().translate(_SUBSCRIPT), rest))
    text = "·".join(parts)
    if charge:
        size = str(abs(charge)).translate(_SUPERSCRIPT) if abs(charge) > 1 else ""
        text += size + ("⁺" if charge > 0 else "⁻")
    return f"{text}({form})"


# ---- Data files -------------------------------------------------------------------------


def quantity(value, unit, source_key, note=None):
    """A number as the data files hold it. `unit` is None for a dimensionless one."""
    if source_key not in SOURCES:
        raise KeyError(f"no source {source_key!r}")
    result = {"value": value}
    if unit:
        result["unit"] = unit
    result["source"] = source_key
    if note:
        result["note"] = note
    return result


def sources_used(value):
    """Every source key named anywhere in a JSON value."""
    if isinstance(value, dict):
        here = {value["source"]} if isinstance(value.get("source"), str) else set()
        return here.union(*(sources_used(v) for v in value.values()))
    if isinstance(value, list):
        return set().union(*(sources_used(v) for v in value))
    return set()


def _text(value, room=100, indent=""):
    """JSON with one line for whatever fits on a line, so that a file reads like a table."""
    line = json.dumps(value, ensure_ascii=False)
    if len(indent) + len(line) <= room or not isinstance(value, (dict, list)) or not value:
        return line
    inner = indent + "  "
    if isinstance(value, dict):
        items = [f"{inner}{json.dumps(k, ensure_ascii=False)}: {_text(v, room, inner)}"
                 for k, v in value.items()]
        return "{\n" + ",\n".join(items) + "\n" + indent + "}"
    return "[\n" + ",\n".join(inner + _text(v, room, inner) for v in value) + "\n" + indent + "]"


def write_data(name, content, also_used=()):
    """Writes one file of /data, and adds the sources it uses to sources.json.

    Entries that other people added to sources.json stay as they are.
    """
    DATA.mkdir(exist_ok=True)
    (DATA / name).write_text(_text(content) + "\n", encoding="utf-8")
    path = DATA / "sources.json"
    known = json.loads(path.read_text(encoding="utf-8"))["sources"] if path.exists() else {}
    for key in sorted(sources_used(content) | set(also_used)):
        known[key] = SOURCES[key]
    path.write_text(_text({"sources": dict(sorted(known.items()))}) + "\n", encoding="utf-8")
    print(f"wrote data/{name}")
