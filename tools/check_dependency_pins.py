"""Reject stale dependency revisions in the shipped attribution table.

The checked CMake values are the declared defaults, not user cache overrides.
No network or configure/build is needed, and non-Git dependencies are outside
this check. A missing, duplicate or unpinned value is an error.
"""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
# The first cell of the Bullet row is a Markdown link; the other two are plain.
DEPENDENCIES = (
    ("FuhGlGraphics", "FUHGAME_FUHGLGRAPHICS_GIT_TAG"),
    ("FuhGLCore", "FUHGLGRAPHICS_FUHGLCORE_GIT_TAG"),
    ("[Bullet Physics (", "FUHGAME_BULLET_GIT_TAG"),
)


def check_pins(cmake, inventory):
    """Return all missing, malformed or mismatched Git SHA diagnostics."""
    rows = [line.strip().strip("|").split("|") for line in inventory.splitlines()
            if line.strip().startswith("|")]
    errors = []
    for label, variable in DEPENDENCIES:
        defaults = re.findall(
            rf"(?m)^\s*set\(\s*{re.escape(variable)}\s+\"?([0-9a-f]{{40}})\"?(?=\s|\))",
            cmake,
        )
        matches = [row[1].strip() for row in rows
                   if len(row) >= 3 and
                   (row[0].strip().startswith(label) if label.startswith("[")
                    else row[0].strip() == label)]
        if len(defaults) != 1:
            errors.append(f"{variable}: expected one full CMake SHA, got {defaults}")
        if len(matches) != 1 or not re.fullmatch(r"[0-9a-f]{40}", matches[0]):
            errors.append(f"{label}: expected one full inventory SHA, got {matches}")
        if len(defaults) == 1 and len(matches) == 1 and defaults[0] != matches[0]:
            errors.append(f"{variable}: CMake {defaults[0]} != inventory {matches[0]}")
    return errors


def main():
    errors = check_pins(
        (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"),
        (ROOT / "THIRD_PARTY.md").read_text(encoding="utf-8"),
    )
    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1
    print("Dependency inventory matches all three default Git pins.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
