"""Checks that no hook has a title RAM address of its own.

The window's parts are all in src/hooks/title_ram.h, where two of them cannot
overlap unnoticed. A hook merged from upstream comes with its own numbers:
this stops the build until it is given a part there.
"""

import re
import sys
from pathlib import Path

HOOKS = Path(__file__).resolve().parent.parent / "src" / "hooks"
ADDRESS = re.compile(r"\b0x08[0-3][0-9A-Fa-f]{5}[uU]?\b")


def main():
    bad = []
    for path in sorted(HOOKS.iterdir()):
        if path.suffix not in (".cpp", ".h") or path.name == "title_ram.h" \
                or path.name.endswith(".generated.h"):
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            code = line.split("//", 1)[0]
            if ADDRESS.search(code) or "nds_bus_map_title_ram(" in code:
                bad.append(f"{path.name}:{number}: {line.strip()}")
    if bad:
        print("title RAM used outside src/hooks/title_ram.h:", file=sys.stderr)
        print("\n".join(bad), file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
