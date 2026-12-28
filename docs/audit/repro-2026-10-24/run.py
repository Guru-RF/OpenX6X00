#!/usr/bin/env python3
"""The audits' findings and the ownership and lifetime cases of issue #46 as regression checks on a PC: no radio, no
network, nothing written in the checkout. Every check runs, in a temporary folder of its own, and ends as
  passed        the code does what it should
  known defect  it does not, in the way this check has on record: not fixed yet
  FAILED        it does not, or the defect on record is gone
  NOT BUILT     nothing was checked: the harness does not compile, or the code it needs has changed
Exit status: 0 with passed and known defects only, 1 with one FAILED, 2 with none FAILED but one NOT BUILT."""

import argparse
from concurrent.futures import ProcessPoolExecutor, as_completed
import contextlib
from ctypes.util import find_library
from functools import partial
import io
import os
from pathlib import Path
import re
import shlex
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import traceback

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
CC = shlex.split(os.environ.get("CC", "cc"))
CXX = shlex.split(os.environ.get("CXX", "c++"))
# stub_include: of ft8lib only the protocols reach these checks, of liquid-dsp nothing (util.h includes it)
common = ["-g", "-O1", "-DLV_DRAW_NEON=0", "-ffunction-sections",
          "-fdata-sections", "-I.", "-Isrc", "-Ilvgl", "-I" + str(HERE / "stub_include")]
cflags = ["-std=c11", "-D_GNU_SOURCE", *common]
san = ["-fsanitize=address", "-fno-omit-frame-pointer"]
gc = ["-Wl,--gc-sections"]

TIMEOUT = 180   # s, for one program: the longest takes 42 s
PASSED, KNOWN, FAILED, NOT_BUILT = "passed", "known defect", "FAILED", "NOT BUILT"
CHECKS = {}     # by name: what it checks, its function, the defect on record
# How a script ends that lacks something the code uses now, looks for something the code no longer has, or runs a
# program that is not installed
STALE = re.compile(r"""^(?:NameError|ImportError|ModuleNotFoundError|SyntaxError|ReferenceError):\ .*
                     | ^AttributeError:\ 'types\.SimpleNamespace'\ object\ has\ no\ attribute\ .*
                     | ^AssertionError:\ .*\ changed\ its\ names$
                     | ^Error:\ browser-dom:\ .*
                     | ^FileNotFoundError:\ .*:\ '[^/']+'$
                     | \['(\w+)'\](?:\(|\.__globals__).*\n(?:[ ~^]*\n)?KeyError:\ '\1'$""", re.M | re.X)

# What make says when a file or a program that a test needs is not there
MAKE_STALE = re.compile(r"^make.*: (?:\*\*\* No rule to make target|\S+: No such file or directory)|: (?:command )?not found$", re.M)


class Failed(Exception):
    """The code under test does not do what the check expects"""


class NotBuilt(Exception):
    """The harness is at fault: nothing was checked"""


def check(name, what, known=None):
    """Registers a check. known: what the output says of a defect not fixed yet, the only way the check may fail"""
    def register(function):
        CHECKS[name] = what, function, known
        return function
    return register


@contextlib.contextmanager
def workspace():
    with tempfile.TemporaryDirectory(prefix="openx6x00-audit-") as directory:
        env = os.environ.copy()
        # LeakSanitizer needs tracing permissions; this audit uses access checks only.
        env["ASAN_OPTIONS"] = "detect_leaks=0"
        env["AUDIT_TMP"] = directory
        yield Path(directory), env


def run(args, env):
    with subprocess.Popen([str(a) for a in args], cwd=REPO, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, encoding="utf-8", errors="replace", start_new_session=True) as process:
        try:
            output = process.communicate(timeout=TIMEOUT)[0]
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)      # with what it started
            output = process.communicate()[0] + f"\nended after {TIMEOUT} s"
    return process.returncode, output


def build(args, env):
    """A step that makes the harness"""
    status, output = run(args, env)
    if status:
        raise NotBuilt(output + "\nDid not build: " + shlex.join(str(a) for a in args))


def command(args, env, *, contains=()):
    """What a program of the harness says: it must end with 0 and say every text in contains"""
    status, output = run(args, env)
    stale = STALE.search(output) if status else None
    if stale:
        raise NotBuilt(output + "\nThe harness lacks something: " + stale[0].strip().splitlines()[-1])
    missing = [marker for marker in contains if marker not in output]
    if status or missing:
        raise Failed("\n".join([output, "Unexpected result: " + shlex.join(str(a) for a in args), f"exit status {status}",
                                *("not said: " + marker.strip() for marker in missing)]))
    return output


def taken(source, *names):
    """Types (NAME_t) and static functions as a file in src/ has them"""
    text = (REPO / "src" / source).read_text()
    out = []
    for name in names:
        start = re.search((r"^typedef struct \{[^{}]*\} %s;" if name.endswith("_t") else r"^static [^\n;]*\b%s\([^;{]*\{")
                          % name, text, re.M)
        if not start:
            raise NotBuilt(f"src/{source} has no {name} any more")
        end, level = start.end(), not name.endswith("_t")
        while level:
            level += (text[end] == "{") - (text[end] == "}")
            end += 1
        out.append(text[start.start():end] + "\n")
    return "\n".join(out)


def suite(work, name, *settings):
    """make for a test in tools/, on a copy: it builds and writes beside its sources"""
    folder = shutil.copytree(REPO / "tools" / name, work / name,
                             ignore=shutil.ignore_patterns("build", "*_test", "tci_host", "played.raw", ".pid"))
    return ["make", "-s", "--no-print-directory", "-C", folder, f"SRC={REPO / 'src'}", *settings]


def script(name, what, file, *contains):
    """A check that is a script of its own"""
    def function():
        with workspace() as (_, env):
            print(command([sys.executable if file.endswith(".py") else "node", HERE / file], env, contains=contains).strip())
    check(name, what)(function)


# ---- the checks. The two that wait in real time come first: they start first ----

@check("tci-client", "TCI over sockets with a client, 40 s in real time (tools/tci)")
def tci_client():
    with workspace() as (work, env):
        with socket.socket() as free:
            free.bind(("127.0.0.1", 0))
            port = free.getsockname()[1]
        make = suite(work, "tci", f"CONF={work / 'tci.conf'}", f"PORT={port}")
        build([*make, "tci_audio_test", "tci_own_test", "tci_host"], env)
        print(command([*make, "test"], env, contains=("OWNER OK", "ALL OK")).strip().splitlines()[-1])


script("tailscale", "#58 Tailscale Funnel, the radio's own tool", "tailscale_checks.py")


@check("tci", "C01 who owns a transmission, a start that waits, a close with work queued; the audio (tools/tci)")
def tci():
    with workspace() as (work, env):
        make = suite(work, "tci", f"CONF={work / 'tci.conf'}")
        build([*make, "tci_audio_test", "tci_own_test"], env)
        print(command([*make, "audio_test", "own_test"], env, contains=("OWNER OK",)).strip().splitlines()[-1])


@check("audio-owner", "who has the speaker (tools/audio_owner)")
def audio_owner():
    with workspace() as (work, env):
        make = suite(work, "audio_owner")
        build([*make, "audio_owner_test"], env)
        print(command([*make, "test"], env, contains=(" 0 failed",)).strip().splitlines()[-1])


@check("mic-keys", "#56 the hand mics' keys, each radio's GUI")
def mic_keys():
    with workspace() as (work, env):
        # The X6100's GUI knows its mic's codes only; the X6200's the H-22's besides (#56: its table off a radio),
        # a key sent with one of them marked as the H-22's, the X6100 mic's keys not (#145)
        for board, flags, known, h22 in (
                ("X6100", [], "known 25, unknown 230", (
                    "X6100, H-22 3, 0x18: nothing; log: hand mic: key 0x18 (unknown)",
                    "X6100, H-22 #, 0x28: typed F-INP; log: hand mic: key 0x28 (F-INP)",
                    "X6100, H-22 VOL+, 0x14: nothing; log: hand mic: key 0x14 (unknown)",
                    "X6100, the H-22: 25 of 25 keys as they should be",
                    "X6100, 0x18 held: nothing; VOL+ down while held: 0, after: 0")),
                ("X6200", ["-DBOARD_X6200"], "known 40, unknown 215", (
                    "X6200, X6100 mic 3, 0xE4: press 3, release 3; log: hand mic: key 0xE4 (3)",
                    "X6200, X6100 mic ., 0x21: press ., release .; log: hand mic: key 0x21 (.)",
                    "X6200, H-22 1, 0xE1: press 1, release 1; log: hand mic: key 0xE1 (1)",
                    "X6200, H-22 3, 0x18: press 3 (H-22), release 3 (H-22); log: hand mic: key 0x18 (3)",
                    "X6200, H-22 *, 0x1F: press . (H-22), release . (H-22); log: hand mic: key 0x1F (.)",
                    "X6200, H-22 HOME, 0x24: typed CE; log: hand mic: key 0x24 (CE)",
                    "X6200, H-22 F3, 0x13: press F3 (H-22), release F3 (H-22); log: hand mic: key 0x13 (F3)",
                    "X6200, H-22 A/B, 0x16: press A/B (H-22), release A/B (H-22); log: hand mic: key 0x16 (A/B)",
                    "X6200, the H-22: 25 of 25 keys as they should be",
                    "X6200, 0x18 held: press 3 (H-22), long 3 (H-22), long release 3 (H-22); "
                    "VOL+ down while held: 0, after: 0",
                    "X6200, 0x14 held: press VOL+ (H-22), long VOL+ (H-22), long release VOL+ (H-22); "
                    "VOL+ down while held: 1, after: 0"))):
            binary = work / ("mic-keys-" + board.lower())
            build([*CC, *cflags, *flags, *san, HERE / "mic-keys.c", "src/mic_keys.c", *gc, "-o", binary], env)
            print(f"#56 hand mic keys, the {board}'s GUI: every code into the log, each key of both mics:\n" + command(
                [binary], env, contains=(
                    "main screen, 0xE4: press 3, release 3; log: hand mic: key 0xE4 (3)",
                    "main screen, 0x53: nothing; log: hand mic: key 0x53 (unknown)",
                    "a list focused, 0xE2: typed 2; log: hand mic: key 0xE2 (2)",
                    "a text window open, 0xE1: typed 1 into the text window; log: nothing",
                    "a text window open, 0x53: nothing; log: nothing",
                    "codes 0x01-0xFF: logged 255, " + known,
                    board + ", the X6100 mic: 25 of 25 keys as they should be", *h22)).strip())


@check("mic-screen", "#56 the hand mics' keys on the main screen")
def mic_screen():
    with workspace() as (work, env):
        # What the main screen does with the H-22's own keys (#56): ab_key(), the VOL+/VOL- repeat and mic_key_cb()
        # cut out of screen_main.c, each from where it starts to the end of the function named
        screen = (REPO / "src/screen_main.c").read_text()

        def cut(start, function):
            a = screen.index(start)
            b = screen.index("{", screen.index(function, a)) + 1
            level = 1
            while level:
                level += (screen[b] == "{") - (screen[b] == "}")
                b += 1
            return screen[a:b] + "\n"

        (work / "mic_screen_keys.c").write_text(cut("static void ab_key(", "static void ab_key(") +
                                                cut("#define MIC_VOL_DELAY_MS", "static void mic_key_cb("))
        # Built as the X6100's GUI and as the X6200's: the digits by the print of the mic they came from (#145)
        for board, flags, digits in (
                ("X6100", [], ("61 of 61 cases as they should be",)),
                ("X6200", ["-DBOARD_X6200"], (
                    "the H-22's 3 (5.3) let go: 60 m", "the H-22's 3 held: memory 3",
                    "the H-22's 9 (24) let go: 12 m", "the H-22's dot (28) let go: 10 m",
                    "the H-22's 0 (50) let go: 6 m", "the H-22's dot held: nothing",
                    "74 of 74 cases as they should be"))):
            binary = work / ("mic-screen-" + board.lower())
            build([*CC, *cflags, *flags, *san, "-I" + str(work), HERE / "mic-screen.c",
                   "tools/speech/silent.c", *gc, "-o", binary], env)
            output = command([binary], env, contains=(
                "F3 let go: action 3", "F3 held: action 13",
                "VOL+ held 0.4 s: volume 32, \"Volume: 32\", every 100 ms",
                "VOL+ let go after the long press: timer deleted",
                "VOL+ let go, the release to another screen (walkie mode): timer deleted",
                "A/B held: VFO copied, \"Clone VFO B->A\"", "A/B let go, an app holding the VFOs: nothing",
                "XFC let go, an app holding the VFOs: nothing", "XFC let go: VFO A, spectrum cleared",
                "BAND UP pressed: band up", "3 let go: 40 m", "9 let go: 10 m",
                "dot (50 MHz) let go: 6 m", "0 (144 MHz) let go: 2 m", *digits))
            print(f"Hand mic keys on the main screen, the {board}'s GUI:\n" + output.strip())


script("web", "B08/B13 uploads and the cluster's alerts; #58 requests over Funnel", "web_checks.py")
script("log", "B09/B17/C10 the Logs page's edits", "log_checks.py")
script("updater", "A02/A03 an update interrupted", "updater_checks.py")
script("backup", "A10/A22 a restore refused", "backup_checks.py")
script("ptt-renewal", "B10 the Panel's PTT renewed", "ptt-renewal.js")
script("keyboard-scope", "C09 the pages' keyboard", "keyboard-scope.js", "keyboard cases as they should be")
script("edit-flow", "C12 the pages' edits", "edit-flow.js", "edit-flow cases as they should be")
script("funnel-pages", "#58 Tailscale Funnel, the pages", "funnel-pages.js", "funnel page cases as they should be")
script("status-line", "#58 the status line of the Panel and the Screen page", "status-line.js",
       "status line cases as they should be")
script("tune-page", "#85 TUNE for an external tuner, the Panel's side", "tune-page.js", "All tune page cases as they should be")
script("ptt-hold", "C02 PTT hold, the page", "ptt-hold.js")


def remote_harness(work, env):
    """The remote server's commands with their stand-ins (make-remote-harness.py), one scenario a run"""
    build([sys.executable, HERE / "make-remote-harness.py"], env)
    remote = work / "remote"
    build([*CC, *cflags, "-I" + str(remote), "-I" + str(HERE), remote / "remote-commands.c",
           remote / "control_owner.c", "src/tci_ws.c", "-pthread", "-lm", "-o", remote / "remote"], env)
    return remote / "remote"


@check("remote", "C02/C03/C13, #58, #85 the browser remote's commands, in the radio")
def remote_commands():
    with workspace() as (work, env):
        binary = remote_harness(work, env)
        print("C02 ping numbers, the radio (fixed):\n" + command([binary, "ping"], env, contains=(
            "pongs: pong|pong 7|pong 9007199254740991|",)).strip())
        print("C02 PTT hold, the radio (fixed):\n" + command([binary, "ptt"], env, contains=(
            "late renewals of the ended hold keyed the radio: 0",
            "a new press keyed the radio: 1, still keyed at its renewal: 1",
            "the refused press's renewal keyed the radio: 0",
            "a page without numbers keyed the radio: 0, told to reload: 1",
            "no data from the base: keyed the radio: 0, told why: 1",
            "the data back, a new press keyed the radio: 1")).strip())
        print("C03 log receipts, two tabs of one browser (fixed):\n" + command([binary, "log"], env, contains=(
            "one number, two contacts: writes=1, the second told ok=0, told conflict=1",
            "two tabs, two more contacts: writes=3, 53-bit numbers answered whole=1")).strip())
        print("C13 refused settings (fixed):\n" + command([binary, "set"], env, contains=(
            "view only: queued=0 err=1 state again=1", "control at the radio: queued=0 err=1 state again=1",
            "frequency locked: queued=0 err=1 state again=1", "out of range: queued=0 err=1 state again=1",
            "a mode this radio has not: queued=0 err=1 state again=1", "GUI queue full: queued=0 err=1 state again=1",
            "the queue-full refusal: err vol: the radio is busy, try again",
            "no such setting: queued=0 err=1 state again=1", "accepted: queued=1 err=0 state again=0")).strip())
        print("C02/C03/C13 (26 October audit): the remote's checks matched the fixes")
        print("#58 the pairing code's waits:\n" + command([binary, "pair"], env, contains=(
            "a code: shown=2, the same code asked again 10 s later=1",
            "asked at once after a burned code: err pairing paused: a new code in 60 s",
            "burned codes, then the wait for a new one in s: 60 120 240 480 960 1920 3600 3600",
            "Pairing paused 60 min: three wrong codes",
            "asked at the radio: a code at once=1, burned again: paused 1 min, not an hour=1",
            "the right code: paired=1; a guess with no code shown counted=0")).strip())
        print("#58 SHA-256 (the standard's examples, the padding's edges):\n" + command([binary, "sha"], env, contains=(
            "sha256(0 bytes) = e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
            "sha256(3 bytes) = ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
            "sha256(56 bytes) = 248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
            "sha256(55 bytes) = 72fa96f64bf2dd082aafb08cf80ed17f5b3d2c6cd527c4b138b69506f5e5c173",
            "sha256(56 bytes) = 67e4026bfbe6f1cd3f40518f324bcdf4426ae00faf5a0cddeae67a0e60ecf665",
            "sha256(64 bytes) = a8ae6e6ee929abea3afcfc5258c8ccd6f85273e0d4626d26c7279f3250f77c8e",
            "sha256(1000000 bytes) = cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
            "same=1, differs in the last byte=0")).strip())
        print("#85 TUNE for an external tuner from the Panel, a lease:\n" + command([binary, "tune"], env, contains=(
            "the stalled page's tune stopped by the radio: 1, the page told: 1, as the page gone: 1",
            "late renewals of the ended tune started one: 0",
            "a new press started one: 1, still on after its renewals: 1",
            "tune 0 stopped it: 1, as asked, not as the page gone: 1",
            "a viewer: err view only; no TX: err this session may not transmit; control at the radio: 1; "
            "the radio on the air: 1, queued=0; tunes started=0",
            "the page told: 1",
            "a tune started after the page let go: 0",
            "the radio's tune kept by the leases: 1, by a viewer's tune 0: 1, stopped by the page's tune 0: 1")).strip())
        print("#58 a browser over Tailscale Funnel:\n" + command([binary, "funnel"], env, contains=(
            "over Funnel: pair? and pair refused=1, a code shown=0, tries counted=0",
            "over Funnel, a wrong key: closed=1, counted=1; on the LAN: closed=0, watching=1")).strip())
        print("#58 Use away from home:\n" + command([binary, "away"], env, contains=(
            'away: answered with a key=1, its session "Kitchen phone (away)" operate tx=1',
            "away again: a new key=1, the one before gone=1, sessions 3 -> 3",
            "the admin's away key: admin",
            "from the internet: err an away link is made at home",
            "unpaired: err pair this browser first",
            "with its away key at home: err this browser has its away link already",
            'two browsers named alike for 24 characters: "Club station field lapto (away)", both away keys good=1',
            "the first one asks again: its own replaced=1, the other's kept=1",
            "a file from before the home column: 2 sessions, its away key replaced=1, the new one knows its browser=1",
            "revoked at home and paired again: its away key from before replaced=1, sessions 2")).strip())
        print("#58 session tokens kept hashed:\n" + command([binary, "tokens"], env, contains=(
            "a file from before: 2 sessions loaded, the tokens in the file now=0",
            "3eb1bd439947eb762998e566ccc2e099c791118b2f40579cc4f7da2b5061b7f9\tShack PC\t2\t1",
            "4ba68aa8767bde72e8c798ee82d1275291cea73e72ad74d35ecf48e41386eb82\tKitchen phone\t1\t1",
            "the phone paired before the update: operates",
            "its token with the last digit changed: err unknown session",
            "read again: 2 sessions, the PC paired before: admin",
            "a new pairing: token handed out=1, in the file=0, its hash in the file=1")).strip())


@check("remote-clients", "#46 two browsers with two tabs, a page gone with jobs queued, refused commands")
def remote_clients():
    with workspace() as (work, env):
        binary = remote_harness(work, env)
        print("a page gone with its commands queued:\n" + command([binary, "close"], env, contains=(
            "its TUNE queued as the page goes: queued=1, started=0",
            "another page in its place before the GUI thread got to it: started=0",
            "a tune on the air: on=1, stopped=1, as the page gone=1, control free=1",
            "its PTT held: keyed=1, let go at once=1, times=1, control free=1",
            "its QSO queued: the other tab told pending=1, then ok=1, the page gone told nothing=1, writes=1",
            "the page opened again, it asks and sends it again: ok=1, writes=1")).strip())
        print("two browsers with two tabs each:\n" + command([binary, "tabs"], env, contains=(
            "each browser's QSO 1, one written, one refused: Shack PC's tabs told ok=1 1, Kitchen phone's told no=1 1, writes=1",
            "its other tab refused=3 of 3, the other browser=1 of 1: key downs=1, queued=0",
            "the others let go, take control and close: still keyed=1, in control=1, told busy=1",
            "a TUNE of its own, the others' tune 0 and a close: still on=1",
            "control released, the other browser transmits, Shack PC closes: keyed=1, in control=1")).strip())
        print("letters beyond ASCII in a QSO:\n" + command([binary, "unicode"], env, contains=(
            "as sent=1, sent again and asked about: ok=1, writes=1",
            "one letter different, the same number: conflict=1, writes=1",
            "under a number of its own: as sent=1, writes=2")).strip())
        print("refused commands:\n" + command([binary, "refused"], env, contains=(
            "a browser that only watches, an operator's admin commands: refused 18 of 18",
            "control at the radio: refused 9 of 9", "no such command: refused 3 of 3",
            "refused 3 of 3; with room again, the same QSO refused=1, the tune's renewal starts=0",
            "a new try of each: logged=1, writes=1, tune starts=1")).strip())


@check("field-ref-busy", "#46 a reference from the browser with no room in the GUI thread's queue",
       known="a reference with no room for it: told as sent, and lost")
def field_ref_busy():
    with workspace() as (work, env):
        print(command([remote_harness(work, env), "busy"], env).strip())


@check("ft8-worker", "C04 the FT8 decoder's thread let go before it runs, started twice, stopped twice")
def ft8_worker():
    with workspace() as (work, env):
        binary = work / "ft8-worker"
        build([*CC, *cflags, *san, HERE / "ft8-worker.c", *gc, "-pthread", "-lm", "-o", binary], env)
        print(command([binary], env, contains=(
            "let go before its first instruction: made=1 joined=1, left behind=0",
            "started twice: 0 then -1, made=1 joined=1",
            "stopped twice and started again: 0, made=2 joined=2",
            "no thread to be had: -1, joined=0; tried again: 0, made=1 joined=1",
            "running: made=1 joined=1, called the window after its join=0, left behind=0")).strip())


@check("ft8-window", "C05/C06 the FT8 window closed with rows queued, a QSO saved while the sequence is reset")
def ft8_window():
    with workspace() as (work, env):
        (work / "ft8_window_types.inc").write_text(
            taken("ft8_window.c", "row_job_t", "ui_job_t", "done_qso_t", "saved_job_t", "wf_row_t"))
        (work / "ft8_window_code.inc").write_text(
            taken("ft8_window.c", "row_apply", "row_post", "gui_post", "ui_apply", "ui_post", "save_qso_apply", "save_qso",
                  "qso_completed", "qso_lock", "qso_unlock", "decoder_stop", "wf_row_add", "cmp_float", "on_psd"))
        build([*CXX, "-std=c++20", *common, *san, "-c", "src/scheduler.cpp", "-o", work / "scheduler.o"], env)
        build([*CC, *cflags, *san, "-I" + str(work), "-c", HERE / "ft8-window.c", "-o", work / "ft8-window.o"], env)
        binary = work / "ft8-window"
        build([*CXX, *san, work / "ft8-window.o", work / "scheduler.o", *gc, "-pthread", "-lm", "-o", binary], env)
        print(command([binary], env, contains=(
            "open: list=1 waterfall=1 page=1 cursor=1, into a closed window=0, memory held=0",
            "closed with jobs queued, more from the decoder's last turn: list=0 waterfall=0 page=0 cursor=0, "
            "into a closed window=0, memory held=0",
            "closed and opened again before the GUI ran them: list=0 waterfall=0 page=0 cursor=0, "
            "into a closed window=0, memory held=0",
            "the new window's own: list=1 waterfall=1 page=1 cursor=1, into a closed window=0, memory held=0",
            "the queue full (64 jobs): the row taken=0, memory held=0",
            "a QSO completed, the sequence reset while it is logged: ADIF=1 database=1 UDP=1, the sequence locked "
            "meanwhile=0, DL1ABC JO31 sent -12 rcvd -7 on 14.0755 MHz",
            "the day's log, from the GUI: 1",
            "a QSO from the decoder's last turn, the window closed: ADIF=1 database=1 UDP=1 day's log=1, "
            "into a closed window=0")).strip())


def log_unicode(work, env):
    (work / "parse_log_text.inc").write_text(taken("dialog_field.c", "parse_log_text"))
    binary = work / "log-unicode"
    build([*CC, *cflags, *san, "-I" + str(work), HERE / "log-unicode.c", "src/field/flog.c", *gc, "-o", binary], env)
    return binary


@check("log-unicode", "#46 letters beyond ASCII from the browser into the day's ADIF log")
def log_unicode_whole():
    with workspace() as (work, env):
        print(command([log_unicode(work, env), "whole", work / "day.adi"], env, contains=(
            "in the log as sent: name=1 QTH=1 country=1 comment=1; the radio reads 2 QSOs, the one after it OK1CCC",)).strip())


@check("log-unicode-long", "#46 such letters in a field longer than the radio keeps", known=", cut inside a letter")
def log_unicode_long():
    with workspace() as (work, env):
        print(command([log_unicode(work, env), "long"], env).strip())


@check("unkey", "B01 a TCI unkey after the radio's own input")
def unkey():
    with workspace() as (work, env):
        build([sys.executable, HERE / "make-unkey-harness.py"], env)
        binary = work / "unkey"
        build([*CC, *cflags, "-I" + str(work), work / "unkey-ownership.c",
               work / "control_owner.c", "-pthread", "-o", binary], env)
        print("B01 TCI unkey (fixed):\n" + command([binary], env,
              contains=("after local input and explicit unkey: keyed=0, tx_session_end_calls=1",
                        "after listen-only and explicit unkey: keyed=0, tx_session_end_calls=2",
                        "after listen-only and its CW's unkey: keyed=0, tx_session_end_calls=3")).strip())


@check("log-receipts", "B07 the receipts of the browsers' QSOs")
def log_receipts():
    with workspace() as (work, env):
        build([sys.executable, HERE / "make-log-harness.py"], env)
        binary = work / "log-identities"
        build([*CC, *cflags, work / "log-identities.c", "-pthread", "-o", binary], env)
        print("B07 log receipts (fixed):\n" + command([binary], env,
              contains=("browser 0: logged 1 ok", "browser 1: logged 1 unknown", "writes=2")).strip())


@check("settings", "B11/B12, #91, #104, #137, #168 the VFOs, bands, filters and a transverter's power as kept")
def settings():
    with workspace() as (work, env):
        # The GUI's band query (src/cfg/db.cpp) has a FULL OUTER JOIN: with an older SQLite no settings are read at all
        (work / "sqlite.c").write_text("#include <sqlite3.h>\n#if SQLITE_VERSION_NUMBER < 3039000\n"
                                       "#error the settings need SQLite 3.39 or later\n#endif\n")
        build([*CC, "-fsyntax-only", work / "sqlite.c"], env)
        cfg = []
        for source in ("settings_manager.cpp", "subject.cpp", "pending_writes.cpp", "storage_policy.cpp",
                       "db.cpp", "smeter_att.c", "kbd_devices.c", "apps_list.c", "lo_offset.c"):
            compiler = [*CXX, "-std=c++20", *common] if source.endswith(".cpp") else [*CC, *cflags]
            obj = work / (source + ".o")
            build([*compiler, "-c", "src/cfg/" + source, "-o", obj], env)
            cfg.append(obj)
        for source, markers in (
            ("vfo.cpp", ("after B=7100000: band=7 A=14100000 B=7100000 mode=2", "persisted B=7100000",
                         "after toggle: band=4 A=14100000 B=7100000 vfo=1",
                         "indep, band key: band=9 A=21000000 B=7030000",
                         "indep, VFO key: band=3 A=21000000 B=7030000 vfo=1",
                         "indep, restart: band=3 vfo=1 A=21000000 B=7030000",
                         "indep, band key into split: band=9 A=21000000 B=21010000 split=1",
                         # Issue #137: B on a band it has nothing saved on, where A has that band
                         "#137 band key, B on 30m the first time: band=5 B=10123990 mode=4 dial=5",
                         "#137 VFO key from A on 6m: band=5 B=10123990 mode=4",
                         "#137 A tuned on 30m meanwhile: band=5 B=10123990",
                         "#137 restart: band=5 vfo=1 B=10123990 mode=4")),
            ("settings-rollback.cpp", ("after rollback and retry volume=42 memory=42",)),
            # Issue #104: a transverter's TX power limit and PWR under it
            ("xvtr-power.cpp", ("old settings: limit 1=0 2=0, at 145.5 MHz 0 W", "12 W asked: 10 W",
                                "limits: 1=0.5 2=0.1",
                                "cap: 2 m=0.5 20 m=0 20 m split to 2 m=0.5 2 m split to 20 m=0.5 "
                                "2 m split to 70 cm=0.1 above the range=0",
                                "transverter 1 off: 2 m=0",
                                "onto 2 m: held pwr=0.5 held=10 top=0.5",
                                "10 W set on 2 m (the knob, the Panel, TCI, CAT): pwr=0.5",
                                "turned down to 0.2 W, off 2 m: restored pwr=10 held=0 top=10",
                                "0.3 W onto 2 m: same pwr=0.3 held=0 top=0.5",
                                "0.3 W off 2 m: same pwr=0.3 held=0 top=10",
                                "onto 2 m at 0.5 W: held pwr=0.5 held=10 top=0.5",
                                "back on 70 cm: held pwr=1 held=10 top=1",
                                "turned down to 0.3 W, onto 2 m: same pwr=0.3 held=10 top=0.5",
                                "off both: restored pwr=10 held=0 top=10",
                                "Settings, Off to 0.1 W: held pwr=0.1 held=0.8 top=0.1", "0.2 W: held pwr=0.2 held=0.8",
                                "1.0 W: held pwr=0.8 held=0.8 top=1", "down to 0.4 W: held pwr=0.4 held=0.8",
                                "Off, on 2 m still: same pwr=0.4 held=0.8 top=10",
                                "then off 2 m: restored pwr=0.8 held=0 top=10",
                                "restart: limit 1=0.5 2=1 pwr=0.5 held=10 row pwr_max=5",
                                "restart, off 2 m: restored pwr=10 held=0 top=10",
                                "on battery, off 2 m: restored pwr=5 held=0 top=5")),
        ):
            binary = work / Path(source).stem
            build([*CXX, "-std=c++20", *common, HERE / source, *cfg, *gc,
                   "-pthread", "-lsqlite3", "-o", binary], env)
            print(source + ":\n" + command([binary], env, contains=markers).strip())

        # Issue #91: the Panel's Filter pop-up against the radio's filter rules: the production SettingsManager
        # with the remote server's own P_FILTER case, as src/remote_server.c has it
        server = (REPO / "src/remote_server.c").read_text()
        start = server.index("        case P_FILTER:")
        (work / "panel_filter.inc").write_text(server[start:server.index("        case P_ATU:", start)])
        binary = work / "filter-rules"
        build([*CXX, "-std=c++20", *common, "-I" + str(work), HERE / "filter-rules.cpp", *cfg,
               "src/cfg/computed_api.cpp", *gc, "-pthread", "-lsqlite3", "-o", binary], env)
        print("#91 the Panel's filter presets and edges, as the radio keeps them:\n" + command(
            ["node", HERE / "panel-filter.js", binary], env, contains=("filter cases as they should be",)).strip())

        # Issue #168: the browser's band keys (the remote server's own P_BAND case) and the radio's (band_step in
        # src/screen_main.c) on the production SettingsManager and cfg_band_load_next
        start = server.index("        case P_BAND:")
        screen = (REPO / "src/screen_main.c").read_text()
        step = screen.index("static void band_step(bool up) {")
        (work / "band_keys.inc").write_text(
            "static void panel_band(const pcmd_t *p) {\n    switch (p->id) {\n"
            + server[start:server.index("        case P_VFO:", start)] + "    }\n}\n\n"
            + screen[step:screen.index("\n}\n", step) + 3])
        build([*CC, *cflags, "-c", "src/cfg/ham_bands.c", "-o", work / "ham_bands.o"], env)
        build([*CC, *cflags, "-c", "src/cfg/tx_ranges.c", "-o", work / "tx_ranges.o"], env)   # the TX ranges (#247)
        binary = work / "band-keys"
        build([*CXX, "-std=c++20", *common, "-I" + str(work), HERE / "band-keys.cpp", *cfg,
               "src/cfg/settings_manager_api.cpp", work / "ham_bands.o", work / "tx_ranges.o", *gc, "-pthread",
               "-lsqlite3", "-o", binary], env)
        every_band = "80m, 60m, 40m CW, 40m SSB, 30m, 20m CW, 20m SSB, 17m, 15m, 12m, CB A, CB B, CB C, CB D, 10m, 6m"
        every_band_down = ", ".join(every_band.split(", ")[-2::-1]) + ", 160m"
        print("#168 the band keys from the browser and on the radio:\n" + command([binary], env, contains=(
            "new radio, the Panel's BAND up from 160m: " + every_band + "; the dial outside the band chosen: 0",
            "new radio, the Panel's BAND down from 6m: " + every_band_down + "; the dial outside the band chosen: 0",
            "#168 Independent VFOs, the VFO key to B on 30m: B on 160m; the Panel's BAND up: " + every_band
            + "; down: " + every_band_down + "; the dial outside the band chosen: 0",
            "#168 the Panel's BAND up from 30m: 20m CW, 20m SSB, 17m, 15m, 12m, CB A, CB B, CB C, CB D, 10m, 6m, 6m, "
            "6m, 6m, 6m; the dial outside the band chosen: 0",
            "#168 the Panel's BAND down from 6m: 10m, CB D, CB C, CB B, CB A, 12m, 15m, 17m, 20m SSB, 20m CW, 30m, "
            "40m SSB, 40m CW, 60m, 80m; the dial outside the band chosen: 0",
            "#168 the radio's BAND keys as the Panel's: same=1",
            "#168 40m SSB tuned to 7.100, away and back: 7100000 on 40m SSB; 20m SSB: 14100000",
            "#168 CAT's VFO A on 14.200 while B was in use on 40m SSB, then A: 20m SSB; the Panel's BAND down: "
            "20m CW, 30m, 40m SSB on 7040000; the dial outside the band chosen: 0",
            "#168 VFO B in use, the Panel's BAND up from 30m: same as on A=1; the dial outside the band chosen: 0",
            "locked: 20m SSB state again=1",
            "REV with a TX shift on 10m, away and back: vfo=1 B=30000000 A=29500000 band=10m")).strip())


@check("adif-frequency", "B03 a frequency in the day's log")
def adif_frequency():
    with workspace() as (work, env):
        binary = work / "adif-frequency"
        build([*CC, *cflags, *san, HERE / "adif-frequency.c", "src/field/flog.c", *gc, "-o", binary], env)
        command([binary], env)
        print("B03 (fixed): the ADIF formatter writes 145.5 MHz within its buffer (since #174 the day's log's)")


@check("ws-handshake", "C08, #58, #105 which pages may open a WebSocket")
def ws_handshake():
    with workspace() as (work, env):
        binary = work / "ws-handshake"
        build([*CC, *cflags, *san, HERE / "ws-handshake.c", *gc, "-o", binary], env)
        print("C08 WebSocket names (26 October audit, fixed), Tailscale Funnel's requests (#58), the radio's own "
              "names (#105), Pat's mailbox (port 8080) refused on the radio (#105 review) and the https page's "
              "sockets on its own port (#58):\n" + command(
            [binary], env, contains=("63 of 63 cases as they should be",)).strip())
        binary = work / "ws-handshake-pc"
        build([*CC, *cflags, *san, "-DHOST_BUILD", HERE / "ws-handshake.c", *gc, "-o", binary], env)
        print("The same on the PC build, whose web configurator is on port 8080:\n" + command(
            [binary], env, contains=("58 of 58 cases as they should be",)).strip())


@check("freq-lock", "#111 the frequency lock and an app's hold")
def freq_lock():
    with workspace() as (work, env):
        screen = (REPO / "src/screen_main.c").read_text()

        # Issue #111: the user's frequency lock and an app's hold, cut out of screen_main.c: from the end of
        # cw_mode() to the end of toggle_freq_lock(), and main_screen_lock_freq() to main_screen_freq_locked()
        def end_of(function):
            b = screen.index("{", screen.index(function)) + 1
            level = 1
            while level:
                level += (screen[b] == "{") - (screen[b] == "}")
                b += 1
            return b

        (work / "freq_lock_cut.c").write_text(
            "#include <stdbool.h>\n#include <stdint.h>\n"
            "typedef struct SubjectInt SubjectInt;\n"
            "int32_t subject_i_get(SubjectInt *s);\nvoid subject_i_set(SubjectInt *s, int32_t v);\n"
            "void freq_strip_set_lock(bool user_lock);\nvoid info_lock_mode(bool lock);\n"
            '#include "dial_lock.h"\n'
            "typedef void Subject;\nstatic SubjectInt *freq_lock;\nstatic dial_lock_t dial;\nstatic int cfg_dial_lock;\n"
            "#define cparam_i_get(p) (p)\n#define cparam_i_set(p, v) ((p) = (v), on_dial_lock(0, 0))\n"
            "static bool band_lock, mode_lock, ab_lock;\n" +
            screen[end_of("static bool cw_mode("):end_of("toggle_freq_lock(void) {")] + "\n" +
            screen[screen.index("void main_screen_lock_freq("):end_of("bool main_screen_freq_locked(")] + "\n"
            "void lock_key(void) { toggle_freq_lock(); }\n"
            "void lock_init(SubjectInt *s) { freq_lock = s; }\n")
        binary = work / "freq-lock"
        build([*CC, *cflags, *san, HERE / "freq-lock.c", work / "freq_lock_cut.c", "-o", binary], env)
        print("#111 the user's frequency lock and an app's hold:\n" + command([binary], env, contains=(
            "FT8 closed, the lock set before it: locked 1, user's lock 1, LOCK shown 1",
            "FT8 opened, no lock: locked 1, user's lock 0, LOCK shown 0",
            "the Panel's LOCK off, FT8 open: locked 1, user's lock 0, LOCK shown 0",
            "JS8 closed: locked 1, user's lock 1, LOCK shown 1",
            "16 of 16 cases as they should be")).strip())


@check("bat-cap", "#49 the battery % shown")
def bat_cap():
    with workspace() as (work, env):
        # Issue #49: the battery % shown, the base's or the voltage's; down at the steep end of the curve the
        # voltage's stays, where it met a base stuck at 0 % and gave 0 % with half an hour still in the pack,
        # and is taken there for a base at 0 % from the start (the radio switched on at 7.3 V); #160: back up 0.1 V
        # only after a minute, so 9 % stays on the 7.3/7.2 V step
        binary = work / "bat-cap"
        build([*CC, *cflags, *san, HERE / "bat-cap.c", "src/bat_watch.c", *gc, "-o", binary], env)
        print("#49 the battery % shown:\n" + command([binary], env, contains=(
            "base at 0-3 %: 8.2 V 98, 8.1 V 94, 8.0 V 88, 7.9 V 84, 7.8 V 80, 7.7 V 73, 7.6 V 65, 7.5 V 56, 7.4 V 42, "
            "7.3 V 24, 7.2 V 9, 7.3 V 9, 7.2 V 9, 7.1 V 3, 7.0 V 1, 6.9 V 1, 6.8 V 0, 6.5 V 0\n",
            "base too high: 7.8 V 91, 7.7 V 90, 7.6 V 88, 7.5 V 86, 7.4 V 80, 7.3 V 78, 7.2 V 72, 7.1 V 71, 7.0 V 70, "
            "6.8 V 70, 6.6 V 51, 6.5 V 0\n",
            "base that counts right: 8.3 V 100, 8.2 V 97, 8.0 V 90, 7.8 V 78, 7.6 V 63, 7.4 V 45, 7.3 V 26, 7.2 V 12, "
            "7.1 V 4, 6.9 V 1, 6.5 V 0\n",
            "base at 15 %: 7.5 V 56, 7.4 V 42, 7.3 V 24, 7.2 V 15, 7.1 V 15, 6.9 V 15\n",
            "base at 0 % from 7.3 V: 7.3 V 24, 7.2 V 9, 7.3 V 9, 7.2 V 9, 7.1 V 3, 7.0 V 1, 6.8 V 0\n",
            "base that counts right from 7.3 V: 7.3 V 26, 7.2 V 12, 7.2 V 5, 7.1 V 3, 6.9 V 1, 6.8 V 0, 6.5 V 0\n",
            "base back after a charge: 8.1 V 94, 8.1 V 95, 8.0 V 90\n",
            "base back at 7.4 V: 7.5 V 56, 7.4 V 42, 7.4 V 35, 7.3 V 22\n")).strip())


@check("bat-est", "#108 the time to full")
def bat_est():
    with workspace() as (work, env):
        # Issue #108: on external power, battery_log.csv rows replayed through bat_est.c one by one; with the charger
        # off the plug from the first row (it was the lightning sign and a time to full for a minute), a flag that
        # comes one row late keeps its time to full from the second, at 90 % and more too, and two rows late there
        # from the third (the end of a charge does not count the row a stretch starts with)
        binary = work / "bat-est"
        build([*CC, *cflags, *san, HERE / "bat-est.c", "src/bat_est.c", *gc, "-o", binary], env)
        print("#108 the time to full on the supply:\n" + command([binary], env, contains=(
            "Charger Off at 60 %: 60 % plug, 60 % plug, 60 % plug, 60 % plug, 60 % plug\n",
            "Charger Off at 92 %: 92 % plug, 92 % plug, 92 % plug, 92 % plug, 92 % plug\n",
            "charging from 60 %: 60 % bolt ~6h31, 60 % bolt ~6h31, 61 % bolt ~6h16, 61 % bolt ~6h16, 62 % bolt ~6h01\n",
            "charging from 86 %, the flag one row late: 86 % plug, 87 % bolt ~1h44, 87 % bolt ~1h44, 87 % bolt ~1h44, "
            "88 % bolt ~1h37\n",
            "charging from 92 %, the flag one row late: 92 % plug, 92 % bolt ~1h06, 93 % bolt ~0h57, 93 % bolt ~0h57, "
            "94 % bolt ~0h49\n",
            "charging from 92 %, the flag two rows late: 92 % plug, 92 % plug, 92 % bolt ~1h06, 93 % bolt ~0h57, "
            "93 % bolt ~0h57\n",
            "charging at 70 %, the flag off for a row: 70 % bolt ~4h03, 70 % bolt ~4h03, 71 % bolt ~3h54, "
            "71 % bolt ~3h54, 71 % bolt ~3h54\n",
            "charged to 97 %: 96 % bolt ~0h33, 97 % bolt ~0h25, 97 % plug, 97 % plug, 97 % plug, 97 % plug\n")).strip())


@check("boot-picture", "#101 the boot picture")
def boot_picture():
    with workspace() as (work, env):
        # Issue #101: bootanim/bootanim.c on the PC for each radio, its framebuffer a file and the radio's libraries
        # stand-ins (bootanim-host.c): the owner's boot picture, and ours when that one can't be read
        include = work / "bootanim-include"
        for name in ("gpiod.h", "aether_radio/x6100_control/control.h", "aether_radio/x6200_control/control.h"):
            (include / name).parent.mkdir(parents=True, exist_ok=True)
            (include / name).write_text('#include "bootanim-stubs.h"\n')
        wraps = ",".join("--wrap=" + f for f in ("open", "ioctl", "access", "usleep", "clock_gettime",
                                                 "png_image_begin_read_from_file", "sqlite3_open_v2"))
        animations = []
        for board, flags in (("x6100", []), ("x6200", ["-DBOARD_X6200"])):
            animations.append(work / ("bootanim-" + board))
            build([*CC, *cflags, *flags, "-U_FORTIFY_SOURCE", "-I" + str(include), "-I" + str(HERE),
                   '-DBOOT_SOFTWARE="audit"', '-DBASE_SEEN="/dev/null"', "bootanim/bootanim.c", "bootanim/boot_call.c",
                   "src/boot_cw.c", "src/cw_decoder/morse_code.c", HERE / "bootanim-host.c",
                   "-Wl," + wraps, "-lpng", "-lsqlite3", "-lasound",
                   "-lm", "-pthread", "-o", animations[-1]], env)
        print("#101 the boot picture:\n" + command([sys.executable, HERE / "boot_picture_checks.py", *animations], env,
              contains=("The boot picture (#101): 76 of 76 cases as they should be",)).strip())


@check("adif-input", "B04 an ADIF file cut short")
def adif_input():
    with workspace() as (work, env):
        fixture = work / "truncated.adi"
        fixture.write_bytes(b"<CALL:5")
        binary = work / "adif-input"
        build([*CC, *cflags, *san, HERE / "adif-input.c", HERE / "guard-malloc.c",
               "src/adif.c", *gc, "-Wl,--wrap=malloc", "-Wl,--wrap=free", "-o", binary], env)
        command([binary, fixture], env, contains=("records=0",))
        print("B04 (fixed): a file ending in a length's digits is read within its bytes")


@check("field-input", "B06 a record of the day's log cut short")
def field_input():
    with workspace() as (work, env):
        fixture = work / "truncated.adi"
        fixture.write_bytes(b"<eor>" + b" " * 1009 + b"<CALL:15>")
        binary = work / "field-input"
        build([*CC, *cflags, *san, HERE / "field-input.c", "src/field/flog.c", *gc,
               "-o", binary], env)
        command([binary, fixture], env, contains=("records=0",))
        print("B06 (fixed): the Field Ops reader skips a record whose field runs past it")


@check("qso-mode", "#92 the mode of a QSO logged by hand")
def qso_mode():
    with workspace() as (work, env):
        # Issue #92: the mode of a QSO logged by hand, the app open naming it; no FT8 in USB-D without one
        binary = work / "qso-mode"
        build([*CC, *cflags, *san, HERE / "qso-mode.c", "src/field/flog.c", *gc, "-o", binary], env)
        print("#92 the mode of a QSO logged by hand:\n" + command([binary], env, contains=(
            "PSK31, USB-D, 14070.000 kHz: PSK31", "PSK31, USB-D, 14074.500 kHz: PSK31",
            "Olivia, USB-D, 14071.000 kHz: OLIVIA", "JTTY, USB-D, 14090.000 kHz: JTTY",
            "RTTY, LSB-D, 14080.000 kHz: RTTY", "RTTY, CW, 14080.000 kHz: CW", "no app, USB-D, 14074.000 kHz: FT8",
            "no app, USB-D, 14070.000 kHz: (no mode)", "no app, USB, 14200.000 kHz: SSB",
            "record of PSK31: MODE PSK SUBMODE PSK31", "record of OLIVIA: MODE OLIVIA SUBMODE -",
            "record of JTTY: MODE MFSK SUBMODE JTTY", "record of RTTY: MODE RTTY SUBMODE -",
            "record of a QSO with no mode: MODE - SUBMODE -", "the log's header: <ADIF_VER:5>3.1.8 ",
            "read back: PSK31 PSK63 OLIVIA JTTY RTTY FT4 -", "36 of 36 cases as they should be")).strip())
        # The apps by the names the frequency strip gives them (screen_main.c's app_name, which
        # main_screen_digital_app returns): a name changed there would log the radio's mode instead
        strip = (REPO / "src/screen_main.c").read_text()
        strip = strip[strip.index("static const char *app_name("):]
        names = set(re.findall(r'"([^"]+)"', strip[:strip.index("\n}\n")]))
        names |= set(re.findall(r'"(FT[0-9])"', (REPO / "src/ft8/ft2.h").read_text()))   # ftx_protocol_name
        print("#92 the apps' names on the frequency strip, logged in USB-D:\n" + command(
            [binary, "app", *sorted(names)], env, contains=(
                "FT8 -> FT8", "FT4 -> FT4", "FT2 -> FT2", "JS8 -> JS8", "PSK31 -> PSK31", "PSK63 -> PSK63",
                "Olivia -> OLIVIA", "JTTY -> JTTY", "RTTY -> RTTY", "SSTV -> SSTV", "WSPR -> WSPR")).strip())


# ---- the tests in tools/ that need no more than the checks above and the packages the README names ----

TOOLS = """apps_hide audio_meter band_cache base_guard battery beacon boot_cw broadcast bt_button bt_dongle btcat
calling_marks card_space charger_step clock_sync cluster countries cpu_power ctcss cw_score cw_strip d3_colmajor
dial_lock digi_qso dsp_math eqsl field filter_shade freedv_report freq_form front_keys ft8_rows ft8_tiles ft8_udp
ham_bands i18n itu_region js8_board keyboard knob_press lo_offset load_meter maps mfk_rings multiboot olivia pa_bias
panel_stripes propagation remote_psd rigctl screen_idle smeter_att speech tailscale test_base textlog tune tx_ranges
txlevel update wavelog_cb wefax_plan wf3d wspr_hop wspr_tx x6200_ext_page zello""".split()
QUIET = ["cat_link", "wr12"]    # they measure times: run after the others, on a PC with nothing else to do


def tools_test(name):
    """make test of tools/NAME, on a copy of tools/ with the rest of the checkout linked beside it"""
    if name == "zello" and not find_library("opus"):    # half of its test passes without
        raise NotBuilt("libopus is not installed")
    with workspace() as (work, env):
        repo = work / "repo"
        repo.mkdir()
        shutil.copytree(REPO / "tools", repo / "tools", symlinks=True)
        for entry in REPO.iterdir():
            if entry.name not in ("tools", ".git"):
                (repo / entry.name).symlink_to(entry)
        (work / "tmp").mkdir()
        # make ends alike when a test fails and when it does not compile: the compilers leave a mark when they fail
        mark = work / "not-built"
        for tool, real in (("cc", CC), ("c++", CXX)):
            (work / tool).write_text(f'#!/bin/sh\n{shlex.join(real)} "$@" || {{ : > {shlex.quote(str(mark))}; exit 1; }}\n')
            (work / tool).chmod(0o755)
        env |= {"TMPDIR": str(work / "tmp"), "PYTHONDONTWRITEBYTECODE": "1"}
        make = ["make", "--no-print-directory", "-C", repo / "tools" / name, f"CC={work / 'cc'}", f"CXX={work / 'c++'}", "test"]
        try:
            output = command(make, env)
        except Failed as failure:
            if mark.exists() or MAKE_STALE.search(str(failure)):
                raise NotBuilt(failure) from None
            raise
        print(output.strip().splitlines()[-1])


for tool in TOOLS + QUIET:
    check("tools/" + tool, f"make -C tools/{tool} test")(partial(tools_test, tool))


@check("runner", "#46 this runner: a defect told apart from a harness that no longer builds")
def runner():
    with workspace() as (work, env):
        good, defect = "int main(void) { return 0; }\n", '#include <stdio.h>\nint main(void) { puts("the defect"); return 1; }\n'
        broken, lacks = "#error the defect\n", "print('the defect')\nnew_helper()\n"
        wrong = 0
        for what, source, known, want in (
                ("a program that does as it should", good, None, PASSED),
                ("one that does not", defect, None, FAILED),
                ("one that does not compile", broken, None, NOT_BUILT),
                ("a script that lacks a helper", lacks, None, NOT_BUILT),
                ("one whose function is gone", "code = {}\ncode['gone']()\n", None, NOT_BUILT),
                ("one whose program is not installed", "import subprocess\nsubprocess.run(['no-such-tool'])\n", None, NOT_BUILT),
                ("a known defect", defect, "the defect", KNOWN),
                ("one that fails in another way", defect, "another defect", FAILED),
                ("one that is gone", good, "the defect", FAILED),
                ("one whose harness does not compile", broken, "the defect", NOT_BUILT),
                ("one whose script lacks a helper", lacks, "the defect", NOT_BUILT)):
            def case():
                c = source.startswith(("int", "#"))
                file = work / ("case.c" if c else "case.py")
                file.write_text(source)
                if c:
                    build([*CC, file, "-o", work / "case"], env)
                command([work / "case"] if c else [sys.executable, file], env)
            state = outcome(case, known)[0]
            print(f"{what}: {state}")
            wrong += state != want
        for what, case, want in (
                ("a text not said", lambda: command(["echo", "one"], env, contains=("two",)), FAILED),
                ("a function gone from src/", lambda: taken("ft8_window.c", "no_such_function"), NOT_BUILT),
                ("a tool that is not installed", lambda: command([work / "no-such-tool"], env), NOT_BUILT)):
            state = outcome(case)[0]
            print(f"{what}: {state}")
            wrong += state != want
        if wrong:
            raise Failed(f"{wrong} not told as they should be")


# ---- the runner ----

def outcome(function, known=None):
    """How a check ends, and what it said"""
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        try:
            function()
            state = FAILED if known else PASSED
            if known:
                print("The defect on record is gone: take known= out of this check")
        except Failed as failure:
            state = KNOWN if known and known in str(failure) else FAILED
            print(failure)
        except NotBuilt as why:
            state = NOT_BUILT
            print(why)
        except Exception:       # the check's own steps: its place in the sources is gone, a tool is missing
            state = NOT_BUILT
            print(traceback.format_exc())
    return state, said.getvalue().strip()


def judged(name):
    _, function, known = CHECKS[name]
    return outcome(function, known)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", metavar="NAME", help="run only these checks")
    parser.add_argument("--list", action="store_true", help="name the checks and run none")
    parser.add_argument("--mic-only", action="store_true", help="run only the hand mics' checks")
    parser.add_argument("-j", "--jobs", type=int, default=min(8, len(os.sched_getaffinity(0))),
                        help="how many checks at the same time (%(default)s)")
    options = parser.parse_args()
    if options.list:
        for name, (what, _, known) in CHECKS.items():
            print(f"{name:22}{what}" + (" (known defect)" if known else ""))
        return 0
    names = options.names or (["mic-keys", "mic-screen"] if options.mic_only else list(CHECKS))
    if not set(names) <= set(CHECKS):
        parser.error("no such check: " + ", ".join(sorted(set(names) - set(CHECKS))) + " (--list names them)")
    if not (REPO / "lvgl/lvgl.h").exists():
        print("LVGL is not checked out: git submodule update --init lvgl")
        return 2

    states = {}
    quiet = [name for name in names if name.removeprefix("tools/") in QUIET]
    for batch in ([name for name in names if name not in quiet], quiet):
        with ProcessPoolExecutor(options.jobs) as pool:
            jobs = {pool.submit(judged, name): name for name in batch}
            for job in as_completed(jobs):
                name = jobs[job]
                states[name], said = job.result()
                print(f"==== {name}: {CHECKS[name][0]}\n{said}\n---- {name}: {states[name]}\n", flush=True)
    count = {state: [name for name in names if states[name] == state] for state in (PASSED, KNOWN, FAILED, NOT_BUILT)}
    for state, which in count.items():
        print(f"{len(which)} {state}" + ("" if state == PASSED or not which else ": " + ", ".join(which)))
    if count[FAILED] or count[NOT_BUILT]:
        return 1 if count[FAILED] else 2
    if set(names) == set(CHECKS):
        print("All reproduced findings and the selected original-fix checks matched the audits.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
