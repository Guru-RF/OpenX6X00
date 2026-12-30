#!/usr/bin/env python3
"""The actual headless modem against a disposable Winlink socket, receive only.
Run with make -C tools/winlink verityrf in a loopback-only network namespace.
"""
import os
import select
import socket
import struct
import sys
import tempfile

from winlink_test import load, read


def idle(root, binary):
    wl = load(root)
    os.makedirs(wl.RUN)
    os.makedirs(os.path.dirname(wl.VERITYRF))
    os.symlink(binary, wl.VERITYRF)
    modem = wl.Program("VerityRF", wl.VERITYRF_LOG)
    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as gui:
        gui.bind(wl.ARDOP_SOCK)
        gui.listen(1)
        gui.settimeout(5)
        wl.start_verityrf(modem, wl.wanted())
        try:
            with gui.accept()[0] as link:
                link.settimeout(2)
                assert link.recv(4096) == struct.pack("=cBHHH", b"H", 2, 2, 12000, 30)
                for _ in range(100):
                    link.sendall(struct.pack("=cBH", b"R", 0, 240) + bytes(480))
                    if select.select([link], [], [], 0.02)[0]:
                        raise AssertionError(f"Unexpected idle modem packet: {link.recv(4096)[:4]!r}")
                assert modem.alive()
                assert wl.listening(8300) and wl.listening(8301)
                assert not any(wl.listening(port) for port in (8100, 8320, 50001))
                # Loss of the GUI must drop the engine and its listeners.
            assert modem.proc.wait(timeout=5) != 0
            assert not wl.listening(8300)
        except BaseException:
            print(read(wl.VERITYRF_LOG), file=sys.stderr)
            raise
        finally:
            if modem.alive():
                wl.stop_modem(modem.proc)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as root:
        idle(root, os.path.abspath(sys.argv[1]))
    print("VerityRF idle OK")
