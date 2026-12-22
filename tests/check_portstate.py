"""Verify PortState macro-alias bijection and PSX interior-array overlap invariants."""

import argparse
import json
from pathlib import Path
import re


PORTSTATE_ALIAS_RE = re.compile(r"^\s*#define\s+(g_\w+)\s+\(g->([^)]+)\)", re.M)
SCALAR_ARRAY_TYPES = {
    "char": 1, "byte": 1, "unsigned char": 1, "signed char": 1,
    "short": 2, "ushort": 2, "unsigned short": 2,
    "int": 4, "uint": 4, "unsigned int": 4,
}
EXTERN_ARRAY_RE = re.compile(
    r"extern\s+(?:const\s+)?((?:unsigned |signed )?\w+)\s+(g_\w+)\[(\d+)\](?:\[(\d+)\])?;"
)


def parse_portstate_aliases(state_text):
    return {
        m.group(1): m.group(2).strip()
        for m in PORTSTATE_ALIAS_RE.finditer(state_text)
    }


def check_alias_bijection(relink_entries, state_text, allowed_alias_groups=()):
    """Reject PortState macros that map distinct retail addresses onto one struct field."""
    sym_to_addrs = {}
    for e in relink_entries:
        for sym, addr in e.get("linker_symbols", {}).items():
            sym_to_addrs.setdefault(sym, set()).add(int(addr, 16))

    allowed = {frozenset(g) for g in allowed_alias_groups}
    by_field = {}
    for m in PORTSTATE_ALIAS_RE.finditer(state_text):
        by_field.setdefault(m.group(2).strip(), []).append(m.group(1))

    errors = []
    for field, macros in sorted(by_field.items()):
        if len(macros) <= 1 or frozenset(macros) in allowed:
            continue
        addrs = set()
        missing = []
        for mac in macros:
            mac_addrs = sym_to_addrs.get(mac)
            if not mac_addrs:
                missing.append(mac)
            else:
                addrs |= mac_addrs
        if missing or len(addrs) != 1:
            detail = ", ".join(
                f"{mac}={[hex(a) for a in sorted(sym_to_addrs.get(mac, set()))]}"
                for mac in macros
            )
            errors.append(f"PortState field g->{field} is aliased by distinct globals: {detail}")
    return errors


def check_interior_overlaps(relink_entries, contexts, state_text):
    """Reject PortState fields that split a retail array's interior symbol into a separate field."""
    sym_addr = {}
    for e in relink_entries:
        for sym, addr in e.get("linker_symbols", {}).items():
            if sym.startswith("g_"):
                sym_addr[sym] = int(addr, 16)

    arrays = {}
    for info in contexts.values():
        for m in EXTERN_ARRAY_RE.finditer(info.get("prefix", "")):
            ty, name, n1, n2 = m.groups()
            if ty in SCALAR_ARRAY_TYPES and name in sym_addr:
                sz = SCALAR_ARRAY_TYPES[ty] * int(n1) * (int(n2) if n2 else 1)
                arrays[name] = min(arrays.get(name, sz), sz)

    defines = parse_portstate_aliases(state_text)
    errors = []
    for arr, sz in sorted(arrays.items()):
        if arr not in defines:
            continue
        start = sym_addr[arr]
        end = start + sz
        arr_field = defines[arr]
        for other, oa in sorted(sym_addr.items()):
            if other == arr or other not in defines:
                continue
            if start < oa < end and not defines[other].startswith(arr_field + "["):
                errors.append(
                    f"interior symbol {other} (0x{oa:08X}) lies inside {arr} "
                    f"(0x{start:08X}..0x{end:08X}) but aliases g->{defines[other]} "
                    f"instead of g->{arr_field}[...]"
                )
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True, help="Port repository root")
    parser.add_argument("--state", type=Path, help="Override port/core/state.h")
    parser.add_argument("--relink", type=Path, help="Override src/relink-report.json")
    parser.add_argument("--contexts", type=Path, help="Override src/standalone-contexts.json")
    parser.add_argument(
        "--allow-alias-group", action="append", default=[],
        help="Comma-separated macro group explicitly allowed to share one PortState field",
    )
    args = parser.parse_args()
    state_path = args.state or (args.root / "port/core/state.h")
    relink_path = args.relink or (args.root / "src/relink-report.json")
    ctx_path = args.contexts or (args.root / "src/standalone-contexts.json")

    relink_entries = json.loads(relink_path.read_text())
    contexts = json.loads(ctx_path.read_text())
    state_text = state_path.read_text()
    allowed = [
        [s.strip() for s in grp.split(",") if s.strip()]
        for grp in args.allow_alias_group
    ]

    errors = []
    errors.extend(check_alias_bijection(relink_entries, state_text, allowed))
    errors.extend(check_interior_overlaps(relink_entries, contexts, state_text))
    for err in errors:
        print(f"portstate check: FAIL: {err}")
    if not errors:
        print("portstate check: ok")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
