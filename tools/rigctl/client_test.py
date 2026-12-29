"""Run with make -C tools/rigctl [RIGCTL=/path/to/rigctl]. No radio or installed daemon needed."""

import socket
import subprocess
import sys


def control(host, key):
    host.stdin.write(key.encode())
    host.stdin.flush()
    return int(host.stdout.readline())


def expect(stream, command, *lines):
    stream.write((command + "\n").encode())
    for line in lines:
        actual = stream.readline()
        assert actual == (line + "\n").encode(), (command, line, actual)


def hamlib(address):
    # Read back on a new connection so a cached value in Hamlib cannot pass the test.
    def run(*commands):
        result = subprocess.run([sys.argv[1], "-m", "2", "-r", "%s:%d" % address, *commands],
                                capture_output=True, text=True, timeout=10)
        assert result.returncode == 0, result
        return result.stdout.strip().splitlines()

    subprocess.run([sys.argv[1], "-V"], check=True)
    assert run("f", "m") == ["7100000", "LSB", "2400"]
    run("F", "14074000", "M", "PKTUSB", "0")
    assert run("f", "m") == ["14074000", "PKTUSB", "2400"]
    # rigctl 4.5.5 exits successfully even for a rejected command.
    assert "set_ptt: error" in "\n".join(run("T", "1"))
    print("NET rigctl opened, set and read the dial and mode, and reported PTT refused")


def test(host):
    assert host.stdout.readline() == b"0\n"
    address = ("127.0.0.1", control(host, "+"))
    assert address[1] > 0
    if len(sys.argv) > 1:
        hamlib(address)
    else:
        with socket.create_connection(address, timeout=2) as raw, raw.makefile("rwb", buffering=0) as peer:
            expect(peer, "F 14074000\nM PKTUSB 0", "RPRT 0", "RPRT 0")
    with socket.create_connection(address, timeout=2) as sock, sock.makefile("rwb", buffering=0) as s:
        expect(s, r"\chk_vfo", "0")
        s.write(b"\\dump_state\n")
        dump = []
        while len(dump) < 64:
            line = s.readline().strip()
            assert line
            if line == b"done":
                break
            dump.append(line)
        assert dump[0] == b"1" and b"ptt_type=0" in dump
        assert dump[4:6] == [b"0 0 0 0 0 0 0"] * 2  # end RX followed by empty TX
        expect(s, "f\nm", "14074000", "PKTUSB", "2400")

        # A partial line cannot hold up another client. CRLF and pipelined commands.
        s.write(b"\\set_freq 7100")
        with socket.create_connection(address, timeout=2) as other, other.makefile("rwb", buffering=0) as peer:
            expect(peer, "f", "14074000")
            expect(peer, "q", "RPRT 0")
            assert peer.read(1) == b""
        expect(s, "500.6\r\n\\get_freq\nm", "RPRT 0", "7100501", "PKTUSB", "2400")
        for mode in ("PKTLSB", "LSB", "USB", "CW", "CWR", "AM", "FM"):
            expect(s, f"\\set_mode {mode} 500\n\\get_mode", "RPRT 0", mode, "2400")
        control(host, "6")
        for mode in ("SAM", "WFM", "USB"):
            expect(s, f"M {mode} -1\nm", "RPRT 0", mode, "2400")
        control(host, ".")
        for bad in ("F", "F nan", "F 0", "F 1e6", "F 999999999999999999999", "F 60000000",
                    "F 7200000 extra", "M USB", "M WFM 0", "M x 0", "M CW foo", "M CW 0 T 1"):
            expect(s, bad, "RPRT -1")
        for refused in ("T 1", "T 0", r"\set_ptt 1", "t", r"\get_ptt", "S 1 VFOB", "s", "I 14200000",
                        "X USB 0", "V VFOB", "L RFPOWER 1", "l STRENGTH", r"\set_func VOX 1",
                        "U TUNER 1", "B 1", "b CQ", r"\send_morse CQ", "w TX;", r"\set_powerstat 1"):
            expect(s, refused, "RPRT -11")

        # The extended protocol, as Hamlib 4.5.5's rigctld answers it. The first two lines are what Ham2K PoLo asks as it
        # connects and at every poll (#497): what is refused comes under its heading, or PoLo goes on asking
        expect(s, "+\\chk_vfo", "ChkVFO: 0")
        expect(s, "+f\n+m\n+l AF\n+s\n+t", "get_freq:", "Frequency: 7100501", "RPRT 0",
               "get_mode:", "Mode: USB", "Passband: 2400", "RPRT 0", "get_level: AF", "RPRT -11",
               "get_split_vfo:", "RPRT -11", "get_ptt:", "RPRT -11")
        expect(s, "+\\get_freq", "get_freq:", "Frequency: 7100501", "RPRT 0")
        expect(s, "+F 7100502\n+M CW 0", "set_freq: 7100502", "RPRT 0", "set_mode: CW 0", "RPRT 0")
        expect(s, "+F 7100501\n+M USB 0", "set_freq: 7100501", "RPRT 0", "set_mode: USB 0", "RPRT 0")
        expect(s, "+F nan\n+M USB", "set_freq: nan", "RPRT -1", "set_mode: USB", "RPRT -1")
        expect(s, "+T 1\n+y\n+\\dump_state", "set_ptt: 1", "RPRT -11", "RPRT -11", "dump_state:", "RPRT -11")
        expect(s, "+l " + "x" * 120, "get_level: " + "x" * 120, "RPRT -11")

        for hold in "tpadwc":  # TX, PTT, modem, player, Winlink, other remote
            control(host, hold)
            expect(s, "F 14200000\nM CW 0", "RPRT -9", "RPRT -9")
            expect(s, "+F 14200000", "set_freq: 14200000", "RPRT -9")
        for hold in "fbm":
            control(host, hold)
            expect(s, "F 14200000", "RPRT -9")
        expect(s, "M CW 0", "RPRT -9")
        control(host, ".")
        # The last two: what a web page can make a browser send
        for bad in (b"F 7200000\x00T 1\n", b"x" * 128 + b"F 7200000\n",
                    b"POST / HTTP/1.1\r\nHost: radio:4533\r\nContent-Type: text/plain\r\n\r\nF 7200000\nM CW 0\n",
                    b"GET /F%207200000 HTTP/1.1\r\n\r\nF 7200000\n"):
            with socket.create_connection(address, timeout=2) as other:
                other.sendall(bad)
                try:
                    assert other.recv(1) == b""
                except ConnectionResetError:
                    pass
        # All four places taken by clients that say nothing more. A new one is refused at first, and takes the place
        # of the longest silent one after the limit. Without a new one nobody is dropped.
        silent = [socket.create_connection(address, timeout=2) for _ in range(3)]
        for n, quiet in enumerate(silent):
            quiet.sendall(b"f\n")
            assert quiet.recv(64) == b"7100501\n"
        with socket.create_connection(address, timeout=2) as fifth:
            try:
                assert fifth.recv(1) == b""
            except ConnectionResetError:
                pass
        control(host, "z")
        expect(s, "f", "7100501")
        for quiet in silent[1:]:
            quiet.sendall(b"f\n")
            assert quiet.recv(64) == b"7100501\n"
        control(host, "z")
        for quiet in (s, *silent[1:]):
            write = quiet.write if quiet is s else quiet.sendall
            write(b"f\n")
            assert (quiet.readline() if quiet is s else quiet.recv(64)) == b"7100501\n"
        with socket.create_connection(address, timeout=2) as new, new.makefile("rwb", buffering=0) as peer:
            expect(peer, "f", "7100501")
            assert silent[0].recv(1) == b""
        for quiet in silent:
            quiet.close()
        expect(s, "f\nm", "7100501", "USB", "2400")
        assert control(host, "-") == 0
        assert s.read(1) == b""
    try:
        socket.create_connection(address, timeout=2).close()
    except ConnectionRefusedError:
        pass
    else:
        raise AssertionError("still listening after switch off")
    address = ("127.0.0.1", control(host, "+"))
    with socket.create_connection(address, timeout=2) as sock, sock.makefile("rwb", buffering=0) as s:
        expect(s, "f\nm", "7100501", "USB", "2400")
    assert control(host, "-") == 0
    print("Protocol, invalid requests, locks, multiple clients and switch off passed")


with subprocess.Popen(["build/rigctl_host"], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as host:
    try:
        test(host)
    finally:
        host.stdin.close()
        assert host.wait(timeout=3) == 0
