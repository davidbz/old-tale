"""Writes a compile database that holds only the given source files.

Usage: filter_compile_db.py <root> <source-db> <target-db> <file>...

The files are paths relative to <root>. Fails if any of them has no entry in
<source-db>, so a missing file can't silently skip analysis.
"""

import json
import sys
from pathlib import Path

# root, source-db, target-db, and at least one file.
MIN_ARGS = 4


def main(argv: list[str]) -> int:
    if len(argv) < MIN_ARGS:
        print(__doc__, file=sys.stderr)
        return 2
    root, source_db, target_db, *files = argv
    wanted = {str(Path(root) / name) for name in files}
    with Path(source_db).open(encoding="utf-8") as source:
        entries: list[dict[str, str]] = json.load(source)
    kept = [entry for entry in entries if entry["file"] in wanted]
    missing = sorted(wanted - {entry["file"] for entry in kept})
    if missing:
        print(f"not in {source_db}: {', '.join(missing)}", file=sys.stderr)
        return 1
    with Path(target_db).open("w", encoding="utf-8") as target:
        json.dump(kept, target, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
