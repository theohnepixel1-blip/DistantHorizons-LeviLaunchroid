#!/usr/bin/env python3
"""Verify AArch64 byte signatures against libminecraftpe.so without IDA.

Usage:
    python3 tools/scan_signatures.py /path/to/libminecraftpe.so
    python3 tools/scan_signatures.py libminecraftpe.so --sig "? ? ? D1 ..."
    python3 tools/scan_signatures.py libminecraftpe.so --json tools/signatures.json

Only UNIQUE matches are safe to hook. AMBIGUOUS means the pattern is too short
or too generic; NONE means the game version does not match the table.
"""
from __future__ import annotations

import argparse
import json
import mmap
import re
import struct
import sys
from pathlib import Path


def load_segments(path: Path):
    with path.open("rb") as handle:
        header = handle.read(64)
        if header[:4] != b"\x7fELF" or header[4] != 2 or header[5] != 1:
            raise SystemExit("not a little-endian ELF64 file")
        if struct.unpack_from("<H", header, 18)[0] != 183:
            raise SystemExit("not an AArch64 ELF file")

        program_offset = struct.unpack_from("<Q", header, 32)[0]
        entry_size = struct.unpack_from("<H", header, 54)[0]
        entry_count = struct.unpack_from("<H", header, 56)[0]

        handle.seek(program_offset)
        table = handle.read(entry_size * entry_count)

    segments = []
    for index in range(entry_count):
        base = index * entry_size
        p_type = struct.unpack_from("<I", table, base)[0]
        if p_type != 1:  # PT_LOAD
            continue
        p_offset = struct.unpack_from("<Q", table, base + 8)[0]
        p_vaddr = struct.unpack_from("<Q", table, base + 16)[0]
        p_filesz = struct.unpack_from("<Q", table, base + 32)[0]
        segments.append((p_offset, p_vaddr, p_filesz))
    return segments


def compile_signature(signature: str):
    tokens = signature.split()
    if len(tokens) < 6:
        raise ValueError("signature is too short")

    pattern = bytearray()
    for token in tokens:
        if token in ("?", "??", "**"):
            pattern.extend(b".")
        else:
            token = token.removeprefix("0x")
            if len(token) == 1:
                token = "0" + token
            if len(token) != 2:
                raise ValueError(f"bad signature byte: {token}")
            pattern.extend(re.escape(bytes([int(token, 16)])))
    return re.compile(b"(?=" + bytes(pattern) + b")", re.S)


def scan(blob, segments, regex):
    hits = []
    for offset, vaddr, size in segments:
        view = blob[offset : offset + size]
        for match in regex.finditer(view):
            hits.append(vaddr + match.start())
            if len(hits) > 64:
                return hits
    return hits


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("library", type=Path)
    parser.add_argument("--sig", help="one signature, hex bytes separated by spaces")
    parser.add_argument("--json", type=Path, help="JSON file with name/pattern pairs")
    args = parser.parse_args()

    if not args.sig and not args.json:
        default = Path(__file__).with_name("signatures.json")
        args.json = default

    entries: list[tuple[str, str]] = []
    if args.sig:
        entries.append(("argument", args.sig))
    if args.json:
        data = json.loads(args.json.read_text())
        for name, value in data.items():
            if isinstance(value, dict):
                pattern = value.get("pattern")
                if pattern:
                    entries.append((name, pattern))
            elif isinstance(value, str):
                entries.append((name, value))

    segments = load_segments(args.library)
    print(f"{args.library.name}: {args.library.stat().st_size} bytes, {len(segments)} load segments")

    with args.library.open("rb") as handle:
        blob = mmap.mmap(handle.fileno(), 0, access=mmap.ACCESS_READ)
        failed = False
        for name, signature in entries:
            try:
                regex = compile_signature(signature)
            except ValueError as error:
                print(f"{name:32s} BAD  {error}")
                failed = True
                continue

            hits = scan(blob, segments, regex)
            if not hits:
                state = "NONE"
            elif len(hits) == 1:
                state = "UNIQUE"
            else:
                state = "AMBIGUOUS"
            text = " ".join(f"0x{value:X}" for value in hits[:4])
            if len(hits) > 4:
                text += f" ... ({len(hits)} hits)"
            print(f"{name:32s} {state:9s} {text}")
            if state != "UNIQUE":
                failed = True
        blob.close()

    return 0 if not failed else 1


if __name__ == "__main__":
    sys.exit(main())
