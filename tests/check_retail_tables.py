"""Compare flat native C table initializers with a verified PS-X EXE."""

import argparse
import ast
import hashlib
import json
from pathlib import Path
import re
import struct


HEADER_SIZE = 0x800
QUOTED = r'"(?:\\.|[^"\\])*"'
TOKEN = rf'(?:{QUOTED}|[A-Za-z_]\w*|[-+]?(?:0[xX][0-9a-fA-F]+|\d+)[uUlL]*)'


def initializer(source, symbol):
    # Keep quoted text intact when removing comments.
    source = re.sub(
        rf'{QUOTED}|//[^\n]*|/\*.*?\*/',
        lambda m: m[0] if m[0].startswith('"') else " ",
        source, flags=re.S,
    )
    matches = re.findall(rf"\b{re.escape(symbol)}\s*\[\s*(\d*)\s*\]\s*=\s*\{{", source)
    if len(matches) != 1:
        raise ValueError("expected exactly one flat array initializer")
    values = re.search(
        rf"\b{re.escape(symbol)}\s*\[\s*\d*\s*\]\s*=\s*\{{\s*"
        rf"({TOKEN}(?:\s*,\s*{TOKEN})*)\s*,?\s*\}}\s*;", source,
    )
    if not values:
        raise ValueError("initializer must contain only literals or handler names")
    return matches[0], re.findall(TOKEN, values[1])


class RetailImage:
    def __init__(self, data, sha1):
        if hashlib.sha1(data).hexdigest() != sha1:
            raise ValueError("wrong retail EXE (SHA-1 mismatch)")
        if len(data) < HEADER_SIZE or not data.startswith(b"PS-X EXE"):
            raise ValueError("missing PS-X EXE header")
        self.load, size = struct.unpack_from("<II", data, 0x18)
        if size > len(data) - HEADER_SIZE:
            raise ValueError("truncated PS-X EXE payload")
        self.payload = data[HEADER_SIZE:HEADER_SIZE + size]

    def offset(self, address, size):
        offset = address - self.load
        if offset < 0 or offset + size > len(self.payload):
            raise ValueError(f"retail address range {address:#010x}+{size:#x} is outside the EXE")
        return offset

    def string(self, address):
        start = self.offset(address, 1)
        end = self.payload.find(b"\0", start)
        if end < 0:
            raise ValueError(f"unterminated string at {address:#010x}")
        return self.payload[start:end]

    def values(self, address, count, layout):
        fmt = f"<{count}{layout}"
        return struct.unpack_from(fmt, self.payload, self.offset(address, struct.calcsize(fmt)))


def check_table(image, root, table, symbols):
    symbol = table["symbol"]
    count = table["count"]
    layout = table["layout"]
    bound, tokens = initializer((root / table["source"]).read_text(), symbol)
    if bound and int(bound) != count:
        raise ValueError(f"declared {bound} elements, retail contract requires {count}")
    if len(tokens) != count:
        raise ValueError(f"initialized {len(tokens)} elements, retail contract requires {count}")

    address = int(table["address"], 16)
    if layout == "string":
        retail = map(image.string, image.values(address, count, "I"))
        native = (ast.literal_eval(token).encode("latin-1") for token in tokens)
    elif layout == "function":
        retail = image.values(address, count, "I")
        native = (symbols[token] for token in tokens)
    elif layout in ("b", "B", "h", "H", "i", "I"):
        retail = image.values(address, count, layout)
        native = (int(token.rstrip("uUlL"), 0) for token in tokens)
    else:
        raise ValueError(f"unsupported layout {layout!r}")
    for i, (actual, expected) in enumerate(zip(native, retail)):
        if actual != expected:
            if layout == "function":
                raise ValueError(f"[{i}]: {tokens[i]} resolves to {actual:#010x}, retail points to {expected:#010x}")
            raise ValueError(f"[{i}]: native {actual!r}, retail {expected!r}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True, help="Port repository root")
    parser.add_argument("--exe", type=Path, help="Override the default assets/FIREBALL.EXE")
    args = parser.parse_args()
    manifest = args.root / "port/retail-tables.json"
    try:
        config = json.loads(manifest.read_text())
        exe = args.exe if args.exe else args.root / "assets/FIREBALL.EXE"
        image = RetailImage(exe.read_bytes(), config["sha1"])
        symbols = {}
        if "function_symbols" in config:
            records = json.loads((args.root / config["function_symbols"]).read_text())
            symbols = {entry["name"]: int(entry["address"], 16) for entry in records}
    except (OSError, ValueError, KeyError) as exc:
        parser.exit(1, f"retail table check: {exc}\n")
    failed = False
    for table in config["tables"]:
        name = f'{table["source"]}:{table["symbol"]}'
        try:
            check_table(image, args.root, table, symbols)
        except (OSError, ValueError, KeyError, SyntaxError, AttributeError) as exc:
            print(f"{name}: FAIL: {exc}")
            failed = True
        else:
            print(f"{name}: {table['count']} entries match retail")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
