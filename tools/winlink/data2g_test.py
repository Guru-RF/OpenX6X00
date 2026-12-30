"""Outbound Pat session through the real Data2G engine and the host GUI bridge.
Run with 'make data2g PAT=...' inside tools/winlink. No RF, no peer or RX claim.
"""
import os
import socket
import sys
import tempfile
import time

from winlink_modems_test import (CALL_A, CALL_B, PLAY_RATE, Procs, check, host, pat_cmd, pat_env,
                                 peak_db, played, read_until, text, wait_for)


def exercise(procs, tmp, binary, pat):
    gui = host(procs, tmp, "data2g", 14553, os.path.join(tmp, "noise"))
    lock = os.path.join(tmp, "session.lock")
    log = os.path.join(tmp, "modem.log")
    modem = procs.start([binary, gui["sock"], lock], log)
    check(wait_for(lambda: "protocol 2, 8000 Hz" in text(gui["log"]), 5), "GUI accepted Data2G at 8 kHz")
    with socket.create_connection(("127.0.0.1", 8300), 3) as cmd:
        cmd.sendall(b"VERSION\rMYCALL N0AAA\rLISTEN OFF\rLISTEN ON\rCQFRAME N0AAA 500\rCONNECT N0AAA N0BBB\r")
        replies = read_until(cmd, lambda b: b"DISCONNECTED\r" in b, 5)
        check(b"VERSION Data2G" in replies and replies.count(b"WRONG\r") == 2 and b"DISCONNECTED\r" in replies,
              "no listening, CQ or CONNECT without Pat's session lock")
        time.sleep(1)
        check("[stub] keyed" not in text(gui["log"]), "no key at startup or setup")

    d = pat_env(tmp, "caller", CALL_A)
    argv, env = pat_cmd(pat, d, 8300, CALL_A, "connect", f"varahf:///{CALL_B}?p2p=true")
    env["OPENX6X00_SESSION_LOCK"] = lock
    client = procs.start(argv, os.path.join(tmp, "pat.log"), env)
    check(wait_for(lambda: played(gui), 25), "Pat's outbound Connect keyed and unkeyed the GUI")
    n, stopped = played(gui)[0]
    check(n > PLAY_RATE / 2 and not stopped and peak_db(gui) > -30, "audio played through the digital player")
    procs.stop(client)
    check(modem.poll() is None, "modem still running after Pat went away")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        procs = Procs()
        try:
            exercise(procs, tmp, *sys.argv[1:])
        except BaseException:
            for log in ("data2g-gui.log", "modem.log", "pat.log"):
                print(text(os.path.join(tmp, log))[-1600:])
            raise
        finally:
            procs.stop_all()
