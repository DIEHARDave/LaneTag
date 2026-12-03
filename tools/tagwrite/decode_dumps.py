"""Decodes the tag images test_tag_image writes with LaneTag for Klipper's
decoders, so tags written by LaneTag are checked against a second decoder.

    python tools/tagwrite/decode_dumps.py <lanetag-klipper checkout> <dump dir>
"""
import os
import sys

checkout, dumps = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(checkout, "python"))

from ffnfc import decoders  # noqa: E402
from ffnfc.tag import Tag  # noqa: E402

EXPECTED = {
    "ntag213.bin": ("type2", "OpenSpool", None),
    "ntag215.bin": ("type2", "OpenSpool", 50),
    "slix2-openspool.bin": ("type5", "OpenSpool", 50),
    "slix2-openprinttag.bin": ("type5", "OpenPrintTag", None),
}

failures = 0
for name, (kind, fmt, spool_id) in EXPECTED.items():
    with open(os.path.join(dumps, name), "rb") as f:
        memory = f.read()
    uid = bytes.fromhex("E004010866 2F6FBC".replace(" ", "")) if kind == "type5" else bytes.fromhex("04A1B2C3D4E580")
    tag = Tag(uid, "iso15693" if kind == "type5" else "iso14443a", kind, memory=memory)
    filament, _records = decoders.decode(tag)
    if filament is None:
        print("FAIL %s: nothing decoded" % name)
        failures += 1
        continue
    got = filament.to_dict() if hasattr(filament, "to_dict") else vars(filament)
    print("%s: %s" % (name, {k: v for k, v in got.items() if v not in (None, "", 0)}))
    problems = []
    if fmt.lower() not in str(got.get("fmt", "")).lower():
        problems.append("format %r" % got.get("fmt"))
    if str(got.get("material", "")).upper() != "PLA":
        problems.append("material %r" % got.get("material"))
    if spool_id is not None and got.get("spool_id") != spool_id:
        problems.append("spool_id %r" % got.get("spool_id"))
    for p in problems:
        print("FAIL %s: %s" % (name, p))
    failures += len(problems)

print("%d FAILED" % failures if failures else "all decoded")
sys.exit(1 if failures else 0)
