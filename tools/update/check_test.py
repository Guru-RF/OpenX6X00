#!/usr/bin/env python3
"""What x6100-update's "check" says while the latest release has no bundle for this radio yet
(rootfs/usr/sbin/x6100-update): the updater's own code, its files in a folder of its own under build/tmp, GitHub
stood in for. See the Makefile:

    make          (python3 -I -B check_test.py [-v])

A release is published before its files are attached, by hand and with no fixed delay (#760). Meanwhile the latest
release is newer than the radio but has nothing to install: "newer" stays false and "building" is true, so the radio
and the web page say its update is not there yet instead of "Up to date". With its bundle it is newer as before; the
same version without files is up to date; a bundle for the other radio only, or one still uploading, is not there yet
either. Past BUILDING_HOURS since it was published, a release still without this radio's bundle is "missing": it has
no update for this radio (an X6100-only release seen from an X6200). A dev build's version (0.3.16-12-g076be5a)
compares by its release numbers. "upgrade" refuses both cases rather than answering "ok up to date", which the radio
and the web page take for an install done.
"""
import io
import json
import os
import runpy
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
UPDATER = os.path.join(HERE, "..", "..", "rootfs", "usr", "sbin", "x6100-update")


class Response(io.BytesIO):
    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()


class Check(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        d = self.dir.name
        self.up = runpy.run_path(UPDATER)["image_state"].__globals__
        self.version = os.path.join(d, "app-version")
        with open(self.version, "w") as f:
            f.write("0.3.16\n")
        self.tag, self.models, self.state = "v0.3.19", (), "uploaded"
        self.published = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - 600))   # 10 min ago
        self.up.update(VERSION_FILE=self.version, IMAGE_STAMP=os.path.join(d, "stamp"),
                       IMAGE_REQUIRED=os.path.join(d, "image-required"), MULTIBOOT=os.path.join(d, "multiboot"),
                       CMDLINE=os.path.join(d, "cmdline"), radio_model=lambda: "x6100", http=self.github)

    def tearDown(self):
        self.dir.cleanup()

    def github(self, url, timeout=None):
        """The latest release, self.tag, with the bundles of self.models"""
        if url == self.up["API"]:
            assets = [{"name": f"OpenX6X00-{m}-{self.tag}-update.tar.gz", "browser_download_url": f"https://x.invalid/{m}",
                       "state": self.state} for m in self.models]
            rel = {"tag_name": self.tag, "assets": assets, "body": "notes"}
            if self.published:
                rel["published_at"] = self.published
            return Response(json.dumps(rel).encode())
        raise OSError(f"no such page here: {url}")

    def test_newer_without_files_is_building(self):
        out = self.up["cmd_check"]([])
        self.assertEqual((out["latest"], out["newer"], out["building"]), ("0.3.19", False, True))
        self.assertIsNone(out["url"])
        # the GUI reads the line as the updater prints it (src/settings_window.cpp, upd_check_done)
        self.assertIn('"building": true', json.dumps(out))

    def test_newer_with_bundle(self):
        self.models = ("x6100", "x6200")
        out = self.up["cmd_check"]([])
        self.assertEqual((out["newer"], out["building"]), (True, False))
        self.assertEqual(out["url"], "https://x.invalid/x6100")

    def test_same_version_without_files_is_up_to_date(self):
        self.tag = "v0.3.16"
        out = self.up["cmd_check"]([])
        self.assertEqual((out["newer"], out["building"]), (False, False))

    def test_other_radio_bundle_only_is_building(self):
        self.models = ("x6200",)
        out = self.up["cmd_check"]([])
        self.assertEqual((out["newer"], out["building"]), (False, True))

    def test_not_building_past_the_hours_is_missing(self):
        self.models = ("x6200",)
        hours = self.up["BUILDING_HOURS"]
        self.published = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - (hours + 1) * 3600))
        out = self.up["cmd_check"]([])
        self.assertEqual((out["newer"], out["building"], out["missing"]), (False, False, True))
        self.assertIn('"missing": true', json.dumps(out))

    def test_within_the_hours_is_not_missing(self):
        out = self.up["cmd_check"]([])
        self.assertEqual((out["building"], out["missing"]), (True, False))

    def test_publish_time_unknown_is_building(self):
        self.published = None
        out = self.up["cmd_check"]([])
        self.assertEqual((out["building"], out["missing"]), (True, False))

    def test_bundle_still_uploading_is_building(self):
        self.models, self.state = ("x6100",), "open"
        out = self.up["cmd_check"]([])
        self.assertEqual((out["newer"], out["building"]), (False, True))
        self.assertIsNone(out["url"])

    def test_dev_build_compares_by_release(self):
        self.models = ("x6100",)
        with open(self.version, "w") as f:
            f.write("0.3.16-12-g076be5a\n")
        self.assertTrue(self.up["cmd_check"]([])["newer"])
        with open(self.version, "w") as f:
            f.write("0.3.19-3-gabcdef0\n")
        self.assertFalse(self.up["cmd_check"]([])["newer"])

    def test_upgrade_refuses_while_building(self):
        with self.assertRaises(self.up["Fail"]) as e:
            self.up["cmd_upgrade"]([])
        self.assertIn("0.3.19", str(e.exception))

    def test_upgrade_refuses_when_missing(self):
        self.published = "2026-01-01T00:00:00Z"
        with self.assertRaises(self.up["Fail"]) as e:
            self.up["cmd_upgrade"]([])
        self.assertIn("no update for this radio", str(e.exception))

    def test_upgrade_up_to_date(self):
        self.tag, self.models = "v0.3.16", ("x6100",)
        self.assertEqual(self.up["cmd_upgrade"]([]), "ok up to date")


if __name__ == "__main__":
    unittest.main()
