#!/usr/bin/env python3
"""The Backup page's memory slots on a PC (#462): a backup downloaded and restored through bottle's WSGI app, with the
web server's own code. See the Makefile.

Older firmware kept the FT8 and FT4 dial frequencies in params.db's memory table too, with a text label
(src/params/migrations.c copies them to digital_modes and leaves them there). Those rows are no memory slots.

1. A backup of a radio that has them can be restored: the slots come back, the radio's other rows stay as they are.
2. A backup made before, with them in its memory_slots.json, can be restored as well.
3. A slot that is not right is refused still, and so is a file with no list of rows.
WEBSERVER=<a webserver/src> tests another web server (make v0315: v0.3.15's, which has to fail 1 and 2).
"""
import io
import json
import os
import shutil
import sqlite3
import sys
import tarfile
import tempfile
import types
import unittest
from wsgiref.util import setup_testing_defaults

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.join(HERE, "..", "..")
sys.path[:0] = [p for p in (os.environ.get("BOTTLE"),) if p] + \
    [os.environ.get("WEBSERVER") or os.path.join(TOP, "webserver", "src")]
sys.dont_write_bytecode = True
try:
    import cgi  # noqa: F401
except ImportError:     # gone in Python 3.13; bottle 0.12, the radio's, imports it, for forms only
    cgi = types.ModuleType("cgi")

    class FieldStorage:
        def __init__(self, **kw):
            raise NotImplementedError("no cgi module on this Python")
    cgi.FieldStorage = FieldStorage
    sys.modules["cgi"] = cgi
try:
    import bottle  # noqa: F401
except ImportError:
    sys.exit("bottle not found: give BOTTLE=<a folder with bottle.py>, to make or in the environment")
from x6100_webserver import apps, settings  # noqa: E402


def slot(id_, freq):
    return [[id_, "vfoa_freq", freq], [id_, "vfoa_mode", 1], [id_, "vfoa_agc", 2],
            [id_, "vfoa_pre", 0], [id_, "vfoa_att", 0]]


# What older firmware left there, 200 of each: more rows than a backup's list may have
OLD_ROWS = [r for id_ in list(range(100, 300)) for r in [[id_, "label", f"FT {id_}"]] + slot(id_, 7074000 + id_)]


class MemorySlots(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="x6100-backup-restore.")
        self.addCleanup(shutil.rmtree, self.root)
        for name, value in (("DB_PATH", "params.db"), ("BACKUP_WORK", "work"), ("BACKUP_SAFETY", "safety"),
                            ("CHANNELS_FILE", "channels.json")):
            self.addCleanup(setattr, settings, name, getattr(settings, name))
            setattr(settings, name, os.path.join(self.root, value))
        for name, fake in (("gui_stop_for_restore", lambda: None), ("gui_service", lambda action: 0),
                           ("read_callsign", lambda: "N0CALL")):    # no GUI here
            self.addCleanup(setattr, apps, name, getattr(apps, name))
            setattr(apps, name, fake)
        with sqlite3.connect(settings.DB_PATH) as con:      # the tables a radio has (sql/params.sql)
            con.execute("CREATE TABLE params (name TEXT PRIMARY KEY ON CONFLICT REPLACE, val INTEGER)")
            con.execute("CREATE TABLE memory (id INTEGER, name TEXT, val INTEGER, "
                        "UNIQUE (id, name) ON CONFLICT REPLACE)")
        con.close()

    def have(self, rows):
        with sqlite3.connect(settings.DB_PATH) as con:
            con.execute("DELETE FROM memory")
            con.executemany("INSERT INTO memory(id, name, val) VALUES(?, ?, ?)", rows)
        con.close()

    def rows(self):
        con = sqlite3.connect(settings.DB_PATH)
        try:
            return sorted(list(r) for r in con.execute("SELECT id, name, val FROM memory"))
        finally:
            con.close()

    def req(self, method, path, data=b"", ctype="application/octet-stream", query=""):
        env = {"REQUEST_METHOD": method, "PATH_INFO": path, "QUERY_STRING": query, "HTTP_HOST": "192.168.1.10",
               "CONTENT_TYPE": ctype, "CONTENT_LENGTH": str(len(data)), "wsgi.input": io.BytesIO(data)}
        setup_testing_defaults(env)
        got = {}

        def start(status, hdrs, exc=None):
            got["status"] = int(status.split()[0])

        return got, b"".join(apps.app(env, start))

    def download(self):
        got, out = self.req("GET", "/api/backup/download", query="parts=memories")
        self.assertEqual(got["status"], 200, out)
        return out

    def upload(self, archive):
        got, out = self.req("POST", "/api/backup/upload", archive)
        return got["status"], json.loads(out)

    def restore(self, archive):
        """Upload a backup and restore its memories, as the Backup page does"""
        status, up = self.upload(archive)
        self.assertEqual(status, 200, up)
        body = json.dumps({"parts": ["memories"], "token": up["token"]}).encode()
        got, out = self.req("POST", "/api/backup/restore", body, "application/json")
        self.assertEqual(got["status"], 200, out)
        r = json.loads(out)
        self.assertEqual((r["restored"], r["failed"]), (["memories"], {}))
        return up

    @staticmethod
    def backup(slots):
        """A backup file with this memory_slots.json"""
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode="w") as tf:
            for name, doc in (("manifest.json", {"version": 1, "date": "2026-12-07 18:54", "callsign": "N0CALL"}),
                              ("memory_slots.json", slots)):
                data = json.dumps(doc).encode()
                info = tarfile.TarInfo(name)
                info.size = len(data)
                tf.addfile(info, io.BytesIO(data))
        return buf.getvalue()

    def test_own_backup(self):
        self.have(slot(1, 14074000) + slot(9, 7030000) + OLD_ROWS)
        archive = self.download()
        self.have(slot(1, 3573000) + slot(2, 3650000) + OLD_ROWS)
        up = self.restore(archive)
        self.assertEqual(up["parts"]["memories"]["file"], "2 slots, 0 channels")
        self.assertEqual(self.rows(), sorted(slot(1, 14074000) + slot(9, 7030000) + OLD_ROWS))

    def test_backup_made_before(self):
        self.have(slot(2, 3650000))
        self.restore(self.backup({"rows": OLD_ROWS + slot(1, 14074000)}))
        self.assertEqual(self.rows(), sorted(slot(1, 14074000)))

    def test_not_right(self):
        for rows in ([[1, "vfoa_freq", "14074000"]], [[1, "vfoa_freq", None]], [[1, "vfoa_freq", True]], [[1, 2, 3]],
                     [[1, "vfoa_freq"]], [["1", "vfoa_freq", 14074000]], [1], {}, None):
            with self.subTest(rows=rows):
                status, r = self.upload(self.backup({"rows": rows}))
                self.assertEqual((status, r.get("msg")), (400, "memory_slots.json in the file is not valid"))


if __name__ == "__main__":
    unittest.main()
