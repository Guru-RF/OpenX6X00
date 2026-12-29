#!/usr/bin/env python3
"""A firmware update that pins a newer Tailscale (#416): the supervisor (rootfs/usr/sbin/x6100-tailscale, run()) with
the program of the version before on the card, against a web server on 127.0.0.1 that serves a small tarball made
like Tailscale's. tailscaled and its local API are stood in for: each start notes the program it was given, as the
SHA-256 of the file on the card tells. The supervisor's clock moves only when it naps, and a nap waits for the download
beside an earlier program to end, but in the cases where that download stalls. See the Makefile:

    make          (python3 -I -B upgrade_test.py [-v])

TS_SCRIPT=<file> and TS_UPDATER=<file> run the cases on another x6100-tailscale and x6100-update: on the ones before
#416, every case but 6 to 8 fails.

1. The version before's program on the card: started at once, the pinned one downloaded while it runs (the radio stays
   on the tailnet), then started in its place; the earlier one stopped as at every stop (the funnel out of tailscaled
   first); the status names the program that runs; tailscaled's state (the login) left as it was.
2. The download fails (the server answers 503): the earlier one runs on and the status says why; tried again
   UPDATE_RETRY s later, then the pinned one.
3. The download breaks off: the earlier one runs on; the next try asks for the rest only, then the pinned one starts.
4. The download does not match its checksum: the earlier one runs on, left as it was on the card, the part deleted;
   the next try starts again at 0.
5. tailscaled does not come out of the tarball as pinned: the earlier one runs on, left in place, nothing of the try
   left on the card.
6. The pinned version's program on the card: started, nothing downloaded.
7. A program not known (no pin of it): never started, downloaded over; while the download fails nothing runs.
8. Tailscale off: nothing started, nothing downloaded.
9. restart, after a firmware update: a supervisor of the version before (as its status says) is stopped with SIGTERM,
   the setting kept, and one that waits for its lock follows. The same binary needs a restart too if it was
   launched without the Wavelog proxy. Nothing when both match, or when off.
10. run wait follows a supervisor that still holds the lock, once it lets go; run alone leaves at once.
11. x6100-update confirm runs x6100-tailscale restart when it confirms a version, not when nothing is pending, and
    the confirm stands whatever the helper does.
12. Funnel turned off while that download stalls mid-way: taken off at the next poll, while the download still waits;
    once it goes on, the pinned one is put in place and started, Funnel still off.
13. Tailscale turned off while the download waits for the server's answer: stopped at the next poll, the funnel out
    first; the download, once answered, gives up: nothing of it on the card, nothing put in place.
14. The same at the shutdown (SIGTERM), the download stalled mid-way.
15. The pinned one does not start (no answer on its socket): the earlier one back from PREV and running, the pinned
    one kept as NEXT; the next start puts it in place again, nothing downloaded.
16. The pinned one stops at once: the same.
17. The pinned one is not connected within TRIAL s: the same.
18. The pinned one cannot be put in place (NEXT gone meanwhile): the earlier one back, tried again UPDATE_RETRY s
    later.
19. The pinned one, put in place, is not right on the card: never started, the earlier one back, downloaded again.
20. A change cut short by a power cut (no tailscaled, PREV and NEXT there): the earlier one back, NEXT put in place
    UPDATE_RETRY s later, nothing downloaded.
21. A first start cut short (the pinned one and PREV there): the pinned one starts, PREV goes once it is connected.
22. A NEXT not as pinned left on the card: deleted, never started; the pinned one downloaded.
"""
import hashlib
import http.server
import io
import os
import random
import runpy
import shutil
import signal
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
SCRIPT = os.environ.get("TS_SCRIPT") or os.path.join(ROOT, "rootfs", "usr", "sbin", "x6100-tailscale")
UPDATER = os.environ.get("TS_UPDATER") or os.path.join(ROOT, "rootfs", "usr", "sbin", "x6100-update")
EARLIER, VERSION = "9.9.8", "9.9.9"
OLD = random.Random(4160).randbytes(200_000)         # the version before's tailscaled
NEW = random.Random(4161).randbytes(1_200_000)       # the pinned one's: half of it more than a write buffer
                                                     # (128 KiB from Python 3.14), so a part shows mid-way
ODD = random.Random(4162).randbytes(100_000)         # neither


def sha(data):
    return hashlib.sha256(data).hexdigest()


def tarball(program):
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz") as t:
        for name, data in ((f"tailscale_{VERSION}_arm/tailscaled", program), (f"tailscale_{VERSION}_arm/tailscale", b"cli")):
            info = tarfile.TarInfo(name)
            info.size = len(data)
            t.addfile(info, io.BytesIO(data))
    return buf.getvalue()


TGZ = tarball(NEW)
NAMES = {sha(OLD): EARLIER, sha(NEW): VERSION}
RUNNING = {"BackendState": "Running", "CurrentTailnet": {"Name": "example.org"},
           "Self": {"DNSName": "x6100.example.ts.net.", "TailscaleIPs": ["100.64.0.1"]}}
FUNNEL_CAPS = {"https": None, "funnel": None, "https://tailscale.com/cap/funnel-ports?ports=443": None}
HOLD = 5             # s a stalled answer waits at most for the test to let it go (a test gone wrong)

# A supervisor of the version before, stood in for: it holds the lock with its pid in it, notes a SIGTERM and stops
# 0.3 s later (tailscaled stopping), or lets go by itself after the seconds given, saying so (<ready>.done) just before
HOLDER = r"""
import fcntl, os, signal, sys, time
lock = open(sys.argv[1], "a+")
fcntl.flock(lock, fcntl.LOCK_EX)
lock.truncate(0)
lock.write(f"{os.getpid()}\n")
lock.flush()
def term(*_):
    with open(sys.argv[2], "w") as f:
        f.write("SIGTERM")
    time.sleep(0.3)
    sys.exit(0)
signal.signal(signal.SIGTERM, term)
open(sys.argv[3], "w").close()
time.sleep(float(sys.argv[4]))
open(sys.argv[3] + ".done", "w").close()
"""


class Server(http.server.BaseHTTPRequestHandler):
    answers = []     # per request: None (the tarball whole), an int (cut after that many bytes), "503", other bytes,
                     # "stall" (a quarter of it, then nothing until the test lets go) or "hold" (no answer until then)
    seen = []        # per request: (its Range header, the programs running then, the program on the card then)
    look = None
    waiting = threading.Event()      # an answer stalls now
    release = threading.Event()      # the test lets it go

    @staticmethod
    def stall():
        Server.waiting.set()
        Server.release.wait(HOLD)
        Server.waiting.clear()

    def do_GET(self):
        rng = self.headers.get("Range")
        Server.seen.append((rng,) + Server.look())
        answer = Server.answers.pop(0) if Server.answers else None
        if answer == "hold":
            Server.stall()
            answer = None
        if answer == "503":
            self.send_response(503)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        data = answer if isinstance(answer, bytes) else TGZ
        start = int(rng.split("=")[1].split("-")[0]) if rng else 0
        if rng:
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{len(data) - 1}/{len(data)}")
        else:
            self.send_response(200)
        body = data[start:]
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            if answer == "stall":
                self.wfile.write(body[:len(body) // 4])
                self.wfile.flush()
                Server.stall()
                body = body[len(body) // 4:]
            self.wfile.write(body[:answer] if isinstance(answer, int) else body)
            self.wfile.flush()
        except (BrokenPipeError, ConnectionResetError):
            pass                                   # the download gave up meanwhile
        self.close_connection = True

    def log_message(self, *args):
        pass


class Proc:
    """tailscaled, stood in for"""

    def __init__(self, version):
        self.version, self.returncode = version, None

    def poll(self):
        return self.returncode

    def terminate(self):
        self.returncode = -signal.SIGTERM

    kill = terminate

    def wait(self, timeout=None):
        return self.returncode


class Supervisor(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server)
        threading.Thread(target=cls.httpd.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.httpd.shutdown()
        cls.httpd.server_close()

    def setUp(self):
        self.dir = d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        self.g = g = runpy.run_path(SCRIPT)["run"].__globals__
        for sub in ("mnt/tailscale", "run", "state"):
            os.makedirs(os.path.join(d, sub))
        g.update(VERSION=VERSION, TGZ_URL=f"http://127.0.0.1:{self.httpd.server_port}/tailscale_{VERSION}_arm.tgz",
                 TGZ_SHA256=sha(TGZ), TGZ_SIZE=len(TGZ), BIN_SHA256=sha(NEW), EARLIER={sha(OLD): EARLIER},
                 UPDATE_RETRY=10, CONF=os.path.join(d, "mnt", "tailscale.conf"), DIR=os.path.join(d, "mnt", "tailscale"),
                 BIN=os.path.join(d, "mnt", "tailscale", "tailscaled"),
                 NEXT=os.path.join(d, "mnt", "tailscale", "tailscaled.next"),
                 PREV=os.path.join(d, "mnt", "tailscale", "tailscaled.prev"), STATE=os.path.join(d, "state"),
                 STATE_FILE=os.path.join(d, "state", "tailscaled.state"), DROP=os.path.join(d, "state", "files"),
                 RUN=os.path.join(d, "run"), SOCK=os.path.join(d, "run", "tailscaled.sock"),
                 STATUS=os.path.join(d, "run", "status"), LOCK=os.path.join(d, "run", "lock"),
                 LOG=os.path.join(d, "run", "tailscaled.log"))
        self.now = 1_000_000.0
        test = self

        class Clock:                       # the supervisor's time: it moves only when it naps
            @staticmethod
            def time():
                return test.now

            @staticmethod
            def sleep(seconds):
                test.now += seconds

        self.procs, self.started, self.stopped, self.statuses = [], [], [], []
        self.funnel_out, self.funnel_when, self.spawned, self.holder_done = [], [], [], None
        self.naps, self.max_naps, self.wait_fetch, self.on_nap = 0, 1, True, None
        self.broken = self.spoil = None      # the pinned one's trouble ("start", "stop", "connect"); NEXT's ("gone", "bad")
        self.answer = RUNNING
        Server.waiting.clear()
        Server.release.clear()
        self.addCleanup(self.let_go)

        self.start_daemon = g["start_daemon"]

        def start_daemon():
            with open(g["BIN"], "rb") as f:
                p = Proc(NAMES.get(sha(f.read()), "unknown"))
            if self.broken == "stop" and p.version == VERSION:
                p.returncode = 1
            self.procs.append(p)
            self.started.append(p.version)
            if self.holder_done:
                self.assertTrue(os.path.exists(self.holder_done), "started while the other supervisor held the lock")
            if len(self.started) > 20:
                g["_stop"].append(1)
            return p

        def nap(seconds):
            self.now += seconds
            self.naps += 1
            if self.wait_fetch:
                self.join_fetch()
            if self.on_nap:
                self.on_nap(self.naps)
            if self.naps >= self.max_naps:
                g["_stop"].append(1)

        def wait_up(daemon):
            if self.broken == "start" and daemon.version == VERSION:
                raise g["Fail"]("tailscaled does not answer (refused)")

        def serve_set(name, remote_port, tci_port, on):
            self.funnel_out.append(([p.version for p in self.procs if p.poll() is None], on))
            self.funnel_when.append((on, self.naps, Server.waiting.is_set()))
            return []

        say, stop = g["say"], g["stop_tailscaled"]

        def said(state, text, **kw):
            say(state, text, **kw)
            self.statuses.append(self.status())

        def stop_tailscaled(p):
            if p is not None:
                self.stopped.append(p.version)
            stop(p)
            if self.spoil and os.path.exists(g["NEXT"]):     # between its check and its change: the card's doing
                if self.spoil == "gone":
                    os.remove(g["NEXT"])
                else:
                    with open(g["NEXT"], "r+b") as f:
                        f.seek(1000)
                        b = f.read(1)
                        f.seek(1000)
                        f.write(bytes([b[0] ^ 0xFF]))
                self.spoil = None

        def api(method, path, body=None):
            if not path.startswith("status"):
                return None
            if self.broken == "connect" and VERSION in [p.version for p in self.procs if p.poll() is None]:
                return {"BackendState": "Starting"}
            return dict(self.answer)

        def funnel_step(f, st):            # what it would set: the wish of the moment
            return {"funnel": "on" if g["funnel_wanted"]() else "off"}

        self.real_funnel_step = g["funnel_step"]
        g.update(time=Clock, start_daemon=start_daemon, wait_up=wait_up, nap=nap, serve_set=serve_set,
                 say=said, stop_tailscaled=stop_tailscaled, api=api, funnel_step=funnel_step,
                 spawn=lambda *a, **kw: self.spawned.append(kw), network_name=lambda: "x6100")
        g["_stop"].clear()
        g.get("_prog", {}).update(version=None, update=None)
        Server.answers, Server.seen, Server.look = [], [], self.look
        self.conf("enabled=1")
        self.login = '{"_machinekey": "bWFjaGluZQ==", "_profiles": "e30="}'     # stands in for the login
        with open(g["STATE_FILE"], "w") as f:
            f.write(self.login)

    # ---- helpers ----

    def conf(self, text):
        """The settings, written whole at once as x6100-tailscale's commands do: the download reads them meanwhile"""
        with open(self.g["CONF"] + ".new", "w") as f:
            f.write(text.replace(" ", "\n") + "\n")
        os.replace(self.g["CONF"] + ".new", self.g["CONF"])

    def put(self, program, where="BIN"):
        with open(self.g[where], "wb") as f:
            f.write(program)

    def card(self):
        try:
            with open(self.g["BIN"], "rb") as f:
                return NAMES.get(sha(f.read()), "unknown")
        except OSError:
            return None

    def look(self):
        return [p.version for p in self.procs if p.poll() is None], self.card()

    def status(self):
        st = {}
        try:
            with open(self.g["STATUS"]) as f:
                for line in f:
                    k, _, v = line.rstrip("\n").partition("=")
                    st[k] = v
        except OSError:
            pass
        return st

    def running(self):
        return [s for s in self.statuses if s.get("state") == "running"]

    def supervise(self, naps, *args):
        self.max_naps = naps
        saved = signal.getsignal(signal.SIGTERM), signal.getsignal(signal.SIGHUP)
        try:
            self.assertEqual(self.g["run"](*args), 0)
        finally:
            signal.signal(signal.SIGTERM, saved[0])
            signal.signal(signal.SIGHUP, saved[1])

    def nothing_left(self):
        self.assertEqual(os.listdir(self.g["DIR"]), ["tailscaled"])      # no part, no unpack folder, no NEXT or PREV

    def join_fetch(self):
        """The download beside an earlier program ended (Fetch, a thread of the supervisor's)"""
        for t in threading.enumerate():
            if t.name == "tailscale-fetch":
                t.join(10)
                self.assertFalse(t.is_alive(), "the download did not end")

    def let_go(self):
        Server.release.set()
        end = time.time() + HOLD
        while Server.waiting.is_set() and time.time() < end:
            time.sleep(0.01)
        for t in threading.enumerate():
            if t.name == "tailscale-fetch":
                t.join(10)

    def stalled(self):
        self.assertTrue(Server.waiting.wait(HOLD), "no download waiting for its answer while the supervisor polls")

    def again(self, naps):
        """The supervisor's next start (Tailscale on again, the next boot): its own memory, the card as it was left"""
        self.started.clear()
        self.stopped.clear()
        self.statuses.clear()
        self.funnel_out.clear()
        self.naps = 0
        self.g["_stop"].clear()
        self.supervise(naps)

    def fell_back(self, why):
        """The pinned one failed its first start: the earlier one back from PREV and running, said why, the pinned one
        kept as NEXT for the next start; downloaded once; the login left as it was"""
        self.assertEqual(self.started, [EARLIER, VERSION, EARLIER])
        self.assertEqual(self.card(), EARLIER)
        self.assertEqual(sorted(os.listdir(self.g["DIR"])), ["tailscaled", "tailscaled.next"])
        with open(self.g["NEXT"], "rb") as f:
            self.assertEqual(f.read(), NEW)
        self.assertEqual(len(Server.seen), 1)
        last = self.running()[-1]
        self.assertEqual(last["version"], EARLIER)
        self.assertIn(f"did not come up ({why}", last.get("update", ""))
        with open(self.g["STATE_FILE"]) as f:
            self.assertEqual(f.read(), self.login)

    def put_in_place_fails(self, spoil):
        """NEXT spoilt between its check and its change: the earlier one back at once, the pinned one again
        UPDATE_RETRY s later"""
        self.put(OLD)
        self.spoil = spoil
        self.supervise(11)
        self.assertEqual(self.started, [EARLIER, EARLIER, VERSION])      # nothing else ever started
        self.assertEqual(len(Server.seen), 2)
        back = [s for s in self.running() if s["version"] == EARLIER and "could not be put in place" in s.get("update", "")]
        self.assertTrue(back, "the status never said why the earlier one runs again")
        self.assertEqual(self.card(), VERSION)
        self.nothing_left()

    def upgraded(self):
        """The pinned one on the card and running, said so; the earlier one stopped as at every stop; the login kept"""
        self.assertEqual(self.started, [EARLIER, VERSION])
        self.assertEqual(self.stopped[0], EARLIER)
        self.assertIn(([EARLIER], False), self.funnel_out)               # the funnel out while it still ran
        self.assertEqual(self.card(), VERSION)
        self.nothing_left()
        last = self.running()[-1]
        self.assertEqual(last["version"], VERSION)
        self.assertNotIn("update", last)
        with open(self.g["STATE_FILE"]) as f:
            self.assertEqual(f.read(), self.login)

    def holder(self, hold):
        ready, marker = os.path.join(self.dir, "ready"), os.path.join(self.dir, "term")
        for p in (ready, marker, ready + ".done"):
            if os.path.exists(p):
                os.remove(p)
        p = subprocess.Popen([sys.executable, "-I", "-c", HOLDER, self.g["LOCK"], marker, ready, str(hold)])
        self.addCleanup(lambda: (p.poll() is None and p.kill(), p.wait()))
        end = time.time() + 10
        while not os.path.exists(ready):
            if time.time() > end or p.poll() is not None:
                self.fail("the stand-in supervisor did not start")
            time.sleep(0.02)
        return p, marker

    def write_status(self, **fields):
        with open(self.g["STATUS"], "w") as f:
            f.write("".join(f"{k}={v}\n" for k, v in fields.items()))

    # ---- the cases ----

    def test_1_earlier_runs_while_the_pinned_one_comes(self):
        self.put(OLD)
        self.supervise(3)
        self.assertEqual(Server.seen, [(None, [EARLIER], EARLIER)])     # downloaded while the earlier one ran
        self.upgraded()
        before = [s for s in self.running() if s["version"] == EARLIER]
        self.assertTrue(before, "the status never named the earlier program while it ran")
        self.assertTrue(all(VERSION in s.get("update", "") for s in before))

    def test_2_download_fails(self):
        self.put(OLD)
        Server.answers = ["503"]
        self.supervise(9)
        self.assertEqual([s[1:] for s in Server.seen], [([EARLIER], EARLIER), ([EARLIER], EARLIER)])
        failed = [s for s in self.statuses if "could not be downloaded" in s.get("update", "")]
        self.assertTrue(failed, "the status never said why the earlier one still runs")
        self.assertEqual({(s["state"], s["version"]) for s in failed}, {("running", EARLIER)})
        self.upgraded()

    def test_3_download_breaks_off(self):
        self.put(OLD)
        cut = len(TGZ) // 3
        Server.answers = [cut]
        self.supervise(9)
        self.assertEqual(Server.seen, [(None, [EARLIER], EARLIER), (f"bytes={cut}-", [EARLIER], EARLIER)])
        self.assertTrue(any("broke off" in s.get("update", "") for s in self.running()))
        self.upgraded()

    def test_4_download_fails_its_checksum(self):
        self.put(OLD)
        bad = bytearray(TGZ)
        bad[len(bad) // 2] ^= 0xFF
        Server.answers = [bytes(bad)]
        self.supervise(9)
        self.assertEqual(Server.seen, [(None, [EARLIER], EARLIER), (None, [EARLIER], EARLIER)])   # again from 0
        self.assertTrue(any("checksum" in s.get("update", "") for s in self.running()))
        self.upgraded()

    def test_5_program_not_as_pinned(self):
        self.put(OLD)
        wrong = tarball(ODD)
        self.g.update(TGZ_SHA256=sha(wrong), TGZ_SIZE=len(wrong))
        Server.answers = [wrong]
        self.supervise(3)
        self.assertEqual(self.started, [EARLIER])
        self.assertEqual(self.card(), EARLIER)
        self.nothing_left()
        last = self.running()[-1]
        self.assertEqual(last["version"], EARLIER)
        self.assertIn("could not be unpacked", last.get("update", ""))

    def test_6_pinned_on_the_card(self):
        self.put(NEW)
        self.supervise(2)
        self.assertEqual((self.started, Server.seen), ([VERSION], []))
        self.assertEqual(self.running()[-1]["version"], VERSION)
        self.assertEqual(self.running()[-1]["proxy"], self.g["HTTP_PROXY"])

    def test_proxy_listener(self):
        # Inspect the real launch arguments without mounting anything or starting tailscaled.
        self.g["drop_tmpfs"] = lambda: None
        with mock.patch.object(subprocess, "Popen") as launch:
            self.start_daemon()
        args = launch.call_args.args[0]
        self.assertIn("--tun=userspace-networking", args)
        self.assertIn("--outbound-http-proxy-listen=" + self.g["HTTP_PROXY"], args)
        self.assertRegex(self.g["HTTP_PROXY"], r"^127\.0\.0\.2:\d+$")

    def test_7_program_not_known(self):
        self.put(ODD)
        Server.answers = ["503"] * 3
        self.supervise(3)
        self.assertEqual(self.started, [])
        self.assertEqual(self.card(), "unknown")
        self.assertIn("error", [s["state"] for s in self.statuses])
        self.g["_stop"].clear()
        self.naps = 0
        self.supervise(2)
        self.assertEqual(self.started, [VERSION])
        self.assertEqual(self.card(), VERSION)

    def test_8_off(self):
        self.conf("enabled=0")
        self.put(OLD)
        self.supervise(1)
        self.assertEqual((self.started, Server.seen, self.card()), ([], [], EARLIER))

    def test_9_restart_after_a_firmware_update(self):
        self.conf("enabled=1 funnel=1")
        p, marker = self.holder(30)
        self.write_status(state="running", text="Connected", version=EARLIER)
        self.assertEqual(self.g["main"](["restart"]), 0)
        p.wait(10)
        with open(marker) as f:
            self.assertEqual(f.read(), "SIGTERM")
        self.assertEqual(self.spawned, [{"wait": True}])
        with open(self.g["CONF"]) as f:
            self.assertEqual(f.read(), "enabled=1\nfunnel=1\n")       # the setting kept, Funnel's too
        # Same binary, supervisor from before the proxy: hand over too.
        self.spawned.clear()
        p, marker = self.holder(30)
        self.write_status(state="running", text="Connected", version=VERSION)
        self.assertEqual(self.g["main"](["restart"]), 0)
        p.wait(10)
        self.assertEqual(self.spawned, [{"wait": True}])
        # Both the version and the proxy match: left alone.
        self.spawned.clear()
        p, marker = self.holder(30)
        self.write_status(state="running", text="Connected", version=VERSION, proxy=self.g["HTTP_PROXY"])
        self.assertEqual(self.g["main"](["restart"]), 0)
        time.sleep(0.3)
        self.assertEqual((p.poll(), os.path.exists(marker), self.spawned), (None, False, []))
        p.kill()
        p.wait()
        # off: nothing started, also with a supervisor of the version before still stopping
        self.conf("enabled=0 funnel=1")
        p, marker = self.holder(30)
        self.write_status(state="stopping", text="Stopping Tailscale...", version=EARLIER)
        self.assertEqual(self.g["main"](["restart"]), 0)
        time.sleep(0.3)
        self.assertEqual((p.poll(), os.path.exists(marker), self.spawned), (None, False, []))

    def test_10_run_wait_follows(self):
        self.put(NEW)
        p, _ = self.holder(0.8)
        self.assertEqual(self.g["run"](), 0)                           # held: leaves at once
        self.assertEqual(self.started, [])
        self.holder_done = os.path.join(self.dir, "ready.done")
        self.supervise(1, "wait")                                       # held: waits, then runs
        self.assertEqual(self.started, [VERSION])

    def test_12_funnel_off_while_the_download_stalls(self):
        fd = os.path.join(self.dir, "funnel")                           # Funnel as the supervisor sets it, on a
        os.makedirs(fd)                                                 # tailnet that lets it on 443
        for name in ("panel.html", "remote.html"):
            open(os.path.join(fd, name), "w").close()
        self.g.update(funnel_step=self.real_funnel_step, FUNNEL_DIR=fd, REMOTE_CONF=os.path.join(self.dir, "remote.conf"),
                      TCI_CONF=os.path.join(self.dir, "tci.conf"))
        self.answer = dict(RUNNING, Self=dict(RUNNING["Self"], CapMap=FUNNEL_CAPS))
        self.conf("enabled=1 funnel=1")
        self.put(OLD)
        Server.answers = ["stall"]
        self.wait_fetch = False

        def on_nap(n):
            if n == 1:
                self.stalled()
                self.conf("enabled=1 funnel=0")                         # x6100-tailscale funnel off
            elif n == 2:
                Server.release.set()
                self.join_fetch()
        self.on_nap = on_nap
        self.supervise(4)
        self.assertEqual(self.funnel_when[0], (True, 0, False))         # on at the first poll, before the download
        off = next(i for i, w in enumerate(self.funnel_when) if not w[0])
        self.assertEqual(self.funnel_when[off], (False, 1, True))       # off at the next poll, the download waiting
        self.assertNotIn(True, [w[0] for w in self.funnel_when[off:]])  # and never on again
        self.assertEqual(len(Server.seen), 1)                           # the same download went on
        self.upgraded()
        self.assertEqual(self.running()[-1]["funnel"], "off")

    def stops_while_stalled(self, answer, stop):
        self.conf("enabled=1 funnel=1")
        self.put(OLD)
        Server.answers = [answer]
        self.wait_fetch = False

        def on_nap(n):
            self.stalled()
            stop()
        self.on_nap = on_nap
        self.supervise(5)
        self.assertEqual(self.naps, 1)                                  # stopped at the next poll
        self.assertEqual((self.started, self.stopped), ([EARLIER], [EARLIER]))
        self.assertEqual(self.funnel_when, [(False, 1, True)])          # the funnel out first, the download waiting
        self.assertEqual(self.status()["state"], "off")
        Server.release.set()
        self.join_fetch()                                               # answered, the download gives up
        self.assertEqual((self.card(), self.started), (EARLIER, [EARLIER]))
        self.nothing_left()                                             # nothing of it: no part, no NEXT

    def test_13_off_while_the_download_waits_for_an_answer(self):
        self.stops_while_stalled("hold", lambda: self.conf("enabled=0 funnel=1"))

    def test_14_shutdown_while_the_download_stalls(self):
        self.stops_while_stalled("stall", lambda: self.g["_stop"].append(1))

    def test_15_the_pinned_one_does_not_start(self):
        self.put(OLD)
        self.broken = "start"
        self.supervise(4)
        self.fell_back("tailscaled does not answer")
        self.assertIn(([VERSION], False), self.funnel_out)              # stopped as at every stop
        self.broken = None                                              # the next start: from NEXT, not downloaded
        self.again(3)
        self.assertEqual((self.started, len(Server.seen)), ([EARLIER, VERSION], 1))
        self.assertEqual(self.card(), VERSION)
        self.nothing_left()

    def test_16_the_pinned_one_stops_at_once(self):
        self.put(OLD)
        self.broken = "stop"
        self.supervise(4)
        self.fell_back("it stopped, code 1")

    def test_17_the_pinned_one_does_not_connect(self):
        self.g["TRIAL"] = 10
        self.put(OLD)
        self.broken = "connect"
        self.supervise(9)
        self.fell_back("not connected within 10 s")
        self.assertIn(([VERSION], False), self.funnel_out)

    def test_18_the_pinned_one_cannot_be_put_in_place(self):
        self.put_in_place_fails("gone")

    def test_19_the_pinned_one_put_in_place_is_not_right(self):
        self.put_in_place_fails("bad")

    def test_20_a_change_cut_short(self):
        self.put(OLD, "PREV")
        self.put(NEW, "NEXT")
        self.supervise(8)
        self.assertEqual((self.started, Server.seen), ([EARLIER, VERSION], []))
        self.assertTrue(any("could not be put in place" in s.get("update", "") for s in self.running()
                            if s["version"] == EARLIER))
        self.assertEqual(self.card(), VERSION)
        self.nothing_left()

    def test_21_a_first_start_cut_short(self):
        self.put(NEW)
        self.put(OLD, "PREV")
        self.supervise(2)
        self.assertEqual((self.started, Server.seen), ([VERSION], []))
        self.nothing_left()

    def test_22_a_next_not_as_pinned(self):
        self.put(OLD)
        bad = bytearray(NEW)
        bad[1000] ^= 0xFF
        self.put(bytes(bad), "NEXT")
        self.supervise(3)
        self.assertEqual(len(Server.seen), 1)
        self.upgraded()


class Confirm(unittest.TestCase):
    def test_11_confirm_moves_tailscale(self):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        calls = os.path.join(d, "calls")
        fake, failing = os.path.join(d, "x6100-tailscale"), os.path.join(d, "failing")
        with open(fake, "w") as f:
            f.write(f"#!/bin/sh\necho \"$@\" >> '{calls}'\n")
        with open(failing, "w") as f:
            f.write("#!/bin/sh\nexit 1\n")
        os.chmod(fake, 0o755)
        os.chmod(failing, 0o755)
        up = runpy.run_path(UPDATER)["cmd_confirm"].__globals__
        state = os.path.join(d, "state")
        up.update(STATE=state, PENDING=os.path.join(state, "pending.json"), JOURNAL=os.path.join(state, "journal.json"),
                  LAST=os.path.join(state, "last.json"), LOCK=os.path.join(state, "lock"), TAILSCALE=fake)
        self.assertEqual(up["cmd_confirm"]([]), "ok nothing pending")
        self.assertFalse(os.path.exists(calls))
        up["save"](up["PENDING"], {"version": "0.3.14", "from": "0.3.13", "starts": 1, "since": 0})
        self.assertEqual(up["cmd_confirm"]([]), "ok 0.3.14 confirmed")
        self.assertTrue(os.path.exists(calls), "x6100-tailscale restart was not run")
        with open(calls) as f:
            self.assertEqual(f.read(), "restart\n")
        for helper in (failing, os.path.join(d, "missing")):
            up["TAILSCALE"] = helper
            up["save"](up["PENDING"], {"version": "0.3.15", "from": "0.3.14", "starts": 1, "since": 0})
            self.assertEqual(up["cmd_confirm"]([]), "ok 0.3.15 confirmed")
            self.assertFalse(os.path.exists(up["PENDING"]))


if __name__ == "__main__":
    unittest.main()
