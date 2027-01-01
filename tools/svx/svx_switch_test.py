#!/usr/bin/env python3
"""The SVXConnect app's profiles (#773): several reflectors set up side by side, and one chosen after the other as
APP > SVXConnect > Profile does. What the app would start is what src/svx_profiles.c says (svx_profiles_dump); the
helper runs on it as in svx_helper_test.py, the reflectors are stand-ins of protocol 2 (reflector_v2.py) on 127.0.0.1
and 127.0.0.2, each with its own callsign and a made-up key. The files are as the web page writes them, and in one
test it is the web server's own code that does.

  - over to the other reflector and back: each gets its own callsign and an answer made with its own key, and nothing
    made with the other's; the key of the one left is in nothing of the next helper, its memory included;
  - a profile whose settings name another one's key file: that key is not used, there is no connection;
  - a profile that is gone is not replaced by another one;
  - the helper speaks the protocol the app shows, also when the file has changed in between;
  - the list: names, a missing one, accents, files that are no profile;
  - from the web page's Save to the login, for two reflectors, then one moved to the other one's host and one removed.

    SVX_BIN=<a native svxconnect> BOTTLE=<a folder with bottle.py> python3 -I -B svx_switch_test.py

Without SVX_BIN it is build.sh's native build; without bottle the web page's test is skipped.
"""
import io
import json
import os
import re
import subprocess
import sys
import types
import unittest
from wsgiref.util import setup_testing_defaults

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import svx_helper_test as base                                                       # noqa: E402
from reflector_v2 import ANSWER, Reflector, digest                                   # noqa: E402

DUMP = os.path.join(base.HERE, "svx_profiles_dump")
KEYS = {1: "made up, one: teapot-1138", 2: "made up, two: saucer-9042"}
CALLS = {1: "N0ONE", 2: "N0TWO"}
HOSTS = {1: "127.0.0.1", 2: "127.0.0.2"}


def in_memory(pid, *texts):
    """Which of texts are in the memory a program can write to"""
    found = set()
    with open(f"/proc/{pid}/maps") as maps, open(f"/proc/{pid}/mem", "rb", 0) as mem:
        for line in maps:
            m = re.match(r"([0-9a-f]+)-([0-9a-f]+) (\S+)", line)
            if not m or not m.group(3).startswith("rw") or "[v" in line:
                continue
            start, end = int(m.group(1), 16), int(m.group(2), 16)
            try:
                mem.seek(start)
                data = mem.read(end - start)
            except OSError:
                continue
            found |= {t for t in texts if t.encode() in data}
    return found


def web_server():
    """The web server's own (apps, settings); None without bottle"""
    sys.path[:0] = [p for p in (os.environ.get("BOTTLE"),) if p] + [os.path.join(base.HERE, "../../webserver/src")]
    try:
        import cgi  # noqa: F401
    except ImportError:         # gone in Python 3.13; bottle 0.12, the radio's, imports it, for forms only
        sys.modules["cgi"] = types.ModuleType("cgi")
        sys.modules["cgi"].FieldStorage = None
    try:
        import bottle  # noqa: F401
    except ImportError:
        return None
    from x6100_webserver import apps, settings
    return apps, settings


class Switch(base.Session):
    def setUp(self):
        super().setUp()
        self.dir = os.path.join(self.run_dir, "svxconnect")
        self.pids = []
        os.makedirs(self.dir)

    def reflectors(self):
        """One each for profile 1 and 2, set up as the web page does it"""
        out = {}
        for n in (1, 2):
            r = out[n] = Reflector({CALLS[n]: KEYS[n]}, host=HOSTS[n])
            self.addCleanup(r.close)
            self.profile(n, r.port)
            self.key(n)
        return out

    def file(self, n):
        return os.path.join(self.dir, "svxconnect.conf" if n == 1 else f"svxconnect-{n}.conf")

    def key_file(self, n):
        return os.path.join(self.dir, "pki", "auth-key") if n == 1 else os.path.join(self.dir, "pki", str(n), "auth-key")

    def profile(self, n, port=5300, **extra):
        c = {"name": f"Reflector {n}", "callsign": CALLS.get(n, "N0ALL"), "reflector": HOSTS.get(n, "127.0.0.1"),
             "port": port, "protocol": 2, "auth_key_file": self.key_file(n), "pki_dir": os.path.dirname(self.key_file(n)),
             "switchable": "8", "monitored": "8", "default_tg": 8, "ctl_fifo": "", "status_file": "", "log_file": "",
             "lock_file": os.path.join(self.run_dir, "lock"), "log_level": "info"}
        c.update(extra)
        with open(self.file(n), "w") as f:
            f.write("".join(f"{k} = {v}\n" for k, v in c.items() if v is not None))

    def key(self, n):
        os.makedirs(os.path.dirname(self.key_file(n)), exist_ok=True)
        with os.fdopen(os.open(self.key_file(n), os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
            f.write(f"{HOSTS[n]}\n{KEYS[n]}\n")

    def command(self, n):
        """What the app starts on profile n, None when it has nothing to start"""
        r = subprocess.run([DUMP, self.dir, str(n), base.BIN], capture_output=True, text=True)
        self.assertIn(r.returncode, (0, 1), r.stderr)
        return r.stdout.splitlines() if r.returncode == 0 else None

    def use(self, n, until=None):
        """Profile n, the helper of the one before ended first (voice_net.c): until it is connected"""
        self.start_argv(self.command(n))
        self.pids.append(self.p.pid)
        self.assertTrue(self.pump(10, until or (lambda: self.state.get("conn") == "2" and self.state.get("host"))),
                        self.said())

    def said(self):
        with open(self.err) as f:
            return f"{self.state}\n{f.read()}"

    def outside(self):
        """What others can see of the helper that runs, and all that any has said and logged"""
        seen = "\n".join(self.lines).encode() + self.said().encode()
        for name in ("cmdline", "environ"):
            with open(f"/proc/{self.p.pid}/{name}", "rb") as f:
                seen += f.read()
        return seen

    def test_over_and_back(self):
        r = self.reflectors()
        for n, left in ((1, 2), (2, 1), (1, 2)):
            self.use(n)
            self.assertEqual((self.state["host"], self.state["tg"]), (HOSTS[n], "8"))
            self.assertEqual(r[n].logins[-1][0::3], (CALLS[n], True))
            r[n].over()                                 # it plays: this is the reflector we are on
            self.assertTrue(self.pump(3, lambda: self.audio_in > 50), self.said())
            self.audio_in = 0
            for k in KEYS.values():
                self.assertNotIn(k.encode(), self.outside())
            # its own key is where it is looked for, the other one's is not there
            self.assertEqual(in_memory(self.p.pid, KEYS[n], KEYS[left]), {KEYS[n]})
        self.assertEqual(len(set(self.pids)), 3)
        self.assertEqual([len(r[n].logins) for n in (1, 2)], [2, 1])
        for n, other in ((1, 2), (2, 1)):
            for call, challenge, answer, ok in r[n].logins:
                self.assertEqual((call, answer, ok), (CALLS[n], digest(KEYS[n], challenge), True))
                self.assertNotIn(digest(KEYS[other], challenge), r[n].raw)
            self.assertEqual(len(r[n].messages(ANSWER)), len(r[n].logins))
            for never in (KEYS[1], KEYS[2], CALLS[other]):
                self.assertNotIn(never.encode(), r[n].raw)
            self.assertEqual(r[n].bad, [])

    def test_the_one_left_is_gone(self):
        """The connection to the first reflector has ended before the second one is asked for"""
        r = self.reflectors()
        self.use(1)
        first = self.p
        self.use(2)
        self.assertEqual(first.poll(), 0)
        n = len(r[1].raw)
        r[2].over()
        self.pump(1)
        self.assertEqual(len(r[1].raw), n)

    def test_another_ones_key_file(self):
        """Profile 2's settings name profile 1's key file, as after a mix-up of files: that key stays where it is"""
        r = self.reflectors()
        self.profile(2, r[2].port, auth_key_file=self.key_file(1))
        self.start_argv(self.command(2))
        self.pump(5, lambda: self.p.poll() is not None and bool(self.events))
        self.assertEqual(self.events, [("error", "the auth key is another reflector's: set the one for 127.0.0.2")])
        self.assertEqual((r[1].connections, r[2].connections, r[2].raw), (0, 0, b""))

    def test_without_its_key(self):
        """A profile whose key was never set, or is gone: said, and the other one's is not tried"""
        r = self.reflectors()
        os.remove(self.key_file(2))
        self.start_argv(self.command(2))
        self.pump(5, lambda: self.p.poll() is not None and bool(self.events))
        self.assertEqual(self.events, [("error", "no auth key yet")])
        self.assertEqual((r[1].connections, r[2].connections), (0, 0))

    def test_a_profile_that_is_gone(self):
        self.reflectors()
        for n in (3, 0, 9, -1):
            self.assertIsNone(self.command(n))
        os.remove(self.file(1))
        self.assertIsNone(self.command(1))
        self.assertIsNotNone(self.command(2))

    def test_the_protocol_the_app_shows(self):
        """The file says 2 by the time the helper reads it, the app took it for 3 (SVX to RF allowed): it stays 3"""
        r = self.reflectors()
        self.profile(1, r[1].port, protocol=3)
        cmd = self.command(1)
        self.assertEqual(cmd, [base.BIN, "--stdio", "-c", self.file(1), "--set", "protocol=3"])
        self.profile(1, r[1].port, protocol=2)
        self.start_argv(cmd)
        self.pump(5, lambda: self.p.poll() is not None and bool(self.events))
        self.assertEqual(self.events, [("error", "not enrolled: no certificate yet")])
        self.assertEqual(r[1].connections, 0)
        self.assertEqual(self.command(1)[-1], "protocol=2")

    def test_the_list(self):
        long = "ж" * 60                                 # 120 bytes, more than the app keeps
        self.profile(1, name=None, protocol=None)       # as written before there were profiles
        self.profile(2, name="FM Poland")
        self.profile(4, name="", reflector="refl.example.org", protocol="2.0")
        self.profile(5, name="Łódź, Gdańsk, Kraków, Žďár", protocol=3)     # not all of it in the radio's fonts
        self.profile(8, name=long, protocol=3)
        self.profile(9, name="one too many")
        for name in ("svxconnect-1.conf", "svxconnect-02.conf", "svxconnect-3.conf.tmp", "notes.txt"):
            with open(os.path.join(self.dir, name), "w") as f:
                f.write("name = none of these\n")
        r = subprocess.run([DUMP, self.dir], capture_output=True, text=True, check=True)
        self.assertEqual(r.stdout.splitlines(),
                         ["1|127.0.0.1|127.0.0.1|N0ONE|V3", "2|FM Poland|127.0.0.2|N0TWO|V2",
                          "4|refl.example.org|refl.example.org|N0ALL|V3",
                          "5|Lódz, Gdansk, Kraków, Zdár|127.0.0.1|N0ALL|V3", f"8|{'ж' * 49}|127.0.0.1|N0ALL|V3"])

    def test_the_letters(self):
        import unicodedata
        special = {"Đ": "D", "đ": "d", "Ħ": "H", "ħ": "h", "ı": "i", "Ĳ": "I", "ĳ": "i", "ĸ": "k", "Ŀ": "L", "ŀ": "l",
                   "Ł": "L", "ł": "l", "ŉ": "n", "Ŋ": "N", "ŋ": "n", "Œ": "O", "œ": "o", "Ŧ": "T", "ŧ": "t", "ſ": "s"}
        letters = [chr(c) for c in range(0x100, 0x180)]
        want    = "".join(special.get(c) or unicodedata.normalize("NFD", c)[0] for c in letters)
        got     = ""
        for k in range(0, len(letters), 32):
            self.profile(1, name="x" + "".join(letters[k:k + 32]) + "é")
            r = subprocess.run([DUMP, self.dir], capture_output=True, text=True, check=True)
            name = r.stdout.split("|")[1]
            self.assertEqual((name[0], name[-1]), ("x", "é"))
            got += name[1:-1]
        self.assertEqual(got, want)

    def web(self, body):
        """The web page's Save: its answer. The lock file is the radio's own path, here the test's"""
        data = json.dumps(body).encode()
        env = {"REQUEST_METHOD": "POST", "PATH_INFO": "/api/svxconnect", "HTTP_HOST": "192.168.1.10",
               "CONTENT_TYPE": "application/json", "CONTENT_LENGTH": str(len(data)), "wsgi.input": io.BytesIO(data)}
        setup_testing_defaults(env)
        status = []
        out = b"".join(self.apps.app(env, lambda st, headers, exc=None: status.append(st)))
        self.assertEqual(status[0][:3], "200", out)
        for n in (1, 2):
            if os.path.exists(self.file(n)):
                with open(self.file(n)) as f:
                    text = f.read()
                with open(self.file(n), "w") as f:
                    f.write(text.replace("/tmp/svxconnect.lock", os.path.join(self.run_dir, "lock")))
        return json.loads(out)

    def test_set_up_on_the_web_page(self):
        server = web_server()
        if not server:
            self.skipTest("no bottle: BOTTLE=<a folder with bottle.py>")
        self.apps, settings = server
        for name, val in list(vars(settings).items()):      # every path of the radio's, into the test's folder
            if name.isupper() and isinstance(val, str) and val.startswith("/") and name not in ("PACKAGE_DIR", "STATIC_PATH"):
                setattr(settings, name, self.run_dir + val)
        settings.SVX_DIR, settings.SVX_CMD = self.dir, base.BIN
        r = {}
        for n in (1, 2):
            r[n] = Reflector({CALLS[n]: KEYS[n]}, host=HOSTS[n])
            self.addCleanup(r[n].close)
            d = self.web({"profile": 1 if n == 1 else 0, "name": f"Number {n}", "protocol": 2, "reflector": HOSTS[n],
                          "port": r[n].port, "callsign": CALLS[n], "switchable": "8", "monitored": "8+",
                          "auth_key": KEYS[n]})
            self.assertEqual((d["profile"], d["auth_key"]), (n, True))
        listed = subprocess.run([DUMP, self.dir], capture_output=True, text=True, check=True).stdout
        self.assertEqual(listed, "1|Number 1|127.0.0.1|N0ONE|V2\n2|Number 2|127.0.0.2|N0TWO|V2\n")
        for n in (1, 2, 1):
            self.use(n)
        self.assertEqual([[(call, ok) for call, _, _, ok in r[n].logins] for n in (1, 2)],
                         [[("N0ONE", True)] * 2, [("N0TWO", True)]])

        # Number 1 moved to the other one's host, its key not typed again: nothing of it goes there
        d = self.web({"profile": 1, "reflector": HOSTS[2], "port": r[2].port})
        self.assertFalse(d["auth_key"])
        n = len(r[2].raw)
        self.start_argv(self.command(1))
        self.pump(5, lambda: self.p.poll() is not None and bool(self.events))
        self.assertEqual((self.events, len(r[2].raw), r[2].connections), ([("error", "no auth key yet")], n, 1))
        self.web({"profile": 1, "remove": True})
        self.assertIsNone(self.command(1))
        self.use(2)
        self.assertEqual([ok for *_, ok in r[2].logins], [True, True])
        for k in KEYS.values():
            self.assertNotIn(k.encode(), r[1].raw + r[2].raw)


if __name__ == "__main__":
    unittest.main()
