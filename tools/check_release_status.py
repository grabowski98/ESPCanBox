#!/usr/bin/env python3
"""Refuses a version tag while CHANGELOG.md does not say the version was tried on a board.

    python -I tools/check_release_status.py VERSION [CHANGELOG.md]

Used by .github/workflows/release.yml for a pushed tag v<VERSION>. The section "## [VERSION] - date" must exist and
hold a line "**Status: ...**" that begins with the try on the bench (or in a car) and does not say "computer only" or "not yet
bench-tested". A tag is a claim that docs/en/testing/bench-test-protocol.md passed; the earlier check looked for
one phrase the changelog no longer used, so it could never fire. Exit code 0 = allowed, 1 = refused.
"""
import os
import re
import sys

REFUSE = ("computer only", "not yet bench-tested", "not bench-tested", "not on a board")
# Only a statement that begins with the try itself: "not tried on the bench" and "bench test pending" are no such thing.
ACCEPT = re.compile(r"(bench-tested|(tried|tested|checked) (only )?(on (the|a|one) (bench|board)|in (a|the|one) car))\b")


def status_of(text, version):
    """(status line or None, reason it is refused or None) for the section of 'version'."""
    heads = list(re.finditer(r"^## \[(.+?)\]", text, re.M))
    section = None
    for i, m in enumerate(heads):
        if m.group(1) == version:
            section = text[m.end():heads[i + 1].start() if i + 1 < len(heads) else len(text)]
            break
    if section is None:
        return None, "CHANGELOG.md has no section [%s]" % version
    m = re.search(r"\*\*Status:(.*?)\*\*", section, re.S)
    if not m:
        return None, "section [%s] has no line '**Status: ...**'" % version
    status = " ".join(m.group(1).split())
    low = status.lower()
    for phrase in REFUSE:
        if phrase in low:
            return status, "the status says '%s'" % phrase
    if not ACCEPT.match(low):
        return status, "the status does not begin with a try on the bench or in a car, for example 'tried on the bench'"
    return status, None


def main(argv):
    if len(argv) not in (2, 3):
        print(__doc__)
        return 2
    path = argv[2] if len(argv) == 3 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "CHANGELOG.md")
    with open(path, encoding="utf-8") as f:
        status, why = status_of(f.read(), argv[1])
    if why:
        print("check_release_status: tag v%s refused: %s%s" % (argv[1], why, " (status: %s)" % status if status else ""))
        print("Run the bench test protocol (docs/en/testing/bench-test-protocol.md) and write the result into CHANGELOG.md.")
        return 1
    print("check_release_status: [%s] %s" % (argv[1], status))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
