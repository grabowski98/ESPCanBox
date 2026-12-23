#!/usr/bin/env python3
"""Look for private data in the repository tree before anything is published.

Text files are scanned line by line, binary files through their printable strings (like
`strings`, runs of 4+ printable ASCII bytes). File and directory names are scanned too.
Build output that never goes into the repository (.git, .pio, .build_host, __pycache__) is skipped.

Rules (all are errors unless noted):
  vin            a VIN of the PSA group (VF3 + 14 characters)
  vin-frame      a CAN frame 336#, 3B6# or 2B6# with non-zero data (these frames carry the VIN
                 on PSA AEE2010 cars; tools/sanitize_capture.py overwrites them with zeros)
  email          an e-mail address (except example.com / example.org / users.noreply.github.com, and
                 except in the verbatim third-party licence texts under LICENSES/third-party/ or
                 licenses/third-party/ of a release archive: their copyright lines name the upstream
                 authors and must not be changed; every other rule still applies there)
  user-path      a Windows profile path (drive letter, colon, slash, "Users")
  mac            a MAC address written with ':' or '-'
  ssid-suffix    the device access point name with the real 4-hex-digit suffix of a unit
                 (documentation placeholders A1B2, ABCD, 0000, 1234 are allowed)
  literal        a known private value of the author's car or devices (serial numbers, VIN parts,
                 part numbers), taken from the local private list (below)
  owner-name     the author's first name, from the local private list; with --warn-only it is a
                 warning in files under firmware/ and extras/

The private list is a local file that is never committed, not even as hashes: --extra FILE, else
the file named by the environment variable SCAN_PRIVATE_LIST, else ~/.espcanbox/private_values.txt
if it exists. Without it only the generic rules run (CI on GitHub). One entry per line, '#' starts a
comment:
  VALUE                                  a literal (character class guessed from the value)
  owner-name:VALUE                       the author's name
  sha256:RULE:LENGTH:CLASS:HEX           RULE literal or owner-name, CLASS alpha, digit, hex or alnum,
                                         HEX = first 32 hex digits of sha256(lower(value))
With --warn-only every hit under _staging/ is a warning too: that directory is raw material for
stage E10, is never published and is removed in E10 (tools/check_excluded.py checks that).

Usage:
    python -I tools/scan_private.py PATH [--warn-only] [--extra FILE] [--no-private-list] [--quiet]
Exit code: 0 = no errors (warnings allowed), 1 = errors found, 2 = bad usage.
Uses only the Python standard library.
"""
import argparse
import hashlib
import os
import re
import sys
import zipfile

SKIP_DIRS = {".git", ".pio", ".build_host", "__pycache__", ".venv", "node_modules", "site"}

# --- plain patterns (safe to publish: they name no private value) ---
VIN_RE = re.compile(r"VF3[0-9A-Z]{14}")
VIN_FRAME_RE = re.compile(r"(?<![0-9A-Fa-f])(336|3B6|2B6)#([0-9A-Fa-f]+)")
EMAIL_RE = re.compile(r"[A-Za-z0-9._%+-]+@([A-Za-z0-9-]+\.)+[A-Za-z]{2,}")
EMAIL_OK = ("example.com", "example.org", "users.noreply.github.com")
# Verbatim upstream licence texts (repository: LICENSES/third-party/, release archive: licenses/third-party/).
THIRD_PARTY_RE = re.compile(r"(^|/)licenses/third-party/", re.IGNORECASE)
USER_PATH_RE = re.compile(r"[A-Za-z]:(\\\\|\\|/)+Users", re.IGNORECASE)
MAC_RE = re.compile(r"(?<![0-9A-Fa-f:-])([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}(?![0-9A-Fa-f:-])")
def _ssid_prefixes():
    """The access point prefix of the prototype firmware (historical) and the current one (project.json)."""
    prefixes = ["Centralka-508-"]
    try:
        import json
        with open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "project.json"),
                  encoding="utf-8") as f:
            cur = json.load(f).get("ap_ssid_prefix")
        if isinstance(cur, str) and cur and cur not in prefixes:
            prefixes.append(cur)
    except (OSError, ValueError):
        pass
    return prefixes


SSID_RE = re.compile(r"(?:%s)([0-9A-F]{4})(?![0-9A-Za-z])" % "|".join(re.escape(p) for p in _ssid_prefixes()))
SSID_PLACEHOLDERS = ("A1B2", "ABCD", "0000", "1234")

# --- hashed private values: (rule, length, character class, sha256(lower(value))[:32]) ---
# The scanner checks every substring of the given length inside runs of the character class.
CLASSES = {
    "alpha": re.compile(r"[A-Za-z]+"),
    "digit": re.compile(r"[0-9]+"),
    "hex": re.compile(r"[0-9A-Fa-f]+"),
    "alnum": re.compile(r"[0-9A-Za-z]+"),
}
HASHED = []   # private values live in a local list, not in the repository (see private_list_path)

STRINGS_RE = re.compile(rb"[\x20-\x7e]{4,}")
WIDE_RE = re.compile(rb"(?:[\x20-\x7e]\x00){4,}")   # the same text as UTF-16LE inside a binary file
ZIP_MEMBER_MAX = 64 * 1024 * 1024                   # a larger archive member is reported, not read


def utf16_text(data):
    """Text of a UTF-16 file (PowerShell 5 writes logs this way), or None. With a byte order mark, or without one
    when nearly every second byte is zero."""
    if data[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return data.decode("utf-16", "replace")
    head = data[:4096]
    if len(head) < 8:
        return None
    odd = head[1::2].count(0) / max(1, len(head[1::2]))
    even = head[0::2].count(0) / max(1, len(head[0::2]))
    if odd > 0.6 and even < 0.1:
        return data.decode("utf-16-le", "replace")
    if even > 0.6 and odd < 0.1:
        return data.decode("utf-16-be", "replace")
    return None


def h(text):
    return hashlib.sha256(text.lower().encode("utf-8")).hexdigest()[:32]


def value_class(value):
    return "digit" if value.isdigit() else "hex" if re.fullmatch(r"[0-9A-Fa-f]+", value) else \
        "alpha" if value.isalpha() else "alnum"


def parse_private_list(lines):
    """Entries of the local private list -> [(rule, length, class, hash)]. Raises ValueError on a bad line."""
    out = []
    for no, raw in enumerate(lines, 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if line.startswith("sha256:"):
            parts = line.split(":")
            if len(parts) != 5 or parts[1] not in ("literal", "owner-name") or not parts[2].isdigit() \
                    or parts[3] not in CLASSES or not re.fullmatch(r"[0-9a-f]{32}", parts[4]):
                raise ValueError("line %d: expected sha256:RULE:LENGTH:CLASS:HEX32" % no)
            out.append((parts[1], int(parts[2]), parts[3], parts[4]))
            continue
        rule = "literal"
        if line.startswith("owner-name:"):
            rule, line = "owner-name", line[len("owner-name:"):].strip()
        if not re.fullmatch(r"[0-9A-Za-z]+", line):
            raise ValueError("line %d: a value has letters and digits only" % no)
        out.append((rule, len(line), value_class(line), h(line)))
    return out


def private_list_path(extra, disabled):
    """The local private list in use, or None."""
    if disabled:
        return None
    if extra:
        return extra
    env = os.environ.get("SCAN_PRIVATE_LIST")
    if env:
        return env
    default = os.path.join(os.path.expanduser("~"), ".espcanbox", "private_values.txt")
    return default if os.path.isfile(default) else None


class Scanner:
    def __init__(self, root, warn_only, extra, quiet):
        self.root = root
        self.warn_only = warn_only
        self.quiet = quiet
        self.errors = 0
        self.warnings = 0
        self.files = 0
        hashed = list(HASHED) + list(extra)
        # group by (class, length) -> {hash: rule}
        self.groups = {}
        for rule, length, cls, digest in hashed:
            self.groups.setdefault((cls, length), {})[digest] = rule
        self.memo = {}

    def report(self, path, where, rule, snippet):
        rel = os.path.relpath(path, self.root).replace(os.sep, "/")
        top = rel.split("/")[0]
        warn = self.warn_only and (top == "_staging" or (rule == "owner-name" and top in ("firmware", "extras")))
        if warn:
            self.warnings += 1
        else:
            self.errors += 1
        if not self.quiet or not warn:
            masked = snippet if len(snippet) <= 4 else snippet[:2] + "*" * (len(snippet) - 4) + snippet[-2:]
            print("%s %s:%s: %s (%s)" % ("WARN " if warn else "ERROR", rel, where, rule, masked))

    def hashed_hits(self, text):
        hits = []
        for (cls, length), table in self.groups.items():
            for m in CLASSES[cls].finditer(text):
                run = m.group(0)
                if len(run) < length:
                    continue
                for i in range(len(run) - length + 1):
                    sub = run[i:i + length].lower()
                    key = (cls, sub)
                    rule = self.memo.get(key)
                    if rule is None:
                        rule = table.get(h(sub), "")
                        self.memo[key] = rule
                    if rule:
                        hits.append((rule, run[i:i + length]))
        return hits

    def check_text(self, path, where, text):
        for m in VIN_RE.finditer(text):
            self.report(path, where, "vin", m.group(0))
        for m in VIN_FRAME_RE.finditer(text):
            if m.group(2).strip("0"):
                self.report(path, where, "vin-frame", m.group(0))
        rel = os.path.relpath(path, self.root).replace(os.sep, "/")
        upstream_text = THIRD_PARTY_RE.search(rel) is not None
        for m in EMAIL_RE.finditer(text):
            if not m.group(0).lower().endswith(EMAIL_OK) and not upstream_text:
                self.report(path, where, "email", m.group(0))
        for m in USER_PATH_RE.finditer(text):
            self.report(path, where, "user-path", m.group(0))
        for m in MAC_RE.finditer(text):
            self.report(path, where, "mac", m.group(0))
        for m in SSID_RE.finditer(text):
            if m.group(1) not in SSID_PLACEHOLDERS:
                self.report(path, where, "ssid-suffix", m.group(0))
        for rule, value in self.hashed_hits(text):
            self.report(path, where, rule, value)

    def scan_file(self, path):
        self.files += 1
        self.check_text(path, "name", os.path.basename(path))
        try:
            with open(path, "rb") as f:
                data = f.read()
        except OSError as e:
            print("ERROR %s: cannot read (%s)" % (path, e))
            self.errors += 1
            return
        self.scan_bytes(path, data)
        # ZIP containers (3MF, docx ...): the members are compressed, so their text is invisible above.
        try:
            is_zip = zipfile.is_zipfile(path)
        except OSError:
            is_zip = False
        if is_zip:
            try:
                with zipfile.ZipFile(path) as z:
                    for info in z.infolist():
                        inner = "%s!%s" % (path, info.filename)
                        self.check_text(inner, "name", os.path.basename(info.filename.rstrip("/")))
                        if info.is_dir():
                            continue
                        if info.file_size > ZIP_MEMBER_MAX:
                            print("ERROR %s: archive member too large to scan (%d bytes)" % (inner, info.file_size))
                            self.errors += 1
                            continue
                        self.scan_bytes(inner, z.read(info))
            except (zipfile.BadZipFile, RuntimeError, NotImplementedError, OSError) as e:
                print("ERROR %s: cannot read the archive (%s)" % (path, e))
                self.errors += 1

    def scan_bytes(self, path, data):
        text = None
        if b"\x00" not in data:
            try:
                text = data.decode("utf-8")
            except UnicodeDecodeError:
                text = None
        else:
            text = utf16_text(data)
        if text is not None:
            for no, line in enumerate(text.splitlines(), 1):
                self.check_text(path, str(no), line)
        else:
            for m in STRINGS_RE.finditer(data):
                self.check_text(path, "@%d" % m.start(), m.group(0).decode("ascii"))
            for m in WIDE_RE.finditer(data):
                self.check_text(path, "@%dw" % m.start(), m.group(0).decode("utf-16-le"))

    def scan(self):
        if os.path.isfile(self.root):
            path = self.root
            self.root = os.path.dirname(path) or "."
            self.scan_file(path)
            return
        for base, dirs, files in os.walk(self.root):
            dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS)
            for d in dirs:
                self.check_text(os.path.join(base, d), "name", d)
            for name in sorted(files):
                self.scan_file(os.path.join(base, name))


def main():
    ap = argparse.ArgumentParser(description="Scan a tree for private data before publishing.")
    ap.add_argument("path", help="directory (or file) to scan")
    ap.add_argument("--warn-only", action="store_true",
                    help="author's first name under firmware/ and extras/ is a warning, not an error")
    ap.add_argument("--extra", help="local private list (default: $SCAN_PRIVATE_LIST, else "
                                    "~/.espcanbox/private_values.txt if it exists); never committed")
    ap.add_argument("--no-private-list", action="store_true", help="generic rules only")
    ap.add_argument("--quiet", action="store_true", help="print errors only")
    args = ap.parse_args()
    if not os.path.exists(args.path):
        print("no such path: " + args.path, file=sys.stderr)
        return 2
    extra = []
    plist = private_list_path(args.extra, args.no_private_list)
    if plist:
        try:
            with open(plist, encoding="utf-8") as f:
                extra = parse_private_list(f)
        except (OSError, ValueError) as e:
            print("private list %s: %s" % (plist, e), file=sys.stderr)
            return 2
    root = os.path.abspath(args.path)
    s = Scanner(root, args.warn_only, extra, args.quiet)
    s.scan()
    print("scan_private: %d files, %d errors, %d warnings, %s" % (
        s.files, s.errors, s.warnings,
        "private list: %d entries" % len(extra) if plist else "no private list (generic rules only)"))
    return 1 if s.errors else 0


if __name__ == "__main__":
    sys.exit(main())
