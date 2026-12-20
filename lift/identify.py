#!/usr/bin/env python3
"""Identify a Windows PE executable for the MW port.

Usage: python3 lift/identify.py <path-to-exe>
Prints a JSON object with sha1, size, pe_timestamp, sections, build_string and supported.
"""
import datetime
import hashlib
import json
import re
import sys

import pefile

SUPPORTED_BUILD_STRINGS = {"Oct 19 2005"}

# Build stamp such as "Oct 19 2005 12:34:56" embedded by the MSVC CRT/ASCII tables.
_BUILD_RE = re.compile(
    rb"(?:Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec) [ 0-9]\d \d{4}"
)


def identify(path: str) -> dict:
    with open(path, "rb") as f:
        data = f.read()

    try:
        pe = pefile.PE(data=data, fast_load=True)
    except pefile.PEFormatError as exc:
        raise ValueError(f"not a PE file: {path}") from exc

    timestamp = int(pe.FILE_HEADER.TimeDateStamp)
    sections = [s.Name.rstrip(b"\x00").decode("ascii", "replace").strip() for s in pe.sections]

    candidates = []
    marked = None
    for m in _BUILD_RE.finditer(data):
        text = re.sub(r"\s+", " ", m.group(0).decode("ascii")).strip()
        candidates.append(text)
        # The game stores its build stamp right after a BUILDDATE marker.
        if marked is None and b"BUILDDATE" in data[max(0, m.start() - 16):m.start()]:
            marked = text
    build_string = marked if marked is not None else (candidates[0] if candidates else None)

    return {
        "sha1": hashlib.sha1(data).hexdigest(),
        "size": len(data),
        "pe_timestamp": timestamp,
        "pe_timestamp_utc": datetime.datetime.fromtimestamp(
            timestamp, tz=datetime.timezone.utc
        ).isoformat(),
        "machine": hex(pe.FILE_HEADER.Machine),
        "sections": sections,
        "build_string": build_string,
        "build_string_candidates": candidates,
        "supported": build_string in SUPPORTED_BUILD_STRINGS,
    }


def main(argv: list) -> int:
    if len(argv) != 2:
        print("usage: identify.py <path-to-exe>", file=sys.stderr)
        return 2
    print(json.dumps(identify(argv[1]), indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
