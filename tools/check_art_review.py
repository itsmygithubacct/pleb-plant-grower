#!/usr/bin/env python3
"""Art review gate.

Every atlas and bitmap named in assets/graphics/manifest.json must have an
entry in docs/art-review.json whose sha256 matches the committed file and whose
verdict is 'accept'. Generated art is never committed on an agent's say-so.

A record may also say 'pending': art an agent has reviewed and integrated,
awaiting the owner. `make test` lets pending art through, listed by name, so
work can continue; `--strict` (which `make release-gate` uses) does not, so
nothing ships until the owner has looked.

Passes trivially on an empty manifest, which is why it exists from Milestone 0.
"""
from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "assets" / "graphics" / "manifest.json"
REVIEW = ROOT / "docs" / "art-review.json"


def load(path: Path) -> dict:
    if not path.exists() or path.stat().st_size == 0:
        return {}
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        print(f"art-review: {path.name} is not valid JSON: {exc}",
              file=sys.stderr)
        raise SystemExit(1)


def main(argv: list[str]) -> int:
    strict = "--strict" in argv[1:]
    manifest = load(MANIFEST)
    entries = manifest.get("entries", []) if manifest else []
    if not entries:
        print("test-art-review: PASS (no art yet)")
        return 0

    review = load(REVIEW)
    reviewed = {e.get("path"): e for e in review.get("entries", [])}
    failures = []
    pending = []

    for item in entries:
        rel = item.get("path")
        if rel is None:
            failures.append("manifest entry without a path")
            continue
        record = reviewed.get(rel)
        if record is None:
            failures.append(f"{rel}: no review record")
            continue
        verdict = record.get("verdict")
        if verdict == "pending" and not strict:
            pending.append(rel)
        elif verdict != "accept":
            failures.append(f"{rel}: verdict is {record.get('verdict')!r}")
            continue
        # Manifest paths are relative to the MANIFEST, not to the repository
        # root: the manifest lives at assets/graphics/ and says
        # "atlases/pothos.png". Resolving from the root looked for
        # <repo>/atlases/pothos.png and reported every single entry missing.
        #
        # This gate had never run against a non-empty manifest -- it passes
        # trivially on an empty one by design -- so the defect sat here from
        # Milestone 0 until the first real art landed. It failed safe, which is
        # the right direction for a gate to be wrong in.
        blob = MANIFEST.parent / rel
        if not blob.exists():
            failures.append(f"{rel}: named in the manifest but not on disk")
            continue
        digest = hashlib.sha256(blob.read_bytes()).hexdigest()
        if digest != record.get("sha256"):
            failures.append(f"{rel}: sha256 does not match the reviewed file")

    if failures:
        for f in failures:
            print(f"art-review: {f}", file=sys.stderr)
        return 1
    for rel in pending:
        print(f"art-review: {rel} awaits the owner's verdict "
              "(release-gate will refuse it)")
    label = "strict, " if strict else ""
    print(f"test-art-review: PASS ({label}{len(entries)} reviewed, "
          f"{len(pending)} pending)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
