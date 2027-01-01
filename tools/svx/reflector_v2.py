"""A stand-in for a reflector of protocol 2 on loopback: what it says is what SvxLink's own svxreflector 24.02 said
(tools/svxnode/recorded/reflector-24.02.txt, a closed lab network), with this login's challenge, client id and datagram
numbers in it. It looks at an auth key's answer as SvxLink does, and keeps every byte it is sent, for a test to look for
what should not be there.

Written from that recording and from SVXConnect-CLI's messages (MIT), not from SvxLink's source.

SPDX-License-Identifier: LGPL-2.1-or-later
Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
"""
import hashlib
import hmac
import os
import socket
import struct
import threading
import time

RECORDING = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "svxnode", "recorded",
                         "reflector-24.02.txt")
HEARTBEAT, PROTO_VER, DOWNGRADE, CHALLENGE, ANSWER, AUTH_OK, ERROR, CLIENT_CERT = 1, 5, 6, 10, 11, 12, 13, 18
SERVER_INFO, AUDIO, FLUSH, FLUSHED, TALKER_START, TALKER_STOP = 100, 101, 102, 103, 104, 105
SELECT_TG, TG_MONITOR, NODE_INFO = 106, 107, 111


def recorded(way):
    """The recorded messages one way, "from" the reflector or "to" it: (ms, "tcp" | "udp", bytes)"""
    out = []
    with open(RECORDING) as f:
        for line in f:
            if not line.startswith("#"):
                ms, kind, w, data = line.split()
                if w == way:
                    out.append((int(ms), kind, bytes.fromhex(data)))
    return out


def number(m):
    return struct.unpack_from(">H", m)[0]


def string(text):
    return struct.pack(">H", len(text)) + text.encode()


def digest(key, challenge):
    return hmac.new(key.encode(), challenge, hashlib.sha1).digest()


SAID = {number(m): m for _, kind, m in recorded("from") if kind == "tcp"}   # CHALLENGE, AUTH_OK, SERVER_INFO, ...
OVER = [(ms, m) for ms, kind, m in recorded("from") if kind == "udp" and number(m) == AUDIO]


class Reflector:
    """One node at a time, as a test has it. `does` is what it does other than SvxLink:
      "downgrade"  says it speaks 2.0 only, as 24.02 does to a node of protocol 3
      "no key"     AuthOk at once, without a challenge
      "asks twice" a second challenge instead of the AuthOk
      "silent"     takes the connection and only sends heartbeats"""

    def __init__(self, users, does="", challenge=None, host="127.0.0.1"):
        self.users, self.does, self.challenge, self.host = users, does, challenge, host
        self.connections = 0
        self.logins = []                # (callsign, challenge, answer, let in)
        self.tcp_in = []                # the node's messages, whole
        self.udp_in = []                # its datagrams: (client id, number, message as 0065 + length + Opus)
        self.raw = b""                  # every byte of both
        self.bad = []                   # what a real one would not take
        self.client_id = 55032          # the first login gets the recording's 55033
        self.node = None                # where its datagrams come from
        self.conn = None
        self.call = ""
        self.live = True
        self.lock = threading.Lock()
        for _ in range(50):             # the same port in TCP and UDP
            self.tcp = socket.create_server((host, 0))
            self.port = self.tcp.getsockname()[1]
            self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            try:
                self.udp.bind((host, self.port))
                break
            except OSError:
                self.tcp.close()
                self.udp.close()
        threading.Thread(target=self._accept, daemon=True).start()
        threading.Thread(target=self._datagrams, daemon=True).start()

    def close(self):
        self.live = False
        self.drop()
        for s in (self.tcp, self.udp):
            try:
                s.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            s.close()

    def drop(self):
        """The connection lost"""
        try:
            self.conn.shutdown(socket.SHUT_RDWR)
        except (OSError, AttributeError):
            pass

    # ---- what a test has it say

    def tell(self, m):
        with self.lock:
            self.conn.sendall(struct.pack(">I", len(m)) + m)

    def datagram(self, kind, body=b"", seq=None, client=None, sock=None):
        """To the node; with the next number, its client id and from the reflector's own port unless told otherwise"""
        with self.lock:
            if seq is None:
                seq = self.seq
                self.seq = (self.seq + 1) & 0xffff
            (sock or self.udp).sendto(struct.pack(">HHH", kind, self.client_id if client is None else client, seq) +
                                      body, self.node)

    def talker(self, start, tg=8, call="N0AAA-1"):
        self.tell(struct.pack(">HI", TALKER_START if start else TALKER_STOP, tg) + string(call))

    def over(self, tg=8, call="N0AAA-1"):
        """The recorded over, 1.2 s of 1100 Hz, at its pace"""
        self.talker(True, tg, call)
        start = time.monotonic() - OVER[0][0] / 1000
        for ms, m in OVER:
            time.sleep(max(0, start + ms / 1000 - time.monotonic()))
            self.datagram(AUDIO, m[6:])
        self.datagram(FLUSH)
        self.talker(False, tg, call)

    def audio(self):
        """The Opus packets the node sent"""
        return [m[4:] for _, _, m in list(self.udp_in) if number(m) == AUDIO]

    def messages(self, what):
        return [m for m in list(self.tcp_in) if number(m) == what]

    # ---- the wire

    def _read(self, conn, n):
        b = b""
        while len(b) < n:
            got = conn.recv(n - len(b))
            if not got:
                raise EOFError
            b += got
        self.raw += b
        return b

    def _message(self, conn):
        while True:
            n = struct.unpack(">I", self._read(conn, 4))[0]
            if not 2 <= n <= 65536:
                self.bad.append(f"a frame of {n} bytes")
                raise EOFError
            m = self._read(conn, n)
            self.tcp_in.append(m)
            if number(m) != HEARTBEAT:
                return m

    def _accept(self):
        while self.live:
            try:
                conn, _ = self.tcp.accept()
            except OSError:
                return
            self.conn = conn
            self.connections += 1
            self.node, self.call = None, ""
            try:
                self._serve(conn)
            except (EOFError, OSError):
                pass
            conn.close()

    def _serve(self, conn):
        m = self._message(conn)
        if number(m) != PROTO_VER or len(m) != 6:
            self.bad.append("the first message is not its protocol version")
            return
        version = struct.unpack(">HH", m[2:])
        if self.does == "downgrade" or version[0] > 2:
            self.tell(struct.pack(">HHH", DOWNGRADE, 2, 0))
            self._message(conn)          # the node has to go; if it logs in instead, that is in tcp_in
            return
        if self.does == "silent":
            while True:
                self.tell(struct.pack(">H", HEARTBEAT))
                time.sleep(0.5)
        if self.does == "no key":
            self.tell(SAID[AUTH_OK])
        else:
            if not self._ask(conn):
                return
            if self.does == "asks twice":
                self._ask(conn)
                return
            self.tell(SAID[AUTH_OK])
        self.client_id += 1
        self.seq, self.expected = 0, 0
        self.tell(SAID[SERVER_INFO][:4] + struct.pack(">H", self.client_id) + SAID[SERVER_INFO][6:])
        m = self._message(conn)
        if number(m) != NODE_INFO or number(m[2:]) != len(m) - 4:
            self.bad.append("the node's information is not one string")
            return
        while True:
            self._message(conn)

    def _ask(self, conn):
        """The challenge and what came of it: as SvxLink, one answer for a wrong key and an unknown callsign"""
        challenge = self.challenge or os.urandom(20)
        self.tell(SAID[CHALLENGE][:4] + challenge)
        m = self._message(conn)
        if number(m) != ANSWER:
            self.bad.append(f"message {number(m)} where the answer is due")
            return False
        n = number(m[2:])
        if len(m) != 6 + n + 20 or number(m[4 + n:]) != 20:
            self.bad.append("the answer is not a callsign and 20 bytes with their length")
            return False
        call, answer = m[4:4 + n].decode(), m[6 + n:]
        ok = call in self.users and hmac.compare_digest(answer, digest(self.users[call], challenge))
        self.logins.append((call, challenge, answer, ok))
        if not ok:
            self.tell(struct.pack(">H", ERROR) + string("Access denied"))
            time.sleep(0.1)
            return False
        self.call = call
        return True

    def _datagrams(self):
        while self.live:
            try:
                d, node = self.udp.recvfrom(4096)
            except OSError:
                return
            self.raw += d
            if len(d) < 6 or number(d[2:]) != self.client_id:
                self.bad.append("a datagram without this login's client id")
                continue
            kind, client, seq = struct.unpack_from(">HHH", d)
            if seq != self.expected:
                self.bad.append(f"datagram {seq} where {self.expected} is due")
            self.expected = (seq + 1) & 0xffff
            m = d[:2] + d[6:]
            self.udp_in.append((client, seq, m))
            if kind == AUDIO and number(m[2:]) != len(m) - 4:
                self.bad.append("audio without its length")
            first = self.node is None
            self.node = node
            if first:
                self.datagram(HEARTBEAT)
            if kind == FLUSH:
                self.datagram(FLUSHED)
