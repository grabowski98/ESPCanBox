#!/usr/bin/env python3
"""Sign a firmware release and check the signature of a downloaded one.

A release holds SHA256SUMS (one line per file) and SHA256SUMS.sig: an ECDSA P-256 / SHA-256 signature (DER) over the
exact bytes of SHA256SUMS. The private key is never in the repository nor on GitHub; the public keys are keys/*.pub.pem.
A signature of any of them is accepted (the main key and a spare one). Why and how: docs/en/safety/signed-releases.md.

    python -I tools/release_sign.py verify DIR              check a downloaded release (every file that is in DIR)
    python -I tools/release_sign.py new-keys KEYDIR         make the main and the spare key pair (asks for passphrases)
    python -I tools/release_sign.py sign DIR --key FILE     sign DIR/SHA256SUMS (asks for the passphrase)
    python -I tools/release_sign.py public                  public keys of keys/ as one base64 line each, for an app

Needs openssl 3 (Git for Windows brings it) and only the Python standard library. The passphrase is typed in the
terminal, never given on the command line. Exit code: 0 = ok, 1 = refused or not valid, 2 = bad usage.
"""
import argparse
import base64
import getpass
import hashlib
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KEYS = os.path.join(ROOT, "keys")
SUMS, SIG = "SHA256SUMS", "SHA256SUMS.sig"
PASS_MIN = 12
PASS_ENV = "ESPCANBOX_SIGN_PASS"
SUM_LINE = re.compile(r"([0-9a-f]{64}) [ *](?:\./)?([0-9A-Za-z][0-9A-Za-z._-]*)")
# DER of a P-256 SubjectPublicKeyInfo up to the 64 bytes of the point (RFC 5480, uncompressed).
P256_SPKI = bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d03010703420004")


class Refused(Exception):
    """A reason to stop, printed without a traceback."""


AVOID_DIRS = []   # directories openssl is never taken from: the release directory being checked (set in main)


def openssl():
    """Path of the openssl program. Never from the current directory or from the release directory: on Windows a
    plain search looks there first, and a file planted next to a downloaded release could fake the result of
    'verify' or see the passphrase of 'sign'. Only absolute PATH entries, only openssl.exe on Windows."""
    avoid = {os.path.normcase(os.path.realpath(d)) for d in [os.getcwd()] + AVOID_DIRS}
    name = "openssl.exe" if os.name == "nt" else "openssl"
    for entry in os.environ.get("PATH", "").split(os.pathsep):
        entry = entry.strip('"')
        if not entry or not os.path.isabs(entry) or os.path.normcase(os.path.realpath(entry)) in avoid:
            continue
        path = os.path.join(entry, name)
        if os.path.isfile(path) and os.access(path, os.X_OK):
            return path
    for base in (os.environ.get("ProgramFiles"), os.environ.get("LOCALAPPDATA")):
        for sub in (("Git",), ("Programs", "Git")):
            path = os.path.join(base or "", *sub, "mingw64", "bin", "openssl.exe")
            if base and os.path.isfile(path):
                return path
    raise Refused("openssl not found: install Git for Windows or OpenSSL 3")


def run(args, passphrase=None, stdin=None):
    """openssl ARGS -> (exit code, stdout, stderr). The passphrase goes through the environment of this one process."""
    env = dict(os.environ)
    if passphrase is not None:
        env[PASS_ENV] = passphrase
    p = subprocess.run([openssl()] + args, input=stdin if stdin is not None else b"", capture_output=True, env=env)
    return p.returncode, p.stdout, p.stderr.decode("utf-8", "replace").strip()


def in_repository(path):
    path = os.path.realpath(path)
    while True:
        if os.path.exists(os.path.join(path, ".git")):
            return path
        up = os.path.dirname(path)
        if up == path:
            return None
        path = up


def read_public(path):
    """PEM file -> DER of a P-256 public key."""
    with open(path, encoding="ascii") as f:
        m = re.fullmatch(r"\s*-----BEGIN PUBLIC KEY-----(.*?)-----END PUBLIC KEY-----\s*", f.read(), re.S)
    der = base64.b64decode("".join(m.group(1).split()), validate=True) if m else b""
    if len(der) != len(P256_SPKI) + 64 or not der.startswith(P256_SPKI):
        raise Refused("%s: not one P-256 public key" % path)
    return der


def public_keys(paths=None):
    if paths is None:
        names = sorted(n for n in os.listdir(KEYS) if n.endswith(".pub.pem")) if os.path.isdir(KEYS) else []
        paths = [os.path.join(KEYS, n) for n in names]
    if not paths:
        raise Refused("no public key: keys/ has no *.pub.pem file and no --pub was given")
    return [(p, read_public(p)) for p in paths]


def parse_sums(data):
    """Strict: a line that is not '<64 hex>  name' or a name that comes twice refuses the whole file."""
    files = {}
    try:
        lines = data.decode("ascii").split("\n")
    except UnicodeDecodeError:
        raise Refused("%s: not plain text" % SUMS)
    if lines[-1] != "" or len(lines) < 2:
        raise Refused("%s: empty or cut off" % SUMS)
    for n, line in enumerate(lines[:-1], 1):
        m = SUM_LINE.fullmatch(line)
        if not m:
            raise Refused("%s: line %d is not '<sha256>  <file name>'" % (SUMS, n))
        if m.group(2) in files:
            raise Refused("%s: %s is listed twice" % (SUMS, m.group(2)))
        files[m.group(2)] = m.group(1)
    return files


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def read_dir(directory):
    try:
        with open(os.path.join(directory, SUMS), "rb") as f:
            return f.read()
    except OSError as e:
        raise Refused("cannot read %s: %s" % (SUMS, e.strerror))


def all_files(directory):
    """Every file of the directory, subdirectories included, as relative paths with '/'."""
    return sorted(os.path.relpath(os.path.join(base, n), directory).replace(os.sep, "/")
                  for base, _, names in os.walk(directory) for n in names)


def check_files(directory, files, need_all):
    """Files of the directory against the list. An image that is not listed is always an error."""
    bad, good = [], []
    for name, want in sorted(files.items()):
        path = os.path.join(directory, name)
        if not os.path.isfile(path):
            if need_all:
                bad.append("missing: %s" % name)
        elif sha256(path) != want:
            bad.append("CHANGED: %s does not match %s" % (name, SUMS))
        else:
            good.append(name)
    for name in all_files(directory):
        if name.lower().endswith(".bin") and name not in files:
            bad.append("not listed in %s: %s" % (SUMS, name))
    if bad:
        raise Refused("\n".join(bad))
    return good


def signed_by(directory, keys):
    """Path of the public key whose signature over SHA256SUMS is valid; Refused when there is none."""
    sig = os.path.join(directory, SIG)
    if not os.path.isfile(sig):
        raise Refused("NOT SIGNED: there is no %s" % SIG)
    for path, _ in keys:
        if run(["dgst", "-sha256", "-verify", path, "-signature", sig, os.path.join(directory, SUMS)])[0] == 0:
            return path
    raise Refused("BAD SIGNATURE: %s was not made with a known key for this %s" % (SIG, SUMS))


def cmd_verify(a):
    data = read_dir(a.dir)
    key = signed_by(a.dir, public_keys(a.pub))          # the signature first: an unsigned list says nothing
    good = check_files(a.dir, parse_sums(data), need_all=False)
    if not good:
        raise Refused("the signature is valid, but no file of the list is in this directory")
    for name in good:
        print("ok  %s" % name)
    # Files the signed list does not name are not covered by the signature: say so, a valid result must not be
    # read as "everything in this folder is genuine" (images, *.bin, not in the list are refused above).
    listed = parse_sums(data)
    loose = [n for n in all_files(a.dir) if n not in listed and n not in (SUMS, SIG)]
    for name in loose:
        print("NOT CHECKED  %s (not in %s: the signature says nothing about it)" % (name, SUMS))
    print("signature valid (%s), %d file(s) unchanged%s" % (os.path.basename(key), len(good),
          ", %d file(s) NOT CHECKED" % len(loose) if loose else ""))


def ask_new_passphrase(what):
    while True:
        first = getpass.getpass("New passphrase for the %s key (at least %d characters): " % (what, PASS_MIN))
        if len(first) < PASS_MIN:
            print("too short")
        elif getpass.getpass("The same passphrase again: ") != first:
            print("the two are different")
        else:
            return first


def cmd_new_keys(a):
    target = os.path.abspath(a.keydir)
    os.makedirs(target, exist_ok=True)
    repo = in_repository(target)
    if repo:
        raise Refused("%s is inside the repository %s: private keys must stay outside" % (target, repo))
    names = [("main", "release"), ("spare", "spare")]
    for _, base in names:
        for ext in (".key.pem", ".pub.pem"):
            if os.path.exists(os.path.join(target, base + ext)):
                raise Refused("%s exists already: nothing was changed" % os.path.join(target, base + ext))
    for what, base in names:
        passphrase = ask_new_passphrase(what)
        rc, plain, err = run(["genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256"])
        if rc != 0:
            raise Refused("openssl genpkey: " + err)
        rc, pub, err = run(["pkey", "-pubout"], stdin=plain)
        if rc != 0:
            raise Refused("openssl pkey: " + err)
        # The unencrypted key exists only in the memory of this process: the file is written encrypted.
        rc, enc, err = run(["pkcs8", "-topk8", "-scrypt", "-v2", "aes-256-cbc", "-passout", "env:" + PASS_ENV],
                           passphrase=passphrase, stdin=plain)
        if rc != 0 or b"BEGIN ENCRYPTED PRIVATE KEY" not in enc:
            raise Refused("openssl pkcs8: " + err)
        fd = os.open(os.path.join(target, base + ".key.pem"),
                     os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600)
        with os.fdopen(fd, "wb") as f:
            f.write(enc)
        with open(os.path.join(target, base + ".pub.pem"), "xb") as f:
            f.write(pub.replace(b"\r\n", b"\n"))
        print("%s key: %s" % (what, os.path.join(target, base + ".key.pem")))
    print("\nPublic, copy both into keys/ of the repository: release.pub.pem and spare.pub.pem.\n"
          "Private, never copy into the project: release.key.pem and spare.key.pem. Move spare.key.pem to a USB stick\n"
          "kept elsewhere, and put a copy of release.key.pem there too. A forgotten passphrase cannot be recovered.")


def cmd_sign(a):
    keys = public_keys(a.pub)
    if in_repository(os.path.dirname(os.path.abspath(a.key))):
        raise Refused("the private key is inside a repository: move it out first")
    data = read_dir(a.dir)
    files = parse_sums(data)
    for name in check_files(a.dir, files, need_all=True):
        print("%s  %s" % (files[name], name))
    sig = os.path.join(a.dir, SIG)
    if os.path.exists(sig):
        raise Refused("%s exists already: remove it to sign again" % sig)
    passphrase = getpass.getpass("Passphrase of %s to sign these %d files: " % (os.path.basename(a.key), len(files)))
    rc, out, err = run(["dgst", "-sha256", "-sign", a.key, "-passin", "env:" + PASS_ENV], passphrase=passphrase, stdin=data)
    if rc != 0 or not out:
        raise Refused("not signed (wrong passphrase or not a key file)" + (": " + err.splitlines()[0] if err else ""))
    with open(sig, "xb") as f:
        f.write(out)
    try:
        key = signed_by(a.dir, keys)                    # also catches a private key that nobody trusts
    except Refused:
        os.remove(sig)
        raise Refused("this key does not belong to any public key in use: not signed")
    print("signed: %s (%s)" % (sig, os.path.basename(key)))


def cmd_public(a):
    for path, der in public_keys(a.pub):
        print("%s  %s" % (os.path.basename(path), base64.b64encode(der).decode("ascii")))


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    for name, func in (("verify", cmd_verify), ("sign", cmd_sign), ("public", cmd_public), ("new-keys", cmd_new_keys)):
        s = sub.add_parser(name)
        s.set_defaults(func=func)
        if name == "new-keys":
            s.add_argument("keydir")
            continue
        if name != "public":
            s.add_argument("dir")
        if name == "sign":
            s.add_argument("--key", required=True)
        s.add_argument("--pub", action="append", help="public key file instead of keys/*.pub.pem (may be repeated)")
    a = p.parse_args(argv)
    AVOID_DIRS[:] = [a.dir] if getattr(a, "dir", None) else []
    try:
        a.func(a)
    except (Refused, OSError, ValueError) as e:
        print("release_sign: %s" % e, file=sys.stderr)
        return 1
    except (KeyboardInterrupt, EOFError):
        print("\nrelease_sign: stopped", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
