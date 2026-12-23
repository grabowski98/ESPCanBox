#!/usr/bin/env python3
"""Tests of the release status check, of the private data scanner on UTF-16 text and ZIP containers, and of the
letter case in check_excluded.py. Temporary files only.

    python -I tools/test_check_tools.py
"""
import contextlib
import importlib.util
import io
import os
import shutil
import sys
import tempfile
import unittest
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


status = load("check_release_status")
scan = load("scan_private")
excluded = load("check_excluded")

LOG = """## [Unreleased]

**Status: tried on a computer only.** Host tests pass; not on a board, not in a car.

## [2.6.0] - 2026-12-24

**Status: tried on the bench only.** Nothing was checked in a car.

## [2.5.9] - 2026-12-01

Words without a status line.

## [2.0.0] - 2026-11-20

**Status: bench-tested and tried in one car.**
"""


class StatusTest(unittest.TestCase):
    def test_sections(self):
        self.assertEqual(status.status_of(LOG, "2.6.0")[1], None)
        self.assertEqual(status.status_of(LOG, "2.0.0")[1], None)
        self.assertIn("computer only", status.status_of(LOG, "Unreleased")[1])
        self.assertIn("no line", status.status_of(LOG, "2.5.9")[1])
        self.assertIn("no section", status.status_of(LOG, "2.7.0")[1])

    def test_refused_words_win(self):
        text = "## [3.0.0] - x\n\n**Status: not yet bench-tested, the bench is busy.**\n"
        self.assertIn("not yet bench-tested", status.status_of(text, "3.0.0")[1])
        text = "## [3.0.0] - x\n\n**Status: works for me.**\n"
        self.assertIn("does not begin", status.status_of(text, "3.0.0")[1])
        for words in ("not tried on the bench.", "host tests only, bench test pending."):
            self.assertIn("does not begin", status.status_of("## [3.0.0] - x\n\n**Status: %s**\n" % words, "3.0.0")[1], words)

    def test_the_real_changelog(self):
        # The section being prepared says "computer only": a tag made from it must be refused; released ones pass.
        with open(os.path.join(os.path.dirname(HERE), "CHANGELOG.md"), encoding="utf-8") as f:
            text = f.read()
        self.assertEqual(status.status_of(text, "2.5.2")[1], None)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(status.main(["x", "9.9.9"]), 1)


class ScanTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="scan_private_")

    def tearDown(self):
        shutil.rmtree(self.dir)

    def hits(self):
        s = scan.Scanner(self.dir, False, [], True)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            s.scan()
        return s.errors, out.getvalue()

    def secret(self):
        return "path C:" + chr(92) + "Users" + chr(92) + "someone" + chr(92) + "log.txt"   # built here, not a literal

    def test_plain_text_is_the_reference(self):
        with open(os.path.join(self.dir, "a.log"), "w", encoding="utf-8") as f:
            f.write(self.secret() + "\n")
        self.assertGreater(self.hits()[0], 0)

    def test_utf16_with_and_without_mark(self):
        for name, enc in (("bom.log", "utf-16"), ("le.log", "utf-16-le"), ("be.log", "utf-16-be")):
            for old in os.listdir(self.dir):
                os.remove(os.path.join(self.dir, old))
            with open(os.path.join(self.dir, name), "wb") as f:
                f.write(("first line\r\n" + self.secret() + "\r\n").encode(enc))
            errors, text = self.hits()
            self.assertGreater(errors, 0, name)
            self.assertIn(name, text)

    def test_wide_text_inside_a_binary(self):
        with open(os.path.join(self.dir, "blob.dat"), "wb") as f:
            f.write(bytes(range(256)) * 4 + self.secret().encode("utf-16-le") + bytes(range(255, 0, -1)))
        self.assertGreater(self.hits()[0], 0)

    def test_zip_member(self):
        with zipfile.ZipFile(os.path.join(self.dir, "model.3mf"), "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("Metadata/project_settings.config", ("x" * 2000 + "\n" + self.secret() + "\n") * 3)
        errors, text = self.hits()
        self.assertGreater(errors, 0)
        self.assertIn("model.3mf!Metadata/project_settings.config", text)

    def test_clean_files_stay_clean(self):
        with open(os.path.join(self.dir, "clean.log"), "wb") as f:
            f.write("nothing private here\r\n".encode("utf-16"))
        with zipfile.ZipFile(os.path.join(self.dir, "clean.3mf"), "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("3D/model.model", "<model/>")
        self.assertEqual(self.hits()[0], 0)


class MergeGuardTest(unittest.TestCase):
    """firmware/tools/merge_image.py refuses transmit images by name and by the identity marker inside the image."""

    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="merge_image_")
        spec = importlib.util.spec_from_file_location(
            "merge_image", os.path.join(os.path.dirname(HERE), "firmware", "tools", "merge_image.py"))
        self.mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.mod)
        with open(os.path.join(os.path.dirname(HERE), "firmware", "include", "project_identity.h"), encoding="utf-8") as f:
            self.magic = b"\x7f" + f.read().split("#define PROJECT_FWID_MAGIC", 1)[1].split('"')[1].encode() + b"\x7f\x00"

    def tearDown(self):
        shutil.rmtree(self.dir)

    def image(self, can_tx, copies=1):
        marker = self.magic + b"P" * 16 + b"V" * 16 + b"B" * 24 + bytes([1, 1, can_tx, 0])
        path = os.path.join(self.dir, "firmware.bin")
        with open(path, "wb") as f:
            f.write(b"\xe9" * 500 + marker * copies + b"\x00" * 500)
        return path

    def test_names(self):
        for env in ("decoder_tx_wifi", "decoder_tx_wifi_v2", "decoder_tx1a9_wifi_v2", "decoder_tx1a9r_wifi_v2", "my_TX"):
            with self.assertRaises(SystemExit) as stop:
                old, sys.argv = sys.argv, ["merge_image.py", "no-such-file.json", env, "out.bin"]
                try:
                    self.mod.main()
                finally:
                    sys.argv = old
            self.assertIn("never contain CAN transmit", str(stop.exception.code), env)

    def test_content(self):
        self.mod.refuse_transmit("free_name", self.image(0))            # a listen-only image passes
        for path in (self.image(1), ):
            with self.assertRaises(SystemExit) as stop:
                self.mod.refuse_transmit("free_name", path)
            self.assertIn("can transmit on CAN", str(stop.exception.code))
        for copies in (0, 2):
            with self.assertRaises(SystemExit):
                self.mod.refuse_transmit("free_name", self.image(0, copies))


class ExcludedTest(unittest.TestCase):
    def test_letter_case(self):
        top = tempfile.mkdtemp(prefix="check_excluded_")
        try:
            for name in ("stan.md", "Stan.MD", "notes.txt"):
                with open(os.path.join(top, name), "w") as f:
                    f.write("x")
            found = [rel.lower() for rel, _ in excluded.check(top)]
            if os.path.exists(os.path.join(top, "Stan.MD")) and len(os.listdir(top)) == 3:
                self.assertEqual(sorted(found), ["stan.md", "stan.md"])
            else:                                   # a file system that ignores case keeps one of the two names
                self.assertEqual(found, ["stan.md"])
        finally:
            shutil.rmtree(top)


if __name__ == "__main__":
    unittest.main(verbosity=1)
