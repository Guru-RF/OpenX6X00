#!/usr/bin/env python3
"""What x6100-update's "check" says while the latest release has no bundle for this radio yet
(rootfs/usr/sbin/x6100-update): the updater's own code, its files in a folder of its own under build/tmp, GitHub
stood in for. See the Makefile:

    make          (python3 -I -B check_test.py [-v])

A release is published before the Build image run attaches its files, two hours or so later (#760). Meanwhile the
latest release is newer than the radio but has nothing to install: "newer" stays false (there is nothing to
install) and "building" is true, so the radio and the web page say the update is still being built instead of
"Up to date". With its bundle it is newer as before; the same version without files is up to date; a bundle for the
other radio only is still pending for this one.
"""
import io
import json
import os
import runpy
import tempfile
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
        self.tag, self.models = "v0.3.19", ()
        self.up.update(VERSION_FILE=self.version, IMAGE_STAMP=os.path.join(d, "stamp"),
                       IMAGE_REQUIRED=os.path.join(d, "image-required"), MULTIBOOT=os.path.join(d, "multiboot"),
                       CMDLINE=os.path.join(d, "cmdline"), radio_model=lambda: "x6100", http=self.github)

    def tearDown(self):
        self.dir.cleanup()

    def github(self, url, timeout=None):
        """The latest release, self.tag, with the bundles of self.models"""
        if url == self.up["API"]:
            assets = [{"name": f"OpenX6X00-{m}-{self.tag}-update.tar.gz", "browser_download_url": f"https://x.invalid/{m}"}
                      for m in self.models]
            return Response(json.dumps({"tag_name": self.tag, "assets": assets, "body": "notes"}).encode())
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


if __name__ == "__main__":
    unittest.main()
