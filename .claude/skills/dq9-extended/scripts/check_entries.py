#!/usr/bin/env python3
"""After a build: is every place Extended's new code is entered at in the
generated banks? One that is not halts the game ("dispatch miss") when it runs.

usage (repo root, after extended_diff.py --out build/extended-diff/vX and
scripts/build.py): python3.13 -I .claude/skills/dq9-extended/scripts/check_entries.py
    build/extended-diff/vX

Lists branches (MISSING: a bug) and pointers in changed data (POINTER: look
at the target; most are data) into code Extended added that no dispatch table
has. Add a missed function to EXTRA_ENTRIES in tools/prepare_dq9.py.

LOST (a bug): Extended changed a call to one of the game's own functions and
no dispatch table has that function any more. Extended's replacement usually
still calls it through a pointer, which the scan does not follow. Add it to
EXTRA_ENTRIES or ARM9_EXTRA_ENTRIES (v1.0.4: 0x02064A18).

UNKNOWN (a bug): a branch Extended changed goes to a place in the game's own
code that no dispatch table has (v1.0.5 sends ov6 0x02153E90 to 0x020AC244,
which was fine).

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


def branch_target(word, address):
    if word >> 28 == 15 or word & 0x0E000000 != 0x0A000000:
        return None
    offset = word & 0xFFFFFF
    offset -= (offset & 0x800000) << 1
    return (address + 8 + offset * 4) & 0xFFFFFFFF


def lost_functions(old, new):
    """Old targets of the calls Extended changed that no bank dispatches."""
    tables = {}
    for name in new:
        table = RECOMP / f"{bank_of(name)}_dispatch.c"
        if table.exists():
            tables[name] = {int(a, 16) for a in re.findall(
                r"^\s*\{0x([0-9A-F]{8})u, 0u", table.read_text(encoding="utf-8"), re.M)}
    lost = 0
    for name, (ram, data) in new.items():
        before = old.get(name, (0, b""))[1]
        for at in range(0, min(len(data), len(before)) - 3, 4):
            if data[at:at + 4] == before[at:at + 4]:
                continue
            target = branch_target(struct.unpack_from("<I", before, at)[0], ram + at)
            if target is None:
                continue
            # Its own module if the target is inside it, else any that holds it.
            holders = [m for m in ([name] + list(tables)) if m in tables
                       and new[m][0] <= target < new[m][0] + len(new[m][1])]
            if holders and holders[0] == name:
                holders = [name]
            # Erased (zeros now): a rewritten function's own old branches.
            if holders and not any(new[m][1][target - new[m][0]:][:4].strip(b"\0")
                                   for m in holders):
                continue
            if holders and not any(target in tables[m] for m in holders):
                print(f"LOST {'/'.join(holders)} 0x{target:08X}, "
                      f"was called at {name} 0x{ram + at:08X}")
                lost += 1
    print(f"{lost} function(s) of the game lost")
    return lost


def unknown_targets(old, new):
    """Targets of changed branches, in code the game had, not dispatched."""
    tables = {}
    for name in new:
        table = RECOMP / f"{bank_of(name)}_dispatch.c"
        if table.exists():
            tables[name] = {int(a, 16) for a in re.findall(
                r"^\s*\{0x([0-9A-F]{8})u, 0u", table.read_text(encoding="utf-8"), re.M)}
    unknown = 0
    for name, (ram, data) in new.items():
        before = old.get(name, (0, b""))[1]
        for at in range(0, min(len(data), len(before)) - 3, 4):
            if data[at:at + 4] == before[at:at + 4]:
                continue
            target = branch_target(struct.unpack_from("<I", data, at)[0], ram + at)
            # A branch inside the module is part of a function's own flow.
            if target is None or ram <= target < ram + len(data):
                continue
            holders = [m for m in tables if m in old
                       and old[m][0] <= target < old[m][0] + len(old[m][1])]
            if holders and not any(target in tables[m] for m in holders):
                print(f"UNKNOWN {'/'.join(holders)} 0x{target:08X}, "
                      f"branch at {name} 0x{ram + at:08X}")
                unknown += 1
    print(f"{unknown} branch(es) to an unknown place in the game's code")
    return unknown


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
            branch = branch_target(word, ram + at)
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
    lost_functions(old, new)
    unknown_targets(old, new)


if __name__ == "__main__":
    main()
