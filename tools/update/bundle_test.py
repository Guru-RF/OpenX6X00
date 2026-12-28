#!/usr/bin/env python3
"""What an update bundle carries for each radio (mkbundle.py), and what the radio's updater (rootfs/usr/sbin/x6100-update)
does with it: a synthetic buildroot target and GUI install manifest under build/tmp, both models' bundles made from
them by mkbundle.py itself (unsigned, no key), staged by the updater's own stage(), put in place and taken back. See the
Makefile:

    make          (python3 -I -B bundle_test.py [-v])

1. Each model's bundle has the GUI's files, the web server and libft8, its own model, and none of PulseAudio's modules:
   a module is built against its card image's libpulsecore, whose ABI is private, so the hands-free fix of #506
   (buildroot/pulseaudio) comes with a card image only. Each file in the tar matches the manifest's checksum.
2. A GUI install manifest that lists a PulseAudio module is refused: no bundle is written.
3. The radio takes its own model's bundle and refuses the other's.
4. An update over an older card: the GUI and libft8 replaced, the card image's libbluez5-util.so untouched (bytes,
   mode), out of the journal and of the kept previous files; the rollback puts the GUI and libft8 back, removes what
   the update brought new, and leaves the module as the card image has it.
The updater writes absolute paths: here the staged files are moved under a folder of the test's own, each path with it
as its prefix, before they are put in place. Nothing is written outside build/tmp.
"""
import hashlib
import json
import os
import runpy
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
MKBUNDLE = os.path.join(HERE, "mkbundle.py")
UPDATER = os.path.join(HERE, "..", "..", "rootfs", "usr", "sbin", "x6100-update")
MODULE = "/usr/lib/pulseaudio/modules/libbluez5-util.so"

# The synthetic target: path, bytes, mode. The module is what buildroot installs in target/ with the 0100 patch
TARGET = [
    ("/usr/sbin/x6100_gui", b"GUI new\n", 0o755),
    ("/usr/share/x6100/image-required", b"x6100 4 synthetic\nx6200 4 synthetic\n", 0o644),
    ("/usr/include/x6100/x.h", b"/* skipped */\n", 0o644),
    ("/usr/bin/x6100_webserver", b"#!/bin/sh\n", 0o755),
    ("/usr/lib/python3.11/site-packages/x6100_webserver/__init__.py", b"", 0o644),
    ("/usr/lib/libft8.so", b"ft8 new\n", 0o755),
    ("/usr/sbin/dnsmasq", b"DHCP helper\n", 0o755),
    (MODULE, b"module of the new image\n", 0o755),
]
GUI_MANIFEST = ["//usr/sbin/x6100_gui", "/usr/share/x6100/image-required", "/usr/include/x6100/x.h"]
EXPECTED = {"/usr/sbin/x6100_gui", "/usr/share/x6100/image-required", "/usr/bin/x6100_webserver",
            "/usr/lib/python3.11/site-packages/x6100_webserver/__init__.py", "/usr/lib/libft8.so", "/usr/sbin/dnsmasq"}


def sha(data):
    return hashlib.sha256(data).hexdigest()


class Base(unittest.TestCase):
    """The synthetic target, and mkbundle.py run on it"""

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="bundle-", dir=os.environ.get("TMPDIR"))
        self.target = os.path.join(self.tmp, "target")
        for p, data, mode in TARGET:
            f = os.path.join(self.target, p.lstrip("/"))
            os.makedirs(os.path.dirname(f), exist_ok=True)
            with open(f, "wb") as fh:
                fh.write(data)
            os.chmod(f, mode)

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def make(self, model, extra=()):
        man = os.path.join(self.tmp, "install_manifest.txt")
        with open(man, "w") as f:
            f.write("\n".join(GUI_MANIFEST + list(extra)) + "\n")
        out = os.path.join(self.tmp, "OpenX6X00-%s-v9.9.9-update.tar.gz" % model)
        r = subprocess.run([sys.executable, "-I", "-B", MKBUNDLE, "--target", self.target, "--manifest", man,
                            "--version", "9.9.9", "--model", model, "--out", out], capture_output=True, text=True)
        return r, out

    def read(self, out):
        with tarfile.open(out, "r:gz") as tar:
            m = json.loads(tar.extractfile("manifest.json").read())
            names = set(tar.getnames())
            data = {n: tar.extractfile(n).read() for n in names if n.startswith("files/")}
        return m, names, data


class Bundle(Base):
    def test_payload_each_model(self):
        for model in ("x6100", "x6200"):
            with self.subTest(model=model):
                r, out = self.make(model)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertIn("UNSIGNED", r.stdout)
                m, names, data = self.read(out)
                self.assertEqual(m["model"], model)
                self.assertEqual(m["version"], "9.9.9")
                paths = {e["path"] for e in m["files"]}
                self.assertEqual(paths, EXPECTED)
                self.assertNotIn(MODULE, paths)
                self.assertFalse([n for n in names if "pulseaudio" in n], names)
                self.assertNotIn("manifest.sig", names)
                for e in m["files"]:
                    body = data["files" + e["path"]]
                    self.assertEqual(sha(body), e["sha256"], e["path"])
                    self.assertEqual(len(body), e["size"], e["path"])

    def test_module_in_manifest_refused(self):
        for model in ("x6100", "x6200"):
            with self.subTest(model=model):
                r, out = self.make(model, extra=[MODULE])
                self.assertNotEqual(r.returncode, 0)
                self.assertIn("only a card image carries: " + MODULE, r.stderr)
                self.assertFalse(os.path.exists(out))


class Updater:
    """The updater's functions on a folder of its own, as rollback_test.py has them, the radio's model given"""

    def __init__(self, root, model):
        self.up = runpy.run_path(UPDATER)["apply"].__globals__
        state, work = os.path.join(root, "state"), os.path.join(root, "work")
        os.makedirs(state)
        os.makedirs(work)
        self.restarts = 0

        def restart():
            self.restarts += 1
        self.up.update(WORK=work, STATE=state, PREV=os.path.join(state, "prev"), JOURNAL=os.path.join(state, "journal.json"),
                       PENDING=os.path.join(state, "pending.json"), LAST=os.path.join(state, "last.json"),
                       LOCK=os.path.join(state, "lock"), PROGRESS=os.path.join(work, ".progress"),
                       ALLOW_UNSIGNED=os.path.join(work, "allow-unsigned"), VERSION_FILE=os.path.join(root, "app-version"),
                       restart_apps=restart, radio_model=lambda: model,
                       TAILSCALE=os.path.join(root, "no-tailscale"), TAILSCALE_STATE=os.path.join(root, "no-state"))
        open(self.up["ALLOW_UNSIGNED"], "w").close()      # an unsigned bundle, as the bench takes one


class Install(Base):
    """Old card, new bundle, rollback: the card image's PulseAudio module stays the card's throughout"""

    def card(self, root):
        """The card before the update, under root: its GUI, libft8 and PulseAudio module, version 0.3.20"""
        old = {"/usr/sbin/x6100_gui": (b"GUI old\n", 0o755), "/usr/lib/libft8.so": (b"ft8 old\n", 0o755),
               MODULE: (b"module of the card image\n", 0o755)}
        for p, (data, mode) in old.items():
            f = root + p
            os.makedirs(os.path.dirname(f), exist_ok=True)
            with open(f, "wb") as fh:
                fh.write(data)
            os.chmod(f, mode)
        return old

    def look(self, f):
        with open(f, "rb") as fh:
            return fh.read(), stat.S_IMODE(os.stat(f).st_mode)

    def test_install_and_rollback_each_model(self):
        for model in ("x6100", "x6200"):
            with self.subTest(model=model):
                r, bundle = self.make(model)
                self.assertEqual(r.returncode, 0, r.stderr)
                base = os.path.join(self.tmp, model)
                root = os.path.join(base, "root")
                u = Updater(base, model)
                old = self.card(root)
                with open(u.up["VERSION_FILE"], "w") as f:
                    f.write("0.3.20\n")
                module_before = self.look(root + MODULE)

                m = u.up["stage"](bundle)
                self.assertEqual({e["path"] for e in m["files"]}, EXPECTED)
                # the staged files under root: the paths of the manifest with root as their prefix
                st = os.path.join(u.up["WORK"], "stage")
                for e in m["files"]:
                    src = os.path.join(st, e["path"].lstrip("/"))
                    dst = os.path.join(st, (root + e["path"]).lstrip("/"))
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    os.replace(src, dst)
                    e["path"] = root + e["path"]
                u.up["apply"](m)

                self.assertEqual(self.look(root + "/usr/sbin/x6100_gui"), (b"GUI new\n", 0o755))
                self.assertEqual(self.look(root + "/usr/lib/libft8.so"), (b"ft8 new\n", 0o755))
                self.assertEqual(self.look(root + MODULE), module_before)
                journal = u.up["load"](u.up["JOURNAL"])
                self.assertEqual(journal["state"], "applied")
                self.assertFalse([f for f in journal["files"] if "pulseaudio" in f["path"]])
                self.assertFalse(os.path.exists(os.path.join(u.up["PREV"], (root + MODULE).lstrip("/"))))
                with open(u.up["VERSION_FILE"]) as f:
                    self.assertEqual(f.read().strip(), "9.9.9")

                self.assertEqual(u.up["cmd_rollback"]([]), "ok back to 0.3.20")
                for p in ("/usr/sbin/x6100_gui", "/usr/lib/libft8.so"):
                    self.assertEqual(self.look(root + p), (old[p][0], old[p][1]), p)
                self.assertEqual(self.look(root + MODULE), module_before)
                for p in EXPECTED - set(old):
                    self.assertFalse(os.path.exists(root + p), p)      # new with the update: gone again
                self.assertEqual(u.restarts, 1)

    def test_other_models_bundle_refused(self):
        for model, other in (("x6100", "x6200"), ("x6200", "x6100")):
            with self.subTest(model=model):
                r, bundle = self.make(other)
                self.assertEqual(r.returncode, 0, r.stderr)
                u = Updater(os.path.join(self.tmp, "radio-" + model), model)
                with self.assertRaises(u.up["Fail"]) as c:
                    u.up["stage"](bundle)
                self.assertIn("the bundle is for the %s" % other.upper(), str(c.exception))


if __name__ == "__main__":
    unittest.main()
