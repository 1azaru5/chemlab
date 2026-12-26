#!/usr/bin/env python3
"""Makes all the chemistry data in data/ again, and checks it.

    python3 tools/fetch_all.py

It needs the internet the first time. Everything it downloads is kept in the folder $FETCH_CACHE,
or in a folder for temporary files when that is not set.
"""

import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent

# The Elements come first, because the other scripts need the atomic masses.
for script in ("fetch_elements", "fetch_equilibria", "fetch_substances", "fetch_half_reactions",
               "check_data"):
    print(f"---- {script}", flush=True)
    subprocess.run([sys.executable, str(TOOLS / f"{script}.py")], check=True)
