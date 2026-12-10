"""Radio producer crash and provider isolation checks, with the production C log writer.
SPDX-License-Identifier: LGPL-2.1-or-later
"""
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "src"


class Producer(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.driver = Path(temp.name) / "writer"
        subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
                        str(HERE / "wrl_note_tool.c"), str(SRC / "field/flog.c"), "-o", str(cls.driver),
                        "-Wl,--wrap=fopen", "-Wl,--wrap=write", "-lm"], check=True)

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.field = Path(temp.name)
        self.log = self.field / "logs/20260805.adi"

    def write(self, failure="ok"):
        return subprocess.run([self.driver, failure], cwd=self.field).returncode

    def enable(self, provider):
        (self.field / (provider + "_auto.conf")).write_text(f"enabled=1\ngen={provider}Generation\n")

    def notes(self, provider):
        lines = (self.field / (provider + ".outbox")).read_bytes().splitlines()
        return [json.loads(line) for line in lines if line]

    def test_one_log_separate_destinations(self):
        self.assertEqual(self.write(), 0)
        self.assertFalse(any(self.field.glob("*.outbox")))
        first = self.log.read_bytes().splitlines()[-1]
        self.enable("wrl")
        self.assertEqual(self.write(), 0)
        note, receipt = self.notes("wrl")
        self.assertEqual(note["v"], 1)
        self.assertEqual(note["gen"], "wrlGeneration")
        self.assertEqual(note["log"], self.log.name)
        self.assertRegex(note["id"], r"^[a-f0-9]{32}$")
        self.assertEqual(note["adif"].encode(), first)
        self.assertEqual(receipt, {"commit": note["id"]})
        self.assertFalse((self.field / "qrz.outbox").exists())
        self.enable("qrz")
        self.assertEqual(self.write(), 0)
        wrl, receipt = self.notes("wrl")[-2:]
        qrz, = self.notes("qrz")
        self.assertEqual(qrz["gen"], "qrzGeneration")
        self.assertEqual(qrz["adif"], wrl["adif"])
        self.assertNotEqual(wrl["id"], qrz["id"])
        self.assertNotEqual(wrl["id"], note["id"])
        self.assertEqual(receipt["commit"], wrl["id"])
        (self.field / "wrl_auto.conf").write_text("enabled=0\ngen=off\n")
        self.assertEqual(self.write(), 0)
        self.assertEqual(len(self.notes("wrl")), 4)
        self.assertEqual(len(self.notes("qrz")), 2)
        self.assertEqual(self.log.read_bytes().count(first), 4)
        self.assertFalse(any(self.field.glob("wavelog*")))

    def test_crash_before_log_with_identical_older_qso(self):
        self.assertEqual(self.write(), 0)
        old = self.log.read_bytes()
        self.enable("wrl")
        self.assertEqual(self.write("before-log"), 63)
        self.assertEqual(self.log.read_bytes(), old)
        note, = self.notes("wrl")
        self.assertIn(note["adif"].encode(), old)
        self.assertNotIn("commit", note)

    def test_crash_after_log_before_receipt(self):
        self.enable("wrl")
        self.assertEqual(self.write("before-receipt"), 64)
        note, = self.notes("wrl")
        self.assertIn(note["adif"].encode(), self.log.read_bytes())
        self.assertNotIn("commit", note)

    def test_outbox_failure_visible_and_local_qso_saved(self):
        self.enable("wrl")
        (self.field / "wrl.outbox").mkdir()  # a name the writer cannot append to
        self.assertEqual(self.write(), 65)
        self.assertIn(b"<CALL:6>T3STAA", self.log.read_bytes())

    def test_wrl_producer_scope(self):
        """Pin which producer carries WRL intent and where FT/JS8's independent SQLite save occurs."""
        gui = (SRC / "dialog_field.c").read_text()

        def body(signature):
            return gui.split(signature, 1)[1].split("\n}\n", 1)[0]

        day = body("static bool day_log_add(const field_qso_t *q, const char *me, bool udp) {")
        activation = body("static bool activation_log_add(const field_qso_t *q, bool udp) {")
        self.assertIn("qso_file_add(path, q, &sta)", day)
        self.assertIn("qso_file_add(st.log, q, &sta)", activation)
        self.assertEqual(gui.count("qso_file_add("), 3)  # declaration, day and activation
        self.assertEqual(gui.count("field_log_add_wrl("), 1)
        digital = body("void dialog_field_day_log(const qso_log_record_t *r) {")
        self.assertIn("activation_log_add(&q, udp)", digital)
        self.assertIn("day_log_add(&q, r->local_call, udp)", digital)
        self.assertIn("return activation_log_add(&q, true)", gui)  # Field Ops manual entry
        self.assertIn("dialog_field_qso_log_ref(", (SRC / "cw_field.c").read_text())
        self.assertIn("dialog_field_qso_log(a->text)", (SRC / "remote_server.c").read_text())
        ft = (SRC / "ft8_window.c").read_text()
        self.assertLess(ft.index("qso_log_record_save(rec)"), ft.index("gui_post(save_qso_apply,"))
        self.assertIn("dialog_field_day_log(&j->rec)", ft)
        js = (SRC / "js8_window.c").read_text()
        self.assertLess(js.index("qso_log_record_save(rec)"), js.index("dialog_field_day_log(&rec)"))
        for file in ("qso_log.c", "adif.c"):
            source = (SRC / file).read_text()
            for writer in ("field_log_add_wrl(", "qso_file_add(", "wrl.outbox"):
                self.assertNotIn(writer, source)
        self.assertIn('qso_log_import_adif(BOARD_DATA "/incoming_log.adi")', (SRC / "gui_main.c").read_text())


if __name__ == "__main__":
    unittest.main()
