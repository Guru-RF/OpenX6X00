"""A stand-in for SvxLink's reflector on 127.0.0.1, for one node at a time: what it sends is what the real ones sent
(recorded/), what it is sent is kept for the test to look at.

Version 2 (24.02): the password, UDP in the clear. Version 3 (26.05): TLS with the node's certificate, UDP under
AES-128-GCM. The certificates are made with the openssl command, the UDP's cipher is libcrypto's, through ctypes.

SPDX-License-Identifier: LGPL-2.1-or-later
Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
"""
import ctypes
import ctypes.util
import hashlib
import hmac
import os
import select
import socket
import ssl
import struct
import subprocess
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
HEARTBEAT, PROTO_VER, DOWNGRADE, CHALLENGE, AUTH, AUTH_OK, ERROR = 1, 5, 6, 10, 11, 12, 13
START_TLS_ASKED, START_TLS, CSR_ASKED, CSR, CERT, CA_INFO, CA_ASKED, CA_BUNDLE = 14, 15, 16, 17, 18, 19, 20, 21
SERVER_INFO, AUDIO, FLUSH, FLUSHED, TALKER_START, TALKER_STOP = 100, 101, 102, 103, 104, 105
SELECT_TG, NODE_INFO, START_UDP = 106, 111, 114


def recorded(name, way="from"):
    """The recorded messages of one way: (ms, "tcp" | "udp", bytes)"""
    out = []
    with open(os.path.join(HERE, "recorded", name)) as f:
        for line in f:
            if not line.startswith("#"):
                ms, kind, w, data = line.split()
                if w == way:
                    out.append((int(ms), kind, bytes.fromhex(data)))
    return out


def number(m):
    return struct.unpack_from(">H", m)[0]


def over(messages, call=None):
    """The first over of a talker (call, or anyone's) in recorded messages, from its TalkerStart or first audio to its
    FlushSamples; the ms from 0"""
    out, on = [], call is None
    for ms, kind, m in messages:
        if kind == "tcp" and number(m) == 104 and call and m.endswith(call.encode()):
            on = True
        if on and not (kind == "tcp" and number(m) not in (104, 105)) and not (kind == "udp" and number(m) == HEARTBEAT):
            out.append((ms - (out[0][0] if out else 0) if out else 0, kind, m, ms))
            if kind == "udp" and number(m) == FLUSH:
                break
    return [(ms0 - out[0][3], kind, m) for _, kind, m, ms0 in out]


_c = ctypes.CDLL(ctypes.util.find_library("crypto"))
_c.EVP_CIPHER_CTX_new.restype = _c.EVP_aes_128_gcm.restype = ctypes.c_void_p


def gcm(seal, key, iv, aad, data, tag=b""):
    """AES-128-GCM with an 8-byte tag: sealed as tag + data, or opened, None when it is not whole"""
    init, update, final = ((_c.EVP_EncryptInit_ex, _c.EVP_EncryptUpdate, _c.EVP_EncryptFinal_ex) if seal else
                           (_c.EVP_DecryptInit_ex, _c.EVP_DecryptUpdate, _c.EVP_DecryptFinal_ex))
    x, n = ctypes.c_void_p(_c.EVP_CIPHER_CTX_new()), ctypes.c_int()
    out, t = ctypes.create_string_buffer(len(data) + 16), ctypes.create_string_buffer(tag, 16)
    init(x, ctypes.c_void_p(_c.EVP_aes_128_gcm()), None, None, None)
    _c.EVP_CIPHER_CTX_ctrl(x, 9, len(iv), None)
    init(x, None, None, key, iv)
    update(x, None, ctypes.byref(n), aad, len(aad))
    update(x, out, ctypes.byref(n), data, len(data))
    if not seal:
        _c.EVP_CIPHER_CTX_ctrl(x, 17, 8, t)
    ok = final(x, ctypes.byref(out, len(data)), ctypes.byref(n)) == 1
    if seal:
        _c.EVP_CIPHER_CTX_ctrl(x, 16, 8, t)
    _c.EVP_CIPHER_CTX_free(x)
    return (t.raw[:8] if seal else b"") + out.raw[:len(data)] if ok else None


def recorded_26(way="from"):
    """recorded/reflector-26.05.txt, its datagrams opened"""
    node = recorded("reflector-26.05.txt", "to")
    client = next(m for _, k, m in recorded("reflector-26.05.txt") if k == "tcp" and number(m) == SERVER_INFO)[4:6]
    info = next(m for _, k, m in node if k == "tcp" and number(m) == NODE_INFO)
    out = []
    for ms, kind, m in recorded("reflector-26.05.txt", way):
        if kind == "udp":
            c, first = m[:4], way == "to" and m[:4] == bytes(4)
            aad = m[:6] if first else c
            m = gcm(False, info[12:28], info[4:10] + (client if way == "to" else b"\0\0") + c, aad, m[len(aad) + 8:],
                    m[len(aad):len(aad) + 8])
        out.append((ms, kind, m))
    return out


class Authority:
    """A reflector's certificates, in a folder of the test's: its root CA, its own certificate, the nodes' it signs"""

    def __init__(self, folder):
        self.dir = folder
        os.makedirs(folder)
        self.run("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.crt", "-days", "30",
                 "-subj", "/CN=Lab Root CA")
        self.run("req", "-newkey", "rsa:2048", "-nodes", "-keyout", "refl.key", "-out", "refl.csr", "-subj",
                 "/CN=localhost")
        self.sign("refl", "subjectAltName=DNS:localhost,IP:127.0.0.1")
        with open(self.path("ca.crt"), "rb") as f:
            self.bundle = f.read()

    def path(self, name):
        return os.path.join(self.dir, name)

    def run(self, *args):
        subprocess.run(["openssl", *args], cwd=self.dir, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.PIPE)

    def sign(self, name, ext="extendedKeyUsage=clientAuth"):
        with open(self.path(name + ".ext"), "w") as f:
            f.write(ext + "\n")
        self.run("x509", "-req", "-in", name + ".csr", "-CA", "ca.crt", "-CAkey", "ca.key", "-CAcreateserial", "-days",
                 "30", "-extfile", name + ".ext", "-out", name + ".crt")
        with open(self.path(name + ".crt"), "rb") as f:
            return f.read()


class Reflector:
    def __init__(self, authority=None, password="lab-secret-1", old=False, port=0):
        self.authority, self.password, self.old = authority, password, old
        self.signs = False              # the sysop has signed the certificates asked for
        self.impostor = False           # it looks at no certificate of the node's, and asks for all it can get
        self.connections = 0
        self.got = []                   # (monotonic ms, "tcp" | "udp", message) from the node, the audio opened
        self.bad = []                   # what it sent that a real reflector would not take
        self.said = []                  # "login", "csr", "denied", ...
        self.on = threading.Event()     # a node is logged in and heard on UDP
        self.lag = 0                    # s until it says that the node's over has ended, as over a slow line
        self.client_id = 55033          # as in the recording, so that its datagrams go as they are
        self.lock = threading.Lock()
        self.conn = self.peer = self.key = None
        self.tls = False
        for _ in range(20):             # the same port in TCP and UDP
            self.tcp = socket.create_server(("127.0.0.1", port))
            self.port = self.tcp.getsockname()[1]
            self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            try:
                self.udp.bind(("127.0.0.1", self.port))
                break
            except OSError:
                self.tcp.close()
        self.live = True
        threading.Thread(target=self._accept, daemon=True).start()
        threading.Thread(target=self._datagrams, daemon=True).start()

    # ---- what the test asks

    def messages(self, kind, what):
        return [(ms, m) for ms, k, m in list(self.got) if k == kind and number(m) == what]

    def audio(self):
        """The Opus packets the node sent: (ms, packet)"""
        head = 4 if self.key else 8
        return [(ms, m[head:]) for ms, m in self.messages("udp", AUDIO)]

    def replay(self, messages, times=1):
        """Recorded messages at their pace, the datagrams with this session's sequence or key"""
        start = time.monotonic()
        for _ in range(times):
            for ms, kind, m in messages:
                wait = start + ms / 1000 - time.monotonic()
                if wait > 0:
                    time.sleep(wait)
                try:
                    self._send(kind, m)
                except OSError:
                    return          # the node has gone
            start += messages[-1][0] / 1000 + 0.02

    def drop(self):
        """The line lost"""
        self.on.clear()
        try:
            self.conn.shutdown(socket.SHUT_RDWR)
        except (OSError, AttributeError):
            pass

    def close(self):
        self.live = False
        self.drop()
        self.tcp.close()
        self.udp.close()

    # ---- the wire

    def _send(self, kind, m):
        with self.lock:
            if kind == "udp" and not self.peer:
                raise OSError("no node")
            if kind == "tcp":
                self.conn.sendall(struct.pack(">I", len(m)) + m)
                return
            if self.key:
                c = struct.pack(">I", self.out)
                self.udp.sendto(c + gcm(True, self.key, self.iv + b"\0\0" + c, c, m), self.peer)
            else:
                self.udp.sendto(m[:4] + struct.pack(">H", self.out & 0xffff) + m[6:], self.peer)
            self.out += 1

    def _read(self, n):
        """The lock around each read: a TLS connection is not for two threads at once"""
        b = b""
        while len(b) < n:
            if not (self.tls and self.conn.pending()):
                select.select([self.conn], [], [])
            with self.lock:
                got = self.conn.recv(n - len(b))
            if not got:
                raise EOFError
            b += got
        return b

    def _message(self):
        n = struct.unpack(">I", self._read(4))[0]
        if not 2 <= n <= 65536:
            self.bad.append(f"a frame of {n} bytes")
            raise EOFError
        m = self._read(n)
        self.got.append((time.monotonic() * 1000, "tcp", m))
        return m

    def _expect(self, what):
        m = self._message()
        while number(m) == HEARTBEAT:
            m = self._message()
        if number(m) != what:
            self.bad.append(f"message {number(m)} where {what} is due")
            raise EOFError
        return m

    def _accept(self):
        while self.live:
            try:
                self.conn, _ = self.tcp.accept()
            except OSError:
                return
            self.connections += 1
            self.peer = self.key = None
            self.out, self.tls, self.talks = 0, False, False
            try:
                self._node()
            except (EOFError, OSError, ssl.SSLError) as e:
                if isinstance(e, ssl.SSLError):
                    self.said.append(f"tls {e.reason}")
            self.on.clear()
            self.conn.close()

    def _node(self):
        version = struct.unpack(">HH", self._expect(PROTO_VER)[2:])
        if version[0] == 3 and (self.old or not self.authority):
            self._send("tcp", struct.pack(">HHH", DOWNGRADE, 2, 0))     # 24.02's answer: it waits for the node to go
            self.said.append("downgrade")
            self._message()
        if version[0] == 3:
            if not self._encrypt():
                return
        elif not self._password(self._expect_password):
            return
        self._login()

    def _password(self, read):
        challenge = recorded("reflector-24.02.txt")[0][2]
        self._send("tcp", challenge)
        call, digest = read()
        self.call = call
        if digest != hmac.new(self.password.encode(), challenge[4:], hashlib.sha1).digest() or self.authority:
            self._send("tcp", struct.pack(">HH", ERROR, 13) + b"Access denied")
            self.said.append(f"denied {call}")
            time.sleep(0.2)
            return False
        self._send("tcp", struct.pack(">H", AUTH_OK))
        return True

    def _expect_password(self):
        m = self._expect(AUTH)
        n = number(m[2:])
        if len(m) != 6 + n + 20 or number(m[4 + n:]) != 20:
            self.bad.append("the password's answer is not call and digest")
            raise EOFError
        return m[4:4 + n].decode(), m[6 + n:]

    def _encrypt(self):
        a = self.authority
        self._send("tcp", struct.pack(">HHH", CA_INFO, len(a.bundle), 32) + hashlib.sha256(a.bundle).digest())
        m = self._message()
        if number(m) == CA_ASKED:
            field = lambda b: struct.pack(">H", len(b)) + b
            self._send("tcp", struct.pack(">H", CA_BUNDLE) + field(a.bundle) + field(bytes(256)) + field(a.bundle))
            self.said.append("ca")
            m = self._message()
        if number(m) != START_TLS_ASKED:
            self.bad.append(f"message {number(m)} where TLS is due")
            return False
        self._send("tcp", struct.pack(">H", START_TLS))
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(a.path("refl.crt"), a.path("refl.key"))
        ctx.load_verify_locations(a.path("ca.crt"))
        ctx.verify_mode = ssl.CERT_NONE if self.impostor else ssl.CERT_OPTIONAL
        self.conn = ctx.wrap_socket(self.conn, server_side=True)
        self.tls = True
        cert = self.conn.getpeercert()
        if cert:
            self.call = dict(x[0] for x in cert["subject"])["commonName"]
            self.said.append("certificate " + self.call)
            self._send("tcp", struct.pack(">H", AUTH_OK))
            return True
        self._send("tcp", struct.pack(">H", CSR_ASKED))
        m = self._expect(CSR)
        if number(m[2:]) != len(m) - 4:
            self.bad.append("the request is not one string")
        with open(a.path("node.csr"), "wb") as f:
            f.write(m[4:])
        self.said.append("csr")
        if self.signs:
            pem = a.sign("node") + a.bundle
            self._send("tcp", struct.pack(">HH", CERT, len(pem)) + pem)
            self._message()             # the node hangs up and logs in with it
            return False
        return self._password(self._expect_password)

    def _login(self):
        info = recorded("reflector-24.02.txt")[2][2]
        self._send("tcp", info[:4] + struct.pack(">H", self.client_id) + info[6:])
        m = self._expect(NODE_INFO)
        if self.tls:
            if number(m[2:]) != 6 or number(m[10:]) != 16:
                self.bad.append("no IV and key in the node's 006f")
                return
            self.iv, self.key = m[4:10], m[12:28]
            self._send("tcp", struct.pack(">H", START_UDP))
        self.said.append("login")
        while True:
            m = self._message()
            if number(m) == HEARTBEAT:
                self._send("tcp", m)

    def _datagrams(self):
        while self.live:
            try:
                d, peer = self.udp.recvfrom(4096)
            except OSError:
                return
            now = time.monotonic() * 1000
            m = d
            if self.key:
                c = d[:4]
                aad = d[:6] if c == bytes(4) else c
                m = gcm(False, self.key, self.iv + struct.pack(">H", self.client_id) + c, aad, d[len(aad) + 8:],
                        d[len(aad):len(aad) + 8])
                if m is None:
                    self.bad.append("a datagram that does not open")
                    continue
            elif len(d) < 6 or number(d[2:]) != self.client_id:
                self.bad.append("a datagram without the client's id")
                continue
            self.got.append((now, "udp", m))
            if self.peer is None:
                self.peer = peer
                self.on.set()
            try:
                if number(m) == HEARTBEAT:
                    self._send("udp", m)
                elif number(m) == AUDIO and not self.talks:
                    self._talker(TALKER_START)
                elif number(m) == FLUSH:
                    threading.Timer(self.lag, self._talker, (TALKER_STOP,)).start()
                    self._send("udp", struct.pack(">H", FLUSHED) + (b"" if self.key else m[2:]))
            except OSError:
                pass                    # the node has gone meanwhile

    def _talker(self, what):
        """Who talks is told to every node of the talkgroup, the one that does too"""
        self.talks = what == TALKER_START
        try:
            self._send("tcp", struct.pack(">HIH", what, 8, len(self.call)) + self.call.encode())
        except OSError:
            pass
