"""Two real Mercury Legacy modems, the GUI bridge and simulated audio. No Pat or RF."""
import fcntl
import os
import sys
import tempfile
import time

from winlink_modems_test import Procs, check, mercury_station, played, rig, text, wait_for


def run(tmp, procs, mercury):
    a, b = os.path.join(tmp, "air-a"), os.path.join(tmp, "air-b")
    tx, _, la = mercury_station(procs, tmp, "a", "N0AAA", 18300, mercury, a, b, aprs=True)
    rx, modem, lb = mercury_station(procs, tmp, "b", "N0BBB", 18310, mercury, b, a, aprs=True)
    try:
        for h in (tx, rx):
            check(wait_for(lambda: "APRS ready, XIT refused" in text(h["log"]), 15),
                  "APRS opened and refused a beacon with XIT")
        time.sleep(2)
        check(not played(tx) and not played(rx), "opening APRS keys neither radio")
        with open(tx["sock"] + ".lock", "a") as lock:
            try:
                fcntl.flock(lock, fcntl.LOCK_SH | fcntl.LOCK_NB)
            except BlockingIOError:
                pass
            else:
                raise AssertionError("Pat could start a session")
        check("RPRT -5" in rig(tx, "F 7100000"), "a QSY cannot move the beacon")
        open(tx["sock"] + ".tx", "w").close()
        check(wait_for(lambda: "APRS heard N0AAA-7 51.25000 -1.50000" in text(rx["log"]), 20),
              "one KISS AX.25 position over DATAC3 audio reached the other heard list")
        check(wait_for(lambda: len(played(tx)) == 1, 5) and "[stub] keyed" not in text(rx["log"]),
              "one transmission and no automatic reply")
        check("cmd=0x00 len=36 (listen-mode frame 126)" in text(la), "Mercury used standard AX.25 KISS")
        open(tx["sock"] + ".stop", "w").close()
        check(wait_for(lambda: "APRS stopped busy=0" in text(tx["log"]), 5),
              "leaving APRS after a beacon leaves no Winlink session")
        procs.stop(modem)
        check(wait_for(lambda: "APRS stopped" in text(rx["log"]), 5), "loss of Mercury ended APRS")
        with open(rx["sock"] + ".lock", "a") as lock:
            fcntl.flock(lock, fcntl.LOCK_SH | fcntl.LOCK_NB)
    except BaseException:
        for log in (tx["log"], rx["log"], la, lb):
            print(text(log)[-2600:])
        raise


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        procs = Procs()
        try:
            run(tmp, procs, sys.argv[1])
        finally:
            procs.stop_all()
