#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# For a version of your own: README, set-up, skills and forms then lead people, and their Muse, to your repository and your installer page instead of the ones you forked.
#   tools/mine.sh you/project            once after forking, and again after every merge from the original: its new texts come with its address
# Links to the original stay in docs/VERSIONS.md. It changes files and nothing else: look at them with git diff.
set -euo pipefail
cd "$(dirname "$0")/.."
NEW="${1:?you/project, as in https://github.com/you/project}"
[[ "$NEW" =~ ^[A-Za-z0-9-]+/[A-Za-z0-9._-]+$ ]] || { echo "you/project, as in https://github.com/you/project" >&2; exit 1; }
python3 - "$NEW" <<'PY'
import pathlib, re, sys
new, NAME = sys.argv[1], r"([A-Za-z0-9-]+/[A-Za-z0-9._-]+)"
found = [re.search(p, pathlib.Path(f).read_text(encoding="utf-8")) for f, p in (("README.md", rf"raw\.githubusercontent\.com/{NAME}/main/setup\.ja\.md"), ("docs/VERSIONS.md", rf"\| the original \|.*\(https://github\.com/{NAME}\)"))]
if not found[0]: sys.exit("README.md names no repository")
page = lambda r: "https://{}.github.io/{}/".format(*r.split("/"))
n = 0
for f in sorted(p for p in pathlib.Path(".").rglob("*") if p.suffix in (".md", ".yml", ".yaml") and p.name != "VERSIONS.md" and not {"managed_components", "node_modules"} & set(p.parts) and p.is_file()):
    s = t = f.read_text(encoding="utf-8")
    for old in {m[1] for m in found if m} - {new}:
        t = re.sub(re.escape(old) + r"(?![A-Za-z0-9_-]|\.[A-Za-z0-9])", new, t.replace(page(old), page(new)))
    if t != s: f.write_text(t, encoding="utf-8"); n += 1
original = found[1][1] if found[1] else found[0][1]
print(f"{n} files changed. The texts name {new} now. Say at the top of README.md what is different in your version, what you have tried it on, and that it comes from https://github.com/{original}\n"
      f"They send people to your issues and discussions. GitHub leaves both off in a fork: https://github.com/{new}/settings, Features")
PY
