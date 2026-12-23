#!/usr/bin/env python3
"""Tests of tools/release_sign.py with throwaway keys in a temporary directory, and of the fixed test vectors in
tools/test_data/release_sig/ (used by an app to test its own check). Needs openssl 3.

    python -I tools/test_release_sign.py
"""
import contextlib
import importlib.util
import io
import os
import shutil
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("release_sign", os.path.join(HERE, "release_sign.py"))
rs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rs)

PASS = "only for this test 1"
VECTORS = os.path.join(HERE, "test_data", "release_sig")


def call(*args, answers=()):
    """(exit code, printed text); 'answers' are typed at the passphrase prompts."""
    out = io.StringIO()
    with mock.patch.object(rs.getpass, "getpass", side_effect=list(answers)), \
            contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        code = rs.main(list(args))
    return code, out.getvalue()


class SignTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.top = tempfile.mkdtemp(prefix="release_sign_")
        cls.keys = os.path.join(cls.top, "keys")
        cls.first = call("new-keys", cls.keys, answers=["short", PASS, "another one 12345", PASS, PASS, PASS, PASS])
        cls.main_key = os.path.join(cls.keys, "release.key.pem")
        cls.spare_key = os.path.join(cls.keys, "spare.key.pem")
        cls.pub = ["--pub", os.path.join(cls.keys, "release.pub.pem"), "--pub", os.path.join(cls.keys, "spare.pub.pem")]

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.top)

    def setUp(self):
        self.dir = tempfile.mkdtemp(dir=self.top)
        lines = []
        for name in ("decoder_wifi_v2-9.9.9.bin", "listen-9.9.9.bin", "source.tar.gz"):
            self.write(name, name.encode() * 100)
            lines.append("%s  ./%s\n" % (rs.sha256(os.path.join(self.dir, name)), name))
        self.write(rs.SUMS, "".join(lines).encode())

    def write(self, name, data):
        with open(os.path.join(self.dir, name), "wb") as f:
            f.write(data)

    def read(self, name):
        with open(os.path.join(self.dir, name), "rb") as f:
            return f.read()

    def sign(self, key=None, passphrase=PASS):
        return call("sign", self.dir, "--key", key or self.main_key, *self.pub, answers=[passphrase])

    def verify(self):
        return call("verify", self.dir, *self.pub)

    def test_new_keys(self):
        code, text = self.first                     # too short, two different, then accepted; the same for the spare
        self.assertEqual(code, 0, text)
        self.assertIn("too short", text)
        self.assertIn("different", text)
        for name in ("release", "spare"):
            with open(os.path.join(self.keys, name + ".key.pem")) as f:
                body = f.read()
            self.assertTrue(body.startswith("-----BEGIN ENCRYPTED PRIVATE KEY-----"))
            self.assertNotIn("BEGIN PRIVATE KEY", body)
            self.assertNotIn(PASS, body)
        self.assertNotEqual(*[rs.read_public(self.pub[i]) for i in (1, 3)])

    def test_new_keys_never_overwrites(self):
        before = rs.sha256(self.main_key)
        code, text = call("new-keys", self.keys)
        self.assertEqual((code, rs.sha256(self.main_key)), (1, before), text)

    def test_new_keys_refuses_a_repository(self):
        repo = os.path.join(self.dir, "repo")
        os.makedirs(os.path.join(repo, ".git"))
        code, text = call("new-keys", os.path.join(repo, "sub", "keys"))
        self.assertEqual(code, 1)
        self.assertIn("inside the repository", text)
        self.assertEqual(os.listdir(os.path.join(repo, "sub", "keys")), [])

    def test_sign_and_verify(self):
        for key in (self.main_key, self.spare_key):
            code, text = self.sign(key)
            self.assertEqual(code, 0, text)
            code, text = self.verify()
            self.assertEqual(code, 0, text)
            self.assertIn("3 file(s) unchanged", text)
            os.remove(os.path.join(self.dir, rs.SIG))

    def test_verify_only_some_files(self):
        self.sign()
        os.remove(os.path.join(self.dir, "listen-9.9.9.bin"))
        self.assertEqual(self.verify()[0], 0)

    def test_changed_file(self):
        self.sign()
        self.write("listen-9.9.9.bin", b"evil")
        code, text = self.verify()
        self.assertEqual(code, 1)
        self.assertIn("CHANGED: listen-9.9.9.bin", text)

    def test_changed_file_with_matching_sums(self):
        """The attack this is for: the image and its checksum are replaced together."""
        self.sign()
        old = rs.sha256(os.path.join(self.dir, "listen-9.9.9.bin"))
        self.write("listen-9.9.9.bin", b"evil")
        new = rs.sha256(os.path.join(self.dir, "listen-9.9.9.bin"))
        self.write(rs.SUMS, self.read(rs.SUMS).replace(old.encode(), new.encode()))
        code, text = self.verify()
        self.assertEqual(code, 1)
        self.assertIn("BAD SIGNATURE", text)

    def test_unsigned_and_foreign(self):
        code, text = self.verify()
        self.assertEqual(code, 1)
        self.assertIn("NOT SIGNED", text)
        self.sign()
        code, text = call("verify", self.dir, "--pub", os.path.join(VECTORS, "test.pub.pem"))
        self.assertEqual(code, 1)
        self.assertIn("BAD SIGNATURE", text)

    def test_broken_signature(self):
        self.sign()
        good = self.read(rs.SIG)
        for bad in (b"", good[:-1], good[:10] + bytes([good[10] ^ 1]) + good[11:]):
            self.write(rs.SIG, bad)
            self.assertEqual(self.verify()[0], 1)

    def test_image_not_listed(self):
        self.write("extra.bin", b"x")
        code, text = self.sign()
        self.assertEqual(code, 1)
        self.assertIn("not listed", text)
        self.assertFalse(os.path.exists(os.path.join(self.dir, rs.SIG)))

    def test_openssl_never_from_the_current_or_release_directory(self):
        # A program planted next to a downloaded release must not be used, even when that folder is the current
        # directory or is on PATH (plain search on Windows looks into the current directory first).
        real = rs.openssl()
        for name in ("openssl.exe", "openssl", "openssl.cmd", "openssl.bat"):
            self.write(name, b"planted")
            os.chmod(os.path.join(self.dir, name), 0o755)
        old_cwd, old_path = os.getcwd(), os.environ.get("PATH", "")
        try:
            os.chdir(self.dir)
            os.environ["PATH"] = os.pathsep.join(["", ".", self.dir, old_path])
            self.assertEqual(os.path.normcase(rs.openssl()), os.path.normcase(real))
            os.chdir(old_cwd)
            rs.AVOID_DIRS[:] = [self.dir]            # not the current directory, but the release directory
            self.assertEqual(os.path.normcase(rs.openssl()), os.path.normcase(real))
        finally:
            os.chdir(old_cwd)
            os.environ["PATH"] = old_path
            rs.AVOID_DIRS[:] = []

    def test_verify_names_files_outside_the_list(self):
        self.assertEqual(self.sign()[0], 0)
        code, text = call("verify", self.dir, *self.pub)
        self.assertEqual(code, 0)
        self.assertNotIn("NOT CHECKED", text)
        self.write("flash-me.img", b"x")
        code, text = call("verify", self.dir, *self.pub)
        self.assertEqual(code, 0)
        self.assertIn("NOT CHECKED  flash-me.img", text)
        self.assertIn("1 file(s) NOT CHECKED", text)

    def test_sign_refuses(self):
        self.assertEqual(self.sign(passphrase="wrong passphrase")[0], 1)
        self.assertFalse(os.path.exists(os.path.join(self.dir, rs.SIG)))
        code, text = call("sign", self.dir, "--key", self.spare_key, "--pub", self.pub[1], answers=[PASS])
        self.assertEqual(code, 1)                   # a key that no published public key belongs to
        self.assertIn("does not belong", text)
        self.assertFalse(os.path.exists(os.path.join(self.dir, rs.SIG)))
        os.remove(os.path.join(self.dir, "source.tar.gz"))
        code, text = self.sign()
        self.assertEqual(code, 1)
        self.assertIn("missing: source.tar.gz", text)

    def test_sign_does_not_overwrite(self):
        self.sign()
        before = self.read(rs.SIG)
        self.assertEqual(self.sign()[0], 1)
        self.assertEqual(self.read(rs.SIG), before)

    def test_sums_are_strict(self):
        h = "0" * 64
        for bad in ("", h + "  a.bin", h + "  a.bin\n" + h + "  a.bin\n", h + "  ../a.bin\n", h + "  /a.bin\n",
                    h[:-1] + "  a.bin\n", h + "  a b.bin\n", "\n", h + "  a.bin\r\n", h.replace("0", "G") + "  a.bin\n"):
            with self.assertRaises(rs.Refused, msg=repr(bad)):
                rs.parse_sums(bad.encode())
        self.assertEqual(rs.parse_sums((h + "  ./a.bin\n" + h + " *b.bin\n").encode()), {"a.bin": h, "b.bin": h})

    def test_no_keys(self):
        with mock.patch.object(rs, "KEYS", os.path.join(self.dir, "none")):
            code, text = call("verify", self.dir)
        self.assertEqual(code, 1)
        self.assertIn("no public key", text)

    def test_vectors(self):
        pub = [("test", rs.read_public(os.path.join(VECTORS, "test.pub.pem")))]
        paths = [(os.path.join(VECTORS, "test.pub.pem"), pub[0][1])]
        other = [(os.path.join(VECTORS, "other.pub.pem"), rs.read_public(os.path.join(VECTORS, "other.pub.pem")))]
        self.assertTrue(rs.signed_by(VECTORS, other + paths).endswith("test.pub.pem"))
        with self.assertRaises(rs.Refused):
            rs.signed_by(VECTORS, other)
        code, text = call("verify", VECTORS, "--pub", os.path.join(VECTORS, "test.pub.pem"))
        self.assertEqual(code, 0, text)


if __name__ == "__main__":
    unittest.main(verbosity=1)
