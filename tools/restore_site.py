#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Recover installer inputs after the tagged GitHub Pages artifact expires.

Only accept the pinned release's files. The guided installer publishes the
original SDK templates separately. Its JS import cache keys change on each
deploy, so restore those before verification. Firmware is always checked as-is.
"""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import sys
from urllib.request import urlopen


def restore(page, commit, dest):
    pins = (json.loads(path.read_text()) for path in Path(__file__).parent.glob("installer-*.json"))
    pin = next((entry for entry in pins if entry["commit"] == commit), None)
    if pin is None or not page.startswith("https://"):
        raise ValueError("No verified installer snapshot for this release")
    templates = {"index.html": "sdk-template.txt", "page.js": "sdk-source.txt"}

    def recover(entry):
        name, expected = entry
        url = page.rstrip("/") + "/" + templates.get(name, name)
        with urlopen(url, timeout=35) as response:
            data = response.read()
        if "/" not in name and name.endswith((".js", ".html")):
            data = re.sub(rb"\?v=[0-9a-f]{40}\b", b"?v=" + commit.encode(), data)
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"Installer input changed: {name}")
        path = dest / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    with ThreadPoolExecutor(max_workers=5) as pool:
        list(pool.map(recover, pin["sha256"].items()))
    print(f"Verified {len(pin['sha256'])} installer inputs for {commit}")


if __name__ == "__main__":
    restore(sys.argv[1], sys.argv[2], Path(sys.argv[3]))
