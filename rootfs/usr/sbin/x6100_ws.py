# SPDX-License-Identifier: LGPL-2.1-or-later
# Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF

import base64
import hashlib
import os
import select
import socket
import ssl
import time
import urllib.parse

SIO_TIMEOUT = 15.0              # s: the websocket open to connection_successful
CLOSE_WAIT = 0.5                # s: the goodbye frames at the end
MAX_MESSAGE = 1000000           # bytes: Engine.IO's maxPayload; a longer one ends the connection
GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"   # RFC 6455
AGENT = f"OpenX6X00/{os.environ.get('X6100_FW') or 'unknown'} (+https://github.com/Guru-RF/OpenX6X00)"


class Dropped(Exception):
    """The connection is no good any more; the text says why, in a few words"""


def clean(text, limit=120):
    """One line of printable text: no control characters, the spaces folded"""
    return " ".join("".join(c if c.isprintable() else " " for c in str(text)).split())[:limit]


def unmask(data, mask):
    n = len(data)
    if not n:
        return b""
    m = (mask * (n // 4 + 1))[:n]
    return (int.from_bytes(data, "big") ^ int.from_bytes(m, "big")).to_bytes(n, "big")


class WebSocket:
    """An RFC 6455 client connection over a non-blocking socket (plain, or TLS); text and binary messages"""

    def __init__(self, sock, data=b""):
        self.sock = sock
        self.buf = bytearray(data)
        self.part_op = None
        self.parts = []
        self.size = 0

    def fileno(self):
        return self.sock.fileno()

    def pending(self):
        """TLS data already decrypted, which select() doesn't see"""
        return isinstance(self.sock, ssl.SSLSocket) and self.sock.pending() > 0

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass

    def send(self, op, payload, timeout=SIO_TIMEOUT):
        n = len(payload)
        head = bytes([0x80 | op])
        if n < 126:
            head += bytes([0x80 | n])
        elif n < 65536:
            head += bytes([0x80 | 126]) + n.to_bytes(2, "big")
        else:
            head += bytes([0x80 | 127]) + n.to_bytes(8, "big")
        mask = os.urandom(4)
        view = memoryview(head + mask + unmask(payload, mask))
        deadline = time.monotonic() + timeout
        while view:
            want = None
            try:
                view = view[self.sock.send(view):]
                continue
            except (BlockingIOError, ssl.SSLWantWriteError):
                want = "w"
            except ssl.SSLWantReadError:
                want = "r"
            except InterruptedError:
                continue
            left = deadline - time.monotonic()
            if left <= 0:
                raise Dropped("send stalled")
            select.select([self.sock] if want == "r" else [], [self.sock] if want == "w" else [], [], min(left, 0.5))

    def send_text(self, text):
        self.send(0x1, text.encode("utf-8"))

    def read(self):
        """The whole messages the socket has now, [(opcode, bytes)]. Dropped at the end of the stream"""
        eof = False
        while True:
            try:
                chunk = self.sock.recv(65536)
            except (BlockingIOError, ssl.SSLWantReadError, ssl.SSLWantWriteError):
                break
            except InterruptedError:
                continue
            if not chunk:
                eof = True
                break
            self.buf += chunk
            if len(self.buf) > 2 * MAX_MESSAGE:
                raise Dropped("too much data")
        msgs = self.parse()
        if eof:
            raise Dropped("closed by the server")
        return msgs

    def parse(self):
        msgs = []
        while len(self.buf) >= 2:
            b = self.buf
            fin, op, masked, n, i = b[0] & 0x80, b[0] & 0x0F, b[1] & 0x80, b[1] & 0x7F, 2
            if n == 126:
                if len(b) < 4:
                    break
                n, i = int.from_bytes(b[2:4], "big"), 4
            elif n == 127:
                if len(b) < 10:
                    break
                n, i = int.from_bytes(b[2:10], "big"), 10
            if n > MAX_MESSAGE:
                raise Dropped("message too long")
            mask = b""
            if masked:
                if len(b) < i + 4:
                    break
                mask, i = bytes(b[i:i + 4]), i + 4
            if len(b) < i + n:
                break
            payload = bytes(b[i:i + n])
            del self.buf[:i + n]
            if masked:
                payload = unmask(payload, mask)
            if op == 0x8:                       # close: answered, and the end
                try:
                    self.send(0x8, payload[:2], CLOSE_WAIT)
                except (Dropped, OSError):
                    pass
                raise Dropped("closed by the server")
            if op == 0x9:                       # ping
                self.send(0xA, payload)
                continue
            if op >= 0x8:                       # pong and the reserved ones
                continue
            if op == 0x0:
                if self.part_op is None:
                    raise Dropped("bad frame")
            else:
                if self.part_op is not None:
                    raise Dropped("bad frame")
                self.part_op, self.parts, self.size = op, [], 0
            self.parts.append(payload)
            self.size += len(payload)
            if self.size > MAX_MESSAGE:
                raise Dropped("message too long")
            if fin:
                msgs.append((self.part_op, b"".join(self.parts)))
                self.part_op, self.parts = None, []
        return msgs


def open_websocket(url, timeout, origin=None):
    """TCP, TLS for wss:, and the websocket upgrade, each step under timeout s. Blocks (the DNS above all): it runs
    in a thread of its own. A WebSocket, non-blocking, or an exception"""
    u = urllib.parse.urlsplit(url)
    secure = u.scheme == "wss"
    host, port = u.hostname, u.port or (443 if secure else 80)
    path = (u.path or "/") + ("?" + u.query if u.query else "")
    infos = socket.getaddrinfo(host, port, 0, socket.SOCK_STREAM)
    infos.sort(key=lambda a: a[0] != socket.AF_INET)    # IPv4 first: the radio has no IPv6 (S44nm-no-ipv6)
    sock, err = None, None
    for family, kind, proto, _, addr in infos:
        sock = socket.socket(family, kind, proto)
        sock.settimeout(timeout)
        try:
            sock.connect(addr)
            break
        except OSError as e:
            err = e
            sock.close()
            sock = None
    if sock is None:
        raise err or OSError("no address")
    try:
        if secure:
            # The image's root certificates, the host name checked, TLS 1.2 at least (as FreeDV insists on)
            ctx = ssl.create_default_context()
            ctx.minimum_version = ssl.TLSVersion.TLSv1_2
            sock = ctx.wrap_socket(sock, server_hostname=host)
        key = base64.b64encode(os.urandom(16)).decode()
        origin_header = f"Origin: {origin}\r\n" if origin else ""
        req = (f"GET {path} HTTP/1.1\r\nHost: {host if port == (443 if secure else 80) else f'{host}:{port}'}\r\n"
               f"Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\n"
               f"Sec-WebSocket-Version: 13\r\n{origin_header}User-Agent: {AGENT}\r\n\r\n")
        sock.sendall(req.encode())
        head, deadline = b"", time.monotonic() + timeout
        while b"\r\n\r\n" not in head:
            left = deadline - time.monotonic()
            if left <= 0 or len(head) > 16384:
                raise Dropped("no websocket answer")
            sock.settimeout(left)
            chunk = sock.recv(4096)
            if not chunk:
                raise Dropped("closed before the websocket")
            head += chunk
        head, rest = head.split(b"\r\n\r\n", 1)
        lines = head.decode("latin-1").split("\r\n")
        status = lines[0].split(" ", 2)
        if len(status) < 2 or status[1] != "101":
            raise Dropped("refused: " + clean(lines[0], 40))
        hdrs = {k.strip().lower(): v.strip() for k, _, v in (line.partition(":") for line in lines[1:])}
        accept = base64.b64encode(hashlib.sha1((key + GUID).encode()).digest()).decode()
        if (hdrs.get("upgrade", "").lower() != "websocket" or "upgrade" not in hdrs.get("connection", "").lower()
                or hdrs.get("sec-websocket-accept") != accept):
            raise Dropped("not a websocket answer")
        sock.setblocking(False)
        return WebSocket(sock, rest)
    except BaseException:
        sock.close()
        raise
