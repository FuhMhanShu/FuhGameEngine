"""Detect new engine module dependencies in public headers and implementation files."""
import json
import re
import sys
from pathlib import Path

INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')


def module_of(path, roots):
    """Existing flat implementation files belong to core; subfolders name their module."""
    for root in roots:
        try:
            parts = path.relative_to(root).parts
        except ValueError:
            continue
        return parts[0] if len(parts) > 1 else "core"
    return None


def dependencies(root):
    """Resolve engine-qualified and local quoted includes like the C++ compiler."""
    public = root / "include" / "fuhgame"
    roots = (public, root / "src")
    for folder in roots:
        for source in sorted(folder.rglob("*")):
            if source.suffix not in {".cpp", ".hpp", ".h", ".cc", ".inl"}:
                continue
            origin = module_of(source, roots)
            for line in source.read_text(encoding="utf-8").splitlines():
                match = INCLUDE.match(line)
                if not match:
                    continue
                delimiter, target = match.groups()
                if target.startswith("fuhgame/"):
                    included = root / "include" / target
                elif delimiter == '"':
                    included = (source.parent / target).resolve()
                else:
                    continue
                destination = module_of(included, roots)
                if destination and destination != origin:
                    yield origin, destination, source.relative_to(root)


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    allowed = json.loads((root / "tools/layering_baseline.json").read_text())
    violations = [f"{file}: {src} -> {dst}" for src, dst, file in dependencies(root)
                  if dst not in allowed.get(src, [])]
    for violation in violations:
        print(violation, file=sys.stderr)
    sys.exit(bool(violations))
