#!/usr/bin/env python3
"""Host test of rootfs/usr/sbin/x6100-winlink-mail (APP > Mail, #294) against a real Pat.

Pat v1.1.0 with tools/pat/patches, built for this PC, runs its HTTP API on a port of its own, with a config and
a mailbox under a temporary root (X6100_WINLINK_ROOT), as x6100-winlink lays them out on the radio. The helper is
run as the GUI runs it, and its answers checked:

- status: Winlink on, Pat answering, the counts; off: nothing asked of Pat;
- view: status and a list in one; abort with no connection under way;
- send: the checks (no recipient, no subject, no text, a subject too long), then a message into the outbox;
- list and read: the outbox, a message moved to the inbox and marked unread there, read (and so marked read);
- delete;
- gateways: from Pat's cached gateway list (fixtures in the test, no internet), ARDOP only and by band, the one
  connected to last on top;
- gateways downloaded (#439), with the service codes x6100-winlink gives Pat (#324), so under the cache name that
  goes with them: Winlink's gateway list service is a stand-in on loopback (an HTTP CONNECT proxy in Pat's
  HTTPS_PROXY and a throwaway certificate for api.winlink.org in its SSL_CERT_FILE, made with openssl; skipped
  without it). An answer cut short gives Pat's built-in list, never "Pat: unexpected EOF", and leaves no half list
  on the card; a half list a Pat before left there is downloaded again; Pat stopped during a download leaves
  nothing; a forced download (the web mailbox's Update) cut short leaves the list there was;
- slim rmslist (#153, tools/pat patch 0018): with a stand-in voacap-api engine (a real hfcast-predict listing
  in testdata, the deck's TIME card echoed as the live server does) every full rmslist row carries
  prediction.output_raw and a link_quality; with slim=1, what the GUI helper asks, the raw listing is gone, the
  quality stays and the answer shrinks an order of magnitude; Pat asked no gateway and transmitted nothing;
- session: a connection to a CMS of the test's own over telnet (the only transport the helper takes on a PC
  besides the radio's modems): the CMS sends a secure login challenge, Pat asks for the password, the helper
  passes the question on and the answer back, the CMS checks the reply, the session ends with nothing to
  exchange; and a session Pat cannot start (no ARDOP modem): a failure, not a hang.

    python3 -B winlink_mail_test.py --pat <pat>      (make mail PAT=<pat>)

It prints MAIL OK.
"""
import argparse
import json
import os
import re
import shutil
import signal
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
HELPER = os.path.join(HERE, "..", "..", "rootfs", "usr", "sbin", "x6100-winlink-mail")
CALL = "N0CALL"
PASSWORD = "FOOBAR"
CHALLENGE = "23753528"
ANSWER = "72768415"     # wl2k-go's own test of the challenge and FOOBAR (fbb/secure_test.go)

failures = []


def check(cond, what):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        failures.append(what)


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


class Root:
    def __init__(self, d, port, codes=("PUBLIC",), seed=True):
        self.d, self.port = d, port
        for p in ("mnt/winlink/pat", "run/winlink", "var/lib/winlink/pat", "var/lib/winlink/state"):
            os.makedirs(os.path.join(d, p), exist_ok=True)
        self.conf(enabled=1)
        cfg = {"mycall": CALL, "secure_login_password": "", "locator": "JO20ab", "http_addr": f"127.0.0.1:{port}",
               "auto_download_size_limit": -1, "service_codes": list(codes), "listen": [], "hamlib_rigs": {},
               "ardop": {"addr": f"127.0.0.1:{free_port()}", "arq_bandwidth": {"Forced": False, "Max": 500},
                         "rig": "", "ptt_ctrl": False, "beacon_interval": 0, "cwid_enabled": True},
               "prediction": {"engine": "disabled"}, "version_reporting_disabled": True}
        with open(os.path.join(d, "var/lib/winlink/pat/config.json"), "w") as f:
            json.dump(cfg, f)
        if not seed:
            return
        # Pat's gateway list as cached on the card: Pat reads it and downloads nothing
        gw = {"ServerName": "test", "ErrorCode": 0, "Gateways": [
            {"Callsign": "N0GWA", "BaseCallsign": "N0GWA", "GatewayChannels": [
                {"SupportedModes": "ARDOP 500", "Frequency": 7101500, "Gridsquare": "JO21aa", "ServiceCode": "PUBLIC"},
                {"SupportedModes": "ARDOP 2000", "Frequency": 14105000, "Gridsquare": "JO21aa",
                 "ServiceCode": "PUBLIC"}]},
            {"Callsign": "N0GWB", "BaseCallsign": "N0GWB", "GatewayChannels": [
                {"SupportedModes": "ARDOP 500", "Frequency": 7102500, "Gridsquare": "JN18aa", "ServiceCode": "PUBLIC"},
                {"SupportedModes": "VARA 2750", "Frequency": 7103500, "Gridsquare": "JN18aa",
                 "ServiceCode": "PUBLIC"}]}]}
        with open(os.path.join(d, "mnt/winlink/pat/rmslist.json"), "w") as f:
            json.dump(gw, f)

    def conf(self, **kv):
        with open(os.path.join(self.d, "mnt/winlink.conf"), "w") as f:
            f.write("".join(f"{k}={v}\n" for k, v in kv.items()))

    def env(self):
        return dict(os.environ, X6100_WINLINK_ROOT=self.d, X6100_WINLINK_MAIL_PORT=str(self.port))


def helper(root, *args, stdin=None):
    p = subprocess.run([sys.executable, "-I", HELPER, *args], input=stdin, capture_output=True, text=True,
                       env=root.env(), timeout=90)
    try:
        out = json.loads(p.stdout)
    except ValueError:
        out = None
    return p.returncode, out, p.stderr


def pat_api(root, method, path, body=None, headers=None):
    import http.client
    con = http.client.HTTPConnection("127.0.0.1", root.port, timeout=10)
    con.request(method, path, body=body, headers={"X-Requested-With": "XMLHttpRequest", **(headers or {})})
    r = con.getresponse()
    data = r.read()
    con.close()
    return r.status, data


def fake_cms(srv, said):
    """A CMS over telnet, as wl2k-go's telnet dialer and B2F handshake expect it: login, the banner with a secure
    login challenge, then the client's handshake (its ;PR: reply) and its FF; FQ ends the session"""
    conn, _ = srv.accept()
    conn.settimeout(30)
    rd = conn.makefile("rb")

    def line():
        buf = b""
        while not buf.endswith(b"\r"):
            c = rd.read(1)
            if not c:
                raise EOFError
            buf += c
        return buf[:-1].decode("latin-1")

    try:
        conn.sendall(b"Callsign :\r")
        said["call"] = line()
        conn.sendall(b"Password :\r")
        said["password"] = line()
        conn.sendall(f"[WL2K-5.0-B2FWIHJM$]\r;PQ: {CHALLENGE}\rCMS>\r".encode())
        while True:
            l = line()
            if l.startswith(";PR: "):
                said["pr"] = l[5:]
            if l.startswith("FF") or l.startswith("FC") or l.startswith("F>"):
                said["turn"] = l
                break
        conn.sendall(b"FQ\r")
        time.sleep(0.5)
    except (EOFError, OSError) as e:
        said["error"] = str(e)
    finally:
        conn.close()


def session(root, url, answer=None, timeout=60):
    """The helper's session, as the GUI drives it: its lines read, a prompt answered"""
    p = subprocess.Popen([sys.executable, "-I", HELPER, "session", url], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=root.env())
    events = []
    end = time.time() + timeout
    while time.time() < end:
        l = p.stdout.readline()
        if not l:
            break
        ev = json.loads(l)
        events.append(ev)
        if "prompt" in ev and answer is not None:
            p.stdin.write(json.dumps({"prompt": {"id": ev["prompt"]["id"], "value": answer(ev["prompt"])}}) + "\n")
            p.stdin.flush()
        if "done" in ev or "error" in ev:
            break
    else:
        p.kill()
    p.stdin.close()
    p.wait(timeout=10)
    return p.returncode, events


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pat", required=True)
    ap.add_argument("--keep", help="keep the root here")
    a = ap.parse_args()

    d = tempfile.mkdtemp(prefix="wlmail-")
    port = free_port()
    root = Root(d, port)
    lib = os.path.join(d, "var/lib/winlink")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PAT_", "ARDOP_", "XDG_"))
           and k.lower() not in ("http_proxy", "https_proxy", "all_proxy")}
    env.update(XDG_CONFIG_HOME=lib, XDG_DATA_HOME=os.path.join(d, "mnt/winlink"),
               XDG_STATE_HOME=os.path.join(lib, "state"), HOME=d)
    log = open(os.path.join(d, "pat.out"), "w")
    pat = subprocess.Popen([a.pat, "--log", os.path.join(d, "run/winlink/pat-own.log"), "http", "--addr",
                            f"127.0.0.1:{port}"], env=env, stdout=log, stderr=subprocess.STDOUT)
    try:
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
                break
            except OSError:
                time.sleep(0.1)
        run(root)
    finally:
        pat.terminate()
        try:
            pat.wait(timeout=10)
        except subprocess.TimeoutExpired:
            pat.kill()
        log.close()
        if a.keep:
            shutil.copytree(d, a.keep, dirs_exist_ok=True)
        shutil.rmtree(d, ignore_errors=True)
    run_download(a.pat, a.keep)
    run_slim(a.pat)
    if failures:
        print(f"{len(failures)} FAILED")
        return 1
    print("MAIL OK")
    return 0


def run(root):
    rc, st, _ = helper(root, "status")
    check(rc == 0 and st["enabled"] and st["pat"] and st.get("in") == 0 and st.get("out") == 0
          and st["password"] == "none" and st["transport"] == "ardop", f"status, on and empty: {st}")
    rc, busy, _ = helper(root, "busy")
    check(rc == 0 and busy == {"busy": False}, f"busy, with no connection: {busy}")

    # send: the checks first, then a message into the outbox
    for msg, why in (({"to": "", "subject": "s", "body": "b"}, "To is empty"),
                     ({"to": "N0ONE", "subject": "", "body": "b"}, "the subject is empty"),
                     ({"to": "N0ONE", "subject": "s", "body": "  \n"}, "the message is empty"),
                     ({"to": "N0ONE", "subject": "x" * 129, "body": "b"}, "longer than 128"),
                     ({"to": "N0 ONE\x01", "subject": "s", "body": "b"}, "not an address")):
        rc, out, _ = helper(root, "send", stdin=json.dumps(msg))
        check(rc == 1 and why in out.get("error", ""), f"send refused: {why} ({out})")
    body = "Hello from the radio.\nSecond line, äöü."
    rc, out, _ = helper(root, "send", stdin=json.dumps({"to": "N0ONE, someone@example.com", "cc": "N0TWO",
                                                         "subject": "Field test", "body": body}))
    check(rc == 0 and out.get("ok"), f"send: {out}")

    rc, lst, _ = helper(root, "list", "out")
    check(rc == 0 and len(lst) == 1 and lst[0]["subject"] == "Field test" and lst[0]["from"] == CALL
          and "N0ONE" in lst[0]["to"] and "someone@example.com" in lst[0]["to"], f"list out: {lst}")
    mid = lst[0]["mid"] if lst else "X"
    rc, m, _ = helper(root, "read", "out", mid)
    check(rc == 0 and m["body"].strip() == body and m["cc"] == "N0TWO"
          and m["attachments"] == [], f"read out, its Latin-1 kept for the radio's fonts: {m}")
    # Latin-1 as typed; what is beyond it written out, before Pat would make it "?"
    rc, out, _ = helper(root, "send", stdin=json.dumps({"to": "N0ONE", "subject": "Grüße aus Köln",
                                                         "body": "„Łódź“ – 5 € …"}))
    rc2, lst2, _ = helper(root, "list", "out")
    m2 = [x for x in lst2 if x["subject"].startswith("Gr")] if rc2 == 0 else []
    rc3, r2, _ = helper(root, "read", "out", m2[0]["mid"]) if m2 else (1, {}, "")
    check(rc == 0 and m2 and m2[0]["subject"] == "Grüße aus Köln" and rc3 == 0
          and r2["body"].strip() == '"Lódz" - 5 EUR ...', f"Latin-1 kept, the rest written out: {r2.get('body')!r}")
    rc, out, _ = helper(root, "send", stdin=json.dumps({"to": "N0ONE", "subject": "a\u2013b", "body": "x"}))
    rc2, lst2, _ = helper(root, "list", "out")
    m3 = [x for x in lst2 if x["subject"] == "a-b"] if rc2 == 0 else []
    check(rc == 0 and len(m3) == 1, f"a subject with a dash beyond Latin-1 goes out as a-b: {lst2}")
    for x in m3:
        helper(root, "delete", "out", x["mid"])
    # a broken letter (the first byte of an a with an accent and nothing after it): sent with "?" for it, whatever
    # the locale, not refused as unreadable
    p = subprocess.run([sys.executable, "-I", HELPER, "send"], input=b'{"to": "N0ONE", "subject": "caf\xc3", '
                       b'"body": "x"}', capture_output=True, env=dict(root.env(), LC_ALL="C.UTF-8"), timeout=90)
    rc2, lst2, _ = helper(root, "list", "out")
    m4 = [x for x in lst2 if x["subject"].startswith("caf")] if rc2 == 0 else []
    check(p.returncode == 0 and [x["subject"] for x in m4] == ["caf?"], f"a broken letter sent as ?: {p.stdout} {m4}")
    for x in m4:
        helper(root, "delete", "out", x["mid"])
    if m2:
        helper(root, "delete", "out", m2[0]["mid"])
    rc, v, _ = helper(root, "view", "out")
    check(rc == 0 and v["status"]["out"] == 1 and [x["mid"] for x in v["list"]] == [mid], f"view: {v}")
    rc, out, _ = helper(root, "abort")
    check(rc == 1 and "no connection" in out["error"], f"abort with no connection: {out}")

    # into the inbox (Pat's move, as its web page does), unread there
    st_, _ = pat_api(root, "POST", "/api/mailbox/in", headers={"X-Pat-SourcePath": f"/api/mailbox/out/{mid}"})
    st2, _ = pat_api(root, "POST", f"/api/mailbox/in/{mid}/read", body=json.dumps({"Read": False}),
                     headers={"Content-Type": "application/json"})
    rc, st, _ = helper(root, "status")
    check(st_ == 200 and st2 == 200 and st.get("in") == 1 and st.get("unread") == 1 and st.get("out") == 0,
          f"status, one unread in the inbox: {st}")
    rc, m, _ = helper(root, "read", "in", mid)
    check(rc == 0 and m["subject"] == "Field test", "read in")
    rc, lst, _ = helper(root, "list", "in")
    check(rc == 0 and lst and not lst[0]["unread"], f"read marks it read: {lst}")
    rc, out, _ = helper(root, "read", "in", "../../etc")
    check(rc == 1 and "message ID" in out["error"], "read: a path for an ID refused")
    rc, out, _ = helper(root, "list", "trash")
    check(rc == 1, "list: no such mailbox")
    rc, out, _ = helper(root, "delete", "in", mid)
    rc2, lst, _ = helper(root, "list", "in")
    check(rc == 0 and rc2 == 0 and lst == [], "delete")

    # A message ID with # and $ in it, as a CMS service message had on the bench X6100 ("ON6URE#$XVEA", 19 Nov): it
    # lists, reads (quoted in Pat's URL) and deletes; a path is still refused
    cms = "N0CALL#$XVEA"
    body = b"Your account has no password recovery address.\r\n"
    head = (f"Mid: {cms}\r\nDate: 2026/10/27 19:11\r\nType: Private\r\nFrom: SERVICE\r\nTo: {CALL}\r\n"
            f"Subject: Missing Password Recovery Address\r\nMbo: SMTP\r\nBody: {len(body)}\r\n\r\n").encode()
    with open(os.path.join(root.d, "mnt/winlink/pat/mailbox", CALL, "in", cms + ".b2f"), "wb") as f:
        f.write(head + body)
    rc, lst, _ = helper(root, "list", "in")
    check(rc == 0 and [x["mid"] for x in lst] == [cms], f"list: a CMS message ID with # and $: {lst}")
    rc, m, _ = helper(root, "read", "in", cms)
    check(rc == 0 and m.get("subject") == "Missing Password Recovery Address" and "recovery" in m.get("body", ""),
          f"read: a CMS message ID with # and $: {m}")
    for bad in ("a/b", ".hidden", "../x", "ABCDEFGHIJKLM", "a b"):
        rc, out, _ = helper(root, "read", "in", bad)
        check(rc == 1 and "message ID" in out.get("error", ""), f"read: {bad!r} refused as an ID")
    rc, out, _ = helper(root, "delete", "in", cms)
    rc2, lst, _ = helper(root, "list", "in")
    check(rc == 0 and rc2 == 0 and lst == [], f"delete: a CMS message ID with # and $ ({out})")

    # gateways: ARDOP only, the nearest first (JO20ab: N0GWA in JO21 before N0GWB in JN18), by band
    rc, gws, _ = helper(root, "gateways")
    calls = [(g["call"], g["khz"]) for g in gws] if rc == 0 else []
    check(rc == 0 and calls == [("N0GWA", 7101.5), ("N0GWA", 14105.0), ("N0GWB", 7102.5)]
          and gws[0]["url"].startswith("ardop:///N0GWA?") and gws[0]["dist"] >= 0, f"gateways: {calls}")
    rc, gws40, _ = helper(root, "gateways", "40m")
    check(rc == 0 and [g["call"] for g in gws40] == ["N0GWA", "N0GWB"], f"gateways on 40 m: {gws40}")
    rc, out, _ = helper(root, "gateways", "40m;x")
    check(rc == 1, "gateways: not a band")

    # a session Pat cannot start (no ARDOP modem listens): it fails, and the gateway goes on top next time
    # Pat first asks whether the account is active: with no internet and an empty mailbox it cannot tell
    url = gws40[1]["url"] if rc == 0 or gws40 else "ardop:///N0GWB?freq=7102.5"
    asked = []

    def confirm(p):
        asked.append(p["kind"])
        return "confirmed" if p["kind"] == "pre-account-activation" else ""

    rc, events = session(root, url, answer=confirm, timeout=60)
    done = [e["done"] for e in events if "done" in e]
    check(asked == ["pre-account-activation"], f"the account question passed on: {asked}")
    check(done and not done[0]["ok"], f"session without a modem fails: {done}")
    rc, gws, _ = helper(root, "gateways")
    check(rc == 0 and gws[0]["url"] == url and gws[0]["recent"] and gws[0]["call"] == "N0GWB",
          "the gateway last connected to on top")
    rc, gws20, _ = helper(root, "gateways", "20m")
    check(rc == 0 and [g["call"] for g in gws20] == ["N0GWA"] and not gws20[0]["recent"],
          f"on 20 m the 40 m gateway called lately is not on top: {gws20}")
    rc, out, _ = helper(root, "session", "http://evil/?x")
    check(rc == 1 and "address" in out["error"], "session: not a gateway's address")

    # a session with a CMS of our own: the secure login challenge, Pat's password question answered through
    # the helper, the reply the CMS expects
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    said = {}
    t = threading.Thread(target=fake_cms, args=(srv, said), daemon=True)
    t.start()
    url = f"telnet://{CALL}:CMSTelnet@127.0.0.1:{srv.getsockname()[1]}/wl2k"
    prompts = []

    def answer(p):
        prompts.append(p)
        return PASSWORD

    rc, events = session(root, url, answer=answer)
    t.join(timeout=10)
    srv.close()
    done = [e["done"] for e in events if "done" in e]
    logs = [e["log"] for e in events if "log" in e]
    check(prompts and prompts[0]["kind"] == "password", f"Pat asked for the password: {prompts}")
    check(said.get("call") == CALL and said.get("pr") == ANSWER and said.get("turn", "").startswith("FF"),
          f"the CMS got the right reply: {said}")
    check(done and done[0]["ok"] and done[0]["received"] == 0, f"session done: {done}")
    check(any("Connected to" in l for l in logs), f"Pat's log lines followed: {logs[-5:]}")
    check(not any(l.startswith("Pat ") or "Starting HTTP service" in l for l in logs),
          "the log from before the session not repeated")

    # Mercury and XARA: Pat's VARA HF transport, the gateways that run VARA
    for m, name in (("mercury", "Mercury"), ("xara", "XARA")):
        root.conf(enabled=1, modem=m)
        rc, st, _ = helper(root, "status")
        rc2, gws, _ = helper(root, "gateways")
        check(rc == 0 and st["transport"] == "varahf" and st["modem_name"] == name and st["modem_choice"] == m
              and rc2 == 0
              and [g["call"] for g in gws] == ["N0GWB"] and gws[0]["url"].startswith("varahf:///N0GWB"),
              f"{name}: VARA HF gateways ({gws})")
    root.conf(enabled=1)

    # off: nothing asked
    root.conf(enabled=0)
    rc, st, _ = helper(root, "status")
    check(rc == 0 and not st["enabled"] and not st["pat"] and "in" not in st, f"status, off: {st}")
    # the app's Modem (#322, #323): the modems on this radio, the one chosen, and whether the supervisor runs it
    check(st["modems"] == [] and st["modem_choice"] == "ardop" and st["modem_state"] == "off", f"no modem here: {st}")
    os.makedirs(os.path.join(root.d, "usr/bin"), exist_ok=True)
    for prog in ("ardopcf", "xara"):
        with open(os.path.join(root.d, "usr/bin", prog), "w") as f:
            f.write("#!/bin/sh\n")
        os.chmod(os.path.join(root.d, "usr/bin", prog), 0o755)
    root.conf(enabled=0, modem="xara")
    with open(os.path.join(root.d, "run/winlink/status"), "w") as f:
        f.write("state=running\ntext=Running as N0AAA\npat=running\nardop=off\nmercury=off\nxara=running\n"
                "modem=ready\n")
    rc, st, _ = helper(root, "status")
    check(rc == 0 and st["modems"] == [{"id": "ardop", "name": "ARDOP"}, {"id": "xara", "name": "XARA"}]
          and st["modem_choice"] == "xara" and st["modem_state"] == "running" and st["modem"] == "ready",
          f"the modems here, XARA chosen and running: {st}")
    os.remove(os.path.join(root.d, "run/winlink/status"))
    root.conf(enabled=1)


# ---- the gateway list Pat downloads (#439) ---------------------------------------------------------------------

# The service codes x6100-winlink gives Pat (#324), and so the name of Pat's copy of the list on the card
CODES = ("PUBLIC", "XARA", "MERCURY")
CACHE = "rmslist-" + "-".join(CODES) + ".json"


def standin_list(n=200):
    """A gateway list as Winlink's service gives it, made up: Q0 calls (Q is no country's), ARDOP under PUBLIC,
    VARA HF under XARA or MERCURY"""
    gws = []
    for i in range(n):
        call = "Q0" + chr(65 + i // 26 % 26) + chr(65 + i % 26)
        gws.append({"Callsign": call, "BaseCallsign": call, "GatewayChannels": [
            {"SupportedModes": "ARDOP 500", "Frequency": 7101500 + 10 * i, "Gridsquare": "JO21aa",
             "ServiceCode": "PUBLIC"},
            {"SupportedModes": "VARA 2750", "Frequency": 14105000 + 10 * i, "Gridsquare": "JO21aa",
             "ServiceCode": ("XARA", "MERCURY")[i % 2]}]})
    return json.dumps({"ServerName": "standin", "ErrorCode": 0, "Gateways": gws}).encode()


def read_until(sock, end):
    buf = b""
    while end not in buf:
        chunk = sock.recv(4096)
        if not chunk or len(buf) > 65536:
            raise EOFError
        buf += chunk
    return buf.split(end, 1)


class GatewayService:
    """Winlink's gateway list service on loopback, for Pat through its HTTPS_PROXY: an HTTP CONNECT proxy that takes
    api.winlink.org:443 alone, then TLS with the test's certificate for that name, and POST /gateway/status.json
    answered as mode says: "full"; "cut", the whole length announced, half the list sent and the connection closed;
    "stall", half the list and then nothing until Pat goes. requests: the service codes of each POST"""

    def __init__(self, cert, key, body):
        self.body, self.mode, self.requests, self.refused = body, "full", [], []
        self.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.ctx.load_cert_chain(cert, key)
        self.srv = socket.create_server(("127.0.0.1", 0))
        self.port = self.srv.getsockname()[1]
        self.done = threading.Event()
        threading.Thread(target=self.loop, daemon=True).start()

    def loop(self):
        while not self.done.is_set():
            try:
                c, _ = self.srv.accept()
            except OSError:
                return
            threading.Thread(target=self.serve, args=(c,), daemon=True).start()

    def serve(self, c):
        t = None
        try:
            line = read_until(c, b"\r\n\r\n")[0].split(b"\r\n", 1)[0].decode("latin-1")
            if line.split()[:2] != ["CONNECT", "api.winlink.org:443"]:
                self.refused.append(line)
                c.sendall(b"HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n")
                return
            c.sendall(b"HTTP/1.1 200 Connection established\r\n\r\n")
            t = self.ctx.wrap_socket(c, server_side=True)
            head, rest = read_until(t, b"\r\n\r\n")
            n = 0
            for h in head.decode("latin-1").split("\r\n")[1:]:
                k, _, v = h.partition(":")
                if k.strip().lower() == "content-length":
                    n = int(v)
            while len(rest) < n:
                chunk = t.recv(4096)
                if not chunk:
                    break
                rest += chunk
            mode = self.mode
            self.requests.append(urllib.parse.parse_qs(rest[:n].decode("latin-1")).get("ServiceCodes"))
            head = (f"HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\n"
                    f"Content-Length: {len(self.body)}\r\nConnection: close\r\n\r\n").encode()
            t.sendall(head + (self.body if mode == "full" else self.body[:len(self.body) // 2]))
            if mode == "stall":
                t.settimeout(0.2)
                end = time.time() + 60
                while not self.done.is_set() and time.time() < end:
                    try:
                        if not t.recv(4096):
                            break
                    except socket.timeout:
                        continue
        except (OSError, EOFError, ValueError):
            pass
        finally:
            (t or c).close()

    def close(self):
        self.done.set()
        self.srv.close()


def start_pat(pat, root, proxy=None, cert=None, tmp=None):
    """Pat as x6100-winlink starts it, with Winlink's service behind the stand-in when proxy is given, and its
    prediction cache (TMPDIR/pat-prediction-cache) in tmp when one is named"""
    lib = os.path.join(root.d, "var/lib/winlink")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PAT_", "ARDOP_", "XDG_"))
           and k.lower() not in ("http_proxy", "https_proxy", "all_proxy", "no_proxy", "ssl_cert_file",
                                 "ssl_cert_dir")}
    env.update(XDG_CONFIG_HOME=lib, XDG_DATA_HOME=os.path.join(root.d, "mnt/winlink"),
               XDG_STATE_HOME=os.path.join(lib, "state"), HOME=root.d)
    if proxy:
        env.update(HTTPS_PROXY=f"http://127.0.0.1:{proxy}", SSL_CERT_FILE=cert)
    if tmp:
        os.makedirs(tmp, exist_ok=True)
        env.update(TMPDIR=tmp)
    with open(os.path.join(root.d, "pat.out"), "a") as log:
        p = subprocess.Popen([pat, "--log", os.path.join(root.d, "run/winlink/pat-own.log"), "http", "--addr",
                              f"127.0.0.1:{root.port}"], env=env, stdout=log, stderr=subprocess.STDOUT)
    for _ in range(100):
        try:
            socket.create_connection(("127.0.0.1", root.port), timeout=0.2).close()
            break
        except OSError:
            time.sleep(0.1)
    return p


def stop_pat(p):
    """As x6100-winlink stops it (SIGINT, SIGINT, SIGKILL), with shorter waits"""
    for sig, wait in ((signal.SIGINT, 1), (signal.SIGINT, 5)):
        if p.poll() is not None:
            return
        p.send_signal(sig)
        try:
            p.wait(timeout=wait)
            return
        except subprocess.TimeoutExpired:
            pass
    p.kill()
    p.wait()


def cached(root):
    """Pat's copy of the list on the card: None when there is none, else whether it is whole JSON and its bytes"""
    try:
        with open(os.path.join(root.d, "mnt/winlink/pat", CACHE), "rb") as f:
            data = f.read()
    except FileNotFoundError:
        return None
    try:
        json.loads(data)
        return True, data
    except ValueError:
        return False, data


def pat_log(root):
    try:
        with open(os.path.join(root.d, "run/winlink/pat-own.log"), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def standin_calls(gws):
    return [g["call"] for g in gws if g["call"].startswith("Q0")] if isinstance(gws, list) else []


def run_download(pat, keep=None):
    d = tempfile.mkdtemp(prefix="wlmail-dl-")
    cert, key = os.path.join(d, "cert.pem"), os.path.join(d, "key.pem")
    try:
        r = subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj",
                            "/CN=api.winlink.org", "-addext", "subjectAltName=DNS:api.winlink.org", "-keyout", key,
                            "-out", cert], capture_output=True, timeout=60)
    except (OSError, subprocess.SubprocessError):
        r = None
    if not r or r.returncode != 0:
        print("skip gateways downloaded (#439): no openssl command")
        shutil.rmtree(d, ignore_errors=True)
        return
    body = standin_list()
    svc = GatewayService(cert, key, body)
    pats = []

    def root(name):
        os.makedirs(os.path.join(d, name))
        return Root(os.path.join(d, name), free_port(), codes=CODES, seed=False)

    try:
        # A Pat with no list on the card yet (the first Connect after the update to v0.3.14, whose service codes
        # name it anew, or on a new card) downloads it; Winlink's answer is cut short
        a = root("a")
        svc.mode = "cut"
        pats.append(start_pat(pat, a, svc.port, cert))
        rc, gws, _ = helper(a, "gateways")
        c = cached(a)
        check(svc.requests == [list(CODES)] and rc == 0 and gws and not standin_calls(gws)
              and c is not None and c[0],
              f"gateways, Winlink's answer cut short (#439): Pat's built-in list, kept whole on the card "
              f"({rc}, {gws if rc else len(gws)}, {c and (c[0], len(c[1]))})")
        log = pat_log(a)
        check("Download failed: unexpected EOF" in log and "Loading embedded gateway status information" in log,
              "Pat's log says the download failed and the built-in list is used")
        # The next Connect: that list, as Pat keeps its built-in one after any download that failed (the web
        # mailbox's Update in its Connect dialog downloads it again)
        svc.mode = "full"
        n = len(svc.requests)
        rc, gws, _ = helper(a, "gateways")
        check(rc == 0 and gws and len(svc.requests) == n, f"gateways, the next Connect: the list kept ({rc})")

        # A half list on the card, as Pat left it there before (a download cut short, Pat stopped during one, the
        # power gone): not used, downloaded again in full
        b = root("b")
        with open(os.path.join(b.d, "mnt/winlink/pat", CACHE), "wb") as f:
            f.write(body[:len(body) // 2])
        pats.append(start_pat(pat, b, svc.port, cert))
        n = len(svc.requests)
        rc, gws, _ = helper(b, "gateways")
        c = cached(b)
        check(rc == 0 and len(svc.requests) == n + 1 and standin_calls(gws) and c == (True, body),
              f"gateways, a half list on the card: downloaded again, Winlink's list ({rc}, "
              f"{gws if rc else len(standin_calls(gws))})")
        check("OpenX6X00: the gateway list on the card is not whole" in pat_log(b), "Pat's log says why")

        # The web mailbox's Update (a forced download) cut short: an error there, the list on the card kept
        with open(os.path.join(b.d, "mnt/winlink/pat", CACHE), "wb") as f:
            f.write(body)
        svc.mode = "cut"
        n = len(svc.requests)
        st, data = pat_api(b, "GET", "/api/rmslist?mode=ardop&force-download=true")
        svc.mode = "full"
        rc, gws, _ = helper(b, "gateways")
        check(st != 200 and len(svc.requests) == n + 1 and cached(b) == (True, body) and rc == 0
              and standin_calls(gws), f"a forced download cut short: {st}, the list there was kept and given ({rc})")

        # Pat stopped while it downloads (Winlink off, a restart for new settings): never a half list on the card,
        # and the next Connect has a list
        e = root("e")
        svc.mode = "stall"
        p = start_pat(pat, e, svc.port, cert)
        pats.append(p)
        n = len(svc.requests)
        t = threading.Thread(target=lambda: helper(e, "gateways"), daemon=True)
        t.start()
        for _ in range(100):
            if len(svc.requests) > n:
                break
            time.sleep(0.1)
        time.sleep(0.5)
        stop_pat(p)
        t.join(timeout=30)
        c = cached(e)
        check(len(svc.requests) == n + 1 and (c is None or c[0]),
              f"Pat stopped during a download: no half list on the card ({c and (c[0], len(c[1]))})")
        svc.mode = "full"
        pats.append(start_pat(pat, e, svc.port, cert))
        rc, gws, _ = helper(e, "gateways")
        check(rc == 0 and gws, f"gateways after Pat started again: a list ({rc}, {gws if rc else len(gws)})")
        check(not svc.refused, f"Pat asked nothing of the network but the gateway list: {svc.refused}")
    finally:
        for p in pats:
            if p.poll() is None:
                stop_pat(p)
        svc.close()
        if keep:
            shutil.copytree(d, os.path.join(keep, "download"), dirs_exist_ok=True)
        shutil.rmtree(d, ignore_errors=True)


# ---- slim rmslist (patch 0018): the GUI's gateway list without the raw VOACAP listing ---------------------

VOACAP_FILE = os.path.join(HERE, "testdata", "voacap-listing.txt")   # printed by hfcast-predict, Pat's deck


class VoacapStandin:
    """The engine hfcast-predict is on the radio, stood in on the PC: GET /version and POST /predict with
    Pat's card deck in and a VOACAP method-30 listing out. The listing is a real one, kept in testdata; its
    echoed TIME card becomes the deck's, as the live server echoes the hour back — that is where Pat reads
    the hour it asked for. The same listing answers every deck: these checks are about what Pat does with
    the answer, not about the ionosphere"""

    def __init__(self, listing):
        outer = self
        self.predicts = []

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a):
                pass

            def send(self, code, body):
                self.send_response(code)
                self.send_header("Content-Type", "text/plain")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self):
                self.send(200, b"hfcast 2.14.0-standin\n") if self.path == "/version" else self.send(404, b"\n")

            def do_POST(self):
                deck = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode("latin-1")
                h = re.search(r"TIME\s+(\d+)\s+(\d+)", deck)
                answer = listing
                if h:
                    answer = re.sub(r"TIME\s+\d+\s+\d+\s+\d+\s+\d+",
                                    f"TIME {h.group(1)} {h.group(1)}    1    1", listing, count=1)
                outer.predicts.append(h.group(1) if h else "?")
                self.send(200, answer.encode("latin-1"))

        self.srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
        self.port = self.srv.server_address[1]

    def close(self):
        self.srv.shutdown()
        self.srv.server_close()


class SeenProxy:
    """One step in front of Pat, writing down the paths it was asked for: how the test sees the GUI helper
    asking rmslist with slim=1 while a browser (the web mailbox) does not"""

    def __init__(self, port):
        self.dst, self.paths = port, []
        self.srv = socket.socket()
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(16)
        self.port = self.srv.getsockname()[1]
        self.done = threading.Event()
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        self.srv.settimeout(0.2)
        while not self.done.is_set():
            try:
                c, _ = self.srv.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            threading.Thread(target=self.pump, args=(c,), daemon=True).start()

    def pump(self, c):
        up = None
        try:
            buf = b""
            while b"\r\n\r\n" not in buf:
                chunk = c.recv(4096)
                if not chunk:
                    return
                buf += chunk
            head, rest = buf.split(b"\r\n\r\n", 1)
            line = head.split(b"\r\n", 1)[0].decode("latin-1")
            self.paths.append(line.split(" ")[1] if len(line.split(" ")) > 1 else line)
            length = 0
            for l in head.split(b"\r\n")[1:]:
                if l.lower().startswith(b"content-length:"):
                    length = int(l.split(b":", 1)[1])
            while len(rest) < length:
                chunk = c.recv(4096)
                if not chunk:
                    break
                rest += chunk
            up = socket.create_connection(("127.0.0.1", self.dst), timeout=30)
            up.sendall(head + b"\r\n\r\n" + rest)
            while True:
                chunk = up.recv(8192)
                if not chunk:
                    break
                c.sendall(chunk)
        except (OSError, ValueError):
            pass
        finally:
            c.close()
            if up:
                up.close()

    def close(self):
        self.done.set()
        self.srv.close()


def run_slim(pat):
    """Patch 0018 on a live engine: every rmslist row carries the printed listing and a quality; with slim=1,
    what the helper asks since this PR, the listing is gone and the quality stays"""
    if not os.path.isfile(VOACAP_FILE):
        print("skip slim rmslist (patch 0018): no testdata/voacap-listing.txt")
        return
    with open(VOACAP_FILE, encoding="latin-1") as f:
        listing = f.read()
    d = tempfile.mkdtemp(prefix="wlmail-slim-")
    eng, proxy, p = None, None, None
    try:
        a = Root(os.path.join(d, "a"), free_port())
        eng = VoacapStandin(listing)
        cfg_path = os.path.join(a.d, "var/lib/winlink/pat/config.json")
        with open(cfg_path) as f:
            cfg = json.load(f)
        cfg["prediction"] = {"engine": "voacap-api", "voacap_api": {"base_url": f"http://127.0.0.1:{eng.port}"},
                             "transmit_power": 7}
        with open(cfg_path, "w") as f:
            json.dump(cfg, f)
        p = start_pat(pat, a, tmp=os.path.join(d, "tmp"))    # a prediction cache of its own, nothing reused
        proxy = SeenProxy(a.port)
        a.port = proxy.port                                  # from here everything is seen
        st, full = pat_api(a, "GET", "/api/rmslist?mode=ardop")
        rows = json.loads(full) if st == 200 else []
        check(st == 200 and rows and all((r.get("prediction") or {}).get("output_raw") for r in rows)
              and all(isinstance((r.get("prediction") or {}).get("link_quality"), int) and
                      (r["prediction"]["link_quality"] > 0) for r in rows)
              and len(eng.predicts) == len(rows),
              f"rmslist with a live engine: the listing and a quality in every row "
              f"({st}, {len(full)} bytes, {len(rows)} rows, {len(eng.predicts)} predictions)")
        st, slim = pat_api(a, "GET", "/api/rmslist?mode=ardop&slim=1")
        rows2 = json.loads(slim) if st == 200 else []
        check(st == 200 and [r.get("call") for r in rows2] == [r.get("call") for r in rows]
              and not any((r.get("prediction") or {}).get("output_raw") for r in rows2)
              and [r["prediction"]["link_quality"] for r in rows2] ==
                  [r["prediction"]["link_quality"] for r in rows]
              and len(slim) * 10 < len(full),
              f"slim=1: the raw listing gone, the qualities the same, the answer "
              f"{len(full)} -> {len(slim)} bytes")
        rc, gws, err = helper(a, "gateways")
        check(rc == 0 and gws and all(g["lqi"] > 0 for g in gws)
              and any("slim=1" in path for path in proxy.paths if "rmslist" in path),
              f"gateways: the helper asks slim=1 and still shows the quality "
              f"({rc}, {[g['lqi'] for g in gws] if rc == 0 else err.strip()[:70]})")
        n = len(eng.predicts)
        st, again = pat_api(a, "GET", "/api/rmslist?mode=ardop&slim=1")
        check(st == 200 and again == slim and len(eng.predicts) == n,
              "the second list rides Pat's prediction cache: the engine is not asked again")
    finally:
        if p:
            stop_pat(p)
        if proxy:
            proxy.close()
        if eng:
            eng.close()
        shutil.rmtree(d, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
