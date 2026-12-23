#!/usr/bin/env python3
"""After a build: is every place Extended's new code is entered at in the
generated banks? One that is not halts the game ("dispatch miss") when it runs.

usage (repo root, after extended_diff.py --out build/extended-diff/vX and
scripts/build.py): python3.13 -I .claude/skills/dq9-extended/scripts/check_entries.py
    build/extended-diff/vX

Lists branches (MISSING: a bug) and pointers in changed data (POINTER: look
at the target; most are data) into code Extended added that no dispatch table
has. Add a missed function to EXTRA_ENTRIES in tools/prepare_dq9.py.

SELFMOD: added code flushes the instruction cache, so it rewrites
instructions while it runs. The bank of the code it changes no longer matches
memory and halts too. Find what it writes; config/hooks/dq9_arm9_ov032.toml
is how v1.0.4's was replaced.
"""
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import extended_diff as diff  # noqa: E402

RECOMP = diff.REPO / "generated" / "recomp"


def bank_of(module):
    if module in diff.ARM9_BANK_MODULES:
        return "dq9_arm9"
    return f"dq9_arm9_ov{int(module[2:]):03d}"


def main():
    tree = Path(sys.argv[1])
    old, _, _ = diff.modules(tree / "orig")
    new, _, _ = diff.modules(tree / "ext")
    new.pop("arm7")
    regions = {}  # module: (start, end, dispatched addresses)
    for name, (ram, data) in new.items():
        size = len(old[name][1]) if name in old else 0
        table = RECOMP / f"{bank_of(name)}_dispatch.c"
        if len(data) > size and table.exists():
            known = {int(a, 16) for a in re.findall(
                r"^\s*\{0x([0-9A-F]{8})u, 0u", table.read_text(encoding="utf-8"), re.M)}
            regions[name] = (ram + size, ram + len(data), known)
    missing = 0
    for name, (ram, data) in new.items():
        before = old.get(name, (0, b""))[1]
        for at in range(0, len(data) - 3, 4):
            if data[at:at + 4] == before[at:at + 4]:
                continue
            word, = struct.unpack_from("<I", data, at)
            if word & 0xFFFF0FDF == 0xEE070F15:  # mcr p15, 0, Rd, c7, c5, 0 or 1
                print(f"SELFMOD instruction cache flush at {name} 0x{ram + at:08X}")
            branch = None
            if word >> 28 != 15 and word & 0x0E000000 == 0x0A000000:
                offset = word & 0xFFFFFF
                offset -= (offset & 0x800000) << 1
                branch = (ram + at + 8 + offset * 4) & 0xFFFFFFFF
            for region, (lo, hi, known) in regions.items():
                if branch is not None and lo <= branch < hi and branch not in known:
                    print(f"MISSING {region} 0x{branch:08X}, branch at {name} 0x{ram + at:08X}")
                    missing += 1
                if word % 4 == 0 and lo <= word < hi and word not in known:
                    base, code = new[region]
                    first = int.from_bytes(code[word - base:word - base + 4], "little")
                    if first:
                        print(f"POINTER {region} 0x{word:08X} (first word {first:08x}), "
                              f"at {name} 0x{ram + at:08X}")
    print(f"{missing} branch target(s) missing")


if __name__ == "__main__":
    main()
