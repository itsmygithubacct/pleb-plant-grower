#!/usr/bin/env python3
"""The originality gate, tested against its own fixtures.

`make originality` greps the tree with the ORIG_* patterns defined in the
Makefile. A gate whose patterns silently stopped matching would print PASS
forever, so this reads those exact definitions and checks that every positive
case matches at least one pattern and no negative case matches any.

The cases live base64-encoded in tests/fixtures/originality/ so that the tree
itself never contains the tokens the gate (and the publishing scanner) reject.
"""
from __future__ import annotations

import base64
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FIXTURES = ROOT / "tests" / "fixtures" / "originality"
CHECKED = ("ORIG_ATTRIB", "ORIG_HOMEPATH", "ORIG_HOSTS", "ORIG_HOSTCTX",
           "ORIG_EMAIL")


def patterns() -> dict[str, str]:
    found: dict[str, str] = {}
    for line in (ROOT / "Makefile").read_text(encoding="utf-8").splitlines():
        match = re.match(r"^(ORIG_[A-Z_]+)\s*:=\s*(.*)$", line)
        if match:
            # Make doubles a literal dollar; grep sees one.
            found[match.group(1)] = match.group(2).strip().replace("$$", "$")
    return found


def cases(name: str) -> list[str]:
    out = []
    for raw in (FIXTURES / name).read_text(encoding="utf-8").splitlines():
        if raw.strip() and not raw.startswith("#"):
            out.append(base64.b64decode(raw).decode("utf-8"))
    return out


def grep(pattern: str, text: str, ignore_case: bool) -> bool:
    flags = ["-q", "-E"] + (["-i"] if ignore_case else [])
    run = subprocess.run(["grep", *flags, pattern], input=text + "\n",
                         text=True, check=False)
    if run.returncode > 1:
        raise SystemExit(f"originality-test: grep failed on {pattern!r}")
    return run.returncode == 0


def main() -> int:
    defined = patterns()
    failures = []
    for key in CHECKED + ("ORIG_EMAIL_OK",):
        if key not in defined:
            failures.append(f"{key} is not defined in the Makefile")
    if failures:
        for failure in failures:
            print(f"originality-test: {failure}", file=sys.stderr)
        return 1

    def hits(text: str) -> list[str]:
        out = []
        for key in CHECKED:
            if grep(defined[key], text, key == "ORIG_ATTRIB"):
                if key == "ORIG_EMAIL" and grep(defined["ORIG_EMAIL_OK"],
                                                text, False):
                    continue
                out.append(key)
        return out

    positives = cases("positive_cases.b64")
    negatives = cases("negative_cases.b64")
    for text in positives:
        if not hits(text):
            failures.append(f"positive case not caught: {text!r}")
    for text in negatives:
        caught = hits(text)
        if caught:
            failures.append(f"negative case caught by {caught}: {text!r}")
    if failures:
        for failure in failures:
            print(f"originality-test: {failure}", file=sys.stderr)
        return 1
    print(f"originality-test: PASS ({len(positives)} caught, "
          f"{len(negatives)} allowed)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
