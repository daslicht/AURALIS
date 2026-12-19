#!/usr/bin/env python3
"""Check that every image a shipped skin names exists, and optionally prune the rest.

The device can load any of the eight TUI documents: TUI.json and TUI - Force.json are
the active theme, the Blue, Gold and Plain files are the variants the SKIN THEME
switch selects. A document with missing images draws holes, and checking only the active
one is how 0.0.17 shipped a BLUE theme without its caption images.

    python tools/check_skin_refs.py            report documents that name a missing image
    python tools/check_skin_refs.py --prune    also delete caption images no document names

Only caption images are pruned. The Force layout reads images the MPC run produced
(compact-*-f.png), so "delete every unreferenced file" is not safe; and the plain
names stay because the Blue documents still name them after select_skin.py gold.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKINS = ROOT / "skins"
# Active, Blue and Gold for both layouts. Found by name so a further variant is
# checked without touching this file; the count guards against a rename hiding one.
DOCUMENT_GLOB = "TUI*.json"
EXPECTED_DOCUMENTS = 8
# Both are built on demand when a caption or a blank row is drawn, so a file no skin
# names is a leftover from an earlier layout.
PRUNABLE = ("nav-", "gold-nav-", "table-row-blank-")
IMAGE = re.compile(r"[A-Za-z0-9_./-]+\.png")


def image_refs(document: Path) -> set[str]:
    return set(IMAGE.findall(document.read_text(encoding="utf-8")))


def main() -> int:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument(
        "--prune",
        action="store_true",
        help="delete captions and blank rows that no shipped skin names",
    )
    args = parser.parse_args()

    documents = sorted(SKINS.glob(DOCUMENT_GLOB))
    if len(documents) < EXPECTED_DOCUMENTS:
        print(f"FAIL: {len(documents)} skin documents in {SKINS}, expected {EXPECTED_DOCUMENTS}")
        print("FAIL: run tools/generate_surface.py for both layouts, then tools/generate_skin_variants.py")
        return 1

    present = {path.name for path in SKINS.glob("*.png")}
    total = 0
    missing = 0
    for document in documents:
        named = {Path(ref).name for ref in image_refs(document)}
        total += len(named)
        gone = sorted(named - present)
        if gone:
            missing += len(gone)
            print(f"FAIL: {document.name} names {len(gone)} images that do not exist, e.g. {gone[:3]}")
    if missing:
        print("FAIL: run tools/generate_surface.py for both layouts, then tools/generate_skin_variants.py")
        return 1

    if args.prune:
        named = {Path(ref).name for document in documents for ref in image_refs(document)}
        orphans = sorted(
            path
            for path in SKINS.glob("*.png")
            if path.name.startswith(PRUNABLE) and path.name not in named
        )
        freed = sum(path.stat().st_size for path in orphans)
        for path in orphans:
            path.unlink()
        print(f"Pruned {len(orphans)} unreferenced caption images, {freed / 1048576:.2f} MB")

    print(f"PASS: {total} image references in {len(documents)} shipped skins, every one present")
    return 0


if __name__ == "__main__":
    sys.exit(main())
