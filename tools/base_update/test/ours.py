#!/usr/bin/env python3
"""x6x00-base-fetch's own half, OpenX6X00's base releases on GitHub, against a fixture: nothing here goes to the network.
The fetcher's one way out (open_url) is replaced by a table of addresses and answers, shaped as GitHub's public API and
its releases answer (the API's fields as it gave them for v1.2.4-rfg0 on 2026-12-21), and every address asked for is
kept: whatever the fetcher asks for that is not in the table fails as a site that does not answer.

    ours.py WORK_DIR [x6200_bb_fw_1.2.4-rfg3.xgf]

With the published file, it goes through the real list as well. Prints a line a case and exits 0 or 1.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import contextlib
import hashlib
import importlib.machinery
import importlib.util
import io
import json
import os
import re
import shutil
import sys
import urllib.error

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
FETCH = os.path.join(TOP, "rootfs/usr/sbin/x6x00-base-fetch")
API = "https://api.github.com/repos/Guru-RF/X6200-Baseband/releases?per_page=30"
FILES = "https://github.com/Guru-RF/X6200-Baseband/releases/download/"
XIEGU = "https://xiegu.eu/downloads/"

sys.dont_write_bytecode = True                      # no __pycache__ in rootfs/, which goes into the image
loader = importlib.machinery.SourceFileLoader("x6x00_base_fetch", FETCH)
fetch = importlib.util.module_from_spec(importlib.util.spec_from_loader("x6x00_base_fetch", loader))
loader.exec_module(fetch)

work = os.path.join(sys.argv[1], "ours")
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
fails = 0


def expect(ok, what, *more):
    global fails
    print("%s  %s" % ("pass" if ok else "FAIL", what))
    if not ok:
        fails += 1
        for m in more:
            print("      %s" % (m,))


def sha(data):
    return hashlib.sha256(data).hexdigest()


# ---- the fixture --------------------------------------------------------------------------------------------------

class Answer(io.BytesIO):
    """An answer of a site's: its body, and the address it came from in the end"""

    def __init__(self, url, body):
        super().__init__(body)
        self.url, self.headers = url, {"Content-Length": str(len(body))}

    def geturl(self):
        return self.url


class Net:
    """Addresses and what they answer: bytes, (another address, bytes) for a redirect, or an exception"""

    def __init__(self, **answers):
        self.table, self.asked = {}, []

    def __call__(self, url):
        self.asked.append(url)
        a = self.table.get(url)
        if a is None:
            raise urllib.error.URLError("no answer")
        if isinstance(a, Exception):
            raise a
        return Answer(*a) if isinstance(a, tuple) else Answer(url, a)


def xgf(v, size=680192):
    """Something the size of our .xgf, another for each version"""
    return (hashlib.sha256(v.encode()).digest() * (size // 32 + 1))[:size]


def sums(files):
    return "".join("%s  %s\n" % (sha(d), n) for n, d in sorted(files.items())).encode()


def release(v, draft=False, pre=False, leave_out=(), tag=None, day="2026-12-28"):
    """A release as the API gives it: the fields the fetcher reads, and some of those around them"""
    tag = tag or "v" + v
    names = [n for n in ("SHA256SUMS", "x6200_bb_fw_%s.bin" % v, "x6200_bb_fw_%s.elf" % v, "x6200_bb_fw_%s.xgf" % v)
             if n not in leave_out]
    return {"url": API.split("?")[0] + "/1", "html_url": "https://github.com/Guru-RF/X6200-Baseband/releases/tag/" + tag,
            "tag_name": tag, "target_commitish": "main", "name": v, "draft": draft, "immutable": False,
            "prerelease": pre, "created_at": day + "T08:48:11Z", "published_at": None if draft else day + "T09:12:11Z",
            "assets": [{"name": n, "state": "uploaded", "size": 1, "browser_download_url": FILES + tag + "/" + n}
                       for n in names],
            "body": "The base reports %s." % v}


def github(net, *rels, **files):
    """The API answering rels, and each release's files"""
    net.table[API] = json.dumps(list(rels)).encode()
    for r in rels:
        v = r["name"]
        f = {"x6200_bb_fw_%s.%s" % (v, e): xgf(v) + e.encode() * (e != "xgf") for e in ("bin", "elf", "xgf")}
        for a in r["assets"]:
            net.table[a["browser_download_url"]] = sums(f) if a["name"] == "SHA256SUMS" else f[a["name"]]


def xiegu(net, *versions):
    net.table[XIEGU] = "".join('<a href="https://xiegu.eu/?sdm_process_download=1&download_id=%d" class="x" title="X6200 '
                               'Firmware Upgrade v%s">Download</a>\n' % (100 + i, v) for i, v in enumerate(versions)).encode()


LIST = os.path.join(work, "base_releases.txt")


def the_list(*ours):
    """The image's list: our releases given, Xiegu's 1.0.8 after them"""
    with open(LIST, "w") as f:
        f.write("# VERSION BUILT XGF_NAME XGF_SIZE XGF_SHA256 ZIP_SIZE ZIP_SHA256 ZIP_URL\n")
        for v in ours:
            f.write("%s 2026-12-21 x6200_bb_fw_%s.xgf %d %s - - -\n" % (v, v, len(xgf(v)), sha(xgf(v))))
        f.write("1.0.8 2026-08-20 x6200_mcu_20260820141208.xgf 524288 %s 371310845 %s https://xiegu.eu/108.zip\n" % (
            "9" * 64, "c" * 64))
    fetch.LISTS = [LIST]


def run(net, *argv, out=None):
    """The fetcher as its command line runs it: its exit status, its lines, and its folder"""
    out = out or os.path.join(work, "out%d" % len(os.listdir(work)))
    said = io.StringIO()
    fetch.open_url = net
    net.asked = []
    with contextlib.redirect_stdout(said):
        try:
            rc = fetch.main(list(argv) + ["--out", out])
        except Exception as e:                      # as at the end of the fetcher itself
            print("failed: %s" % e)
            rc = 1
    return rc, said.getvalue(), out


def result(out):
    with open(os.path.join(out, "check.json")) as f:
        return json.load(f)


def kept(out):
    return sorted(n for n in os.listdir(out) if n != "check.json") if os.path.isdir(out) else []


def ours_txt(out):
    path = os.path.join(out, "ours.txt")
    return [r.split() for r in open(path) if not r.startswith("#")] if os.path.exists(path) else []


# ---- check ----------------------------------------------------------------------------------------------------------

# The three listed releases, newest first. Releases after these are made up.
LISTED = ("1.2.4-rfg3", "1.2.4-rfg1", "1.2.4-rfg0")
OUT = [release("1.2.4-rfg3", day="2026-12-27"), release("1.2.4-rfg1", day="2026-12-26"),
       release("1.2.4-rfg0", day="2026-12-21")]

the_list(*LISTED)
net = Net()
xiegu(net, "1.0.8", "1.0.7")
github(net, *OUT)
rc, said, out = run(net, "check", "--base", "1.0.8")
c = result(out)
expect(rc == 0 and c["ours_latest"] == "1.2.4-rfg3" and not c["ours_newer"] and c["ours_new"] == [] and
       c["latest"] == "1.0.8" and not c["newer"], "check: our newest release is in the list: nothing newer", said, c)
expect(net.asked == [XIEGU, API] and kept(out) == [],
       "check: it asks xiegu.eu's downloads page and our own release list, and brings no file", net.asked, kept(out))
for older in ("1.2.4-rfg1", "1.2.4-rfg0"):
    rc, said, out = run(net, "check", "--base", older)
    c = result(out)
    expect(rc == 0 and c["ours_latest"] == "1.2.4-rfg3" and c["ours_newer"] and c["ours_new"] == [] and
           "1.2.4-rfg3: NEWER than this base" in said, "      on %s, 1.2.4-rfg3 is newer, no new row" % older, said, c)
rc, said, out = run(net, "check", "--base", "1.2.4-rfg3")
c = result(out)
expect(rc == 0 and c["ours_latest"] == "1.2.4-rfg3" and not c["ours_newer"] and c["ours_new"] == [] and
       "NEWER" not in said, "      on 1.2.4-rfg3 itself: nothing newer", said, c)

github(net, release("1.2.4-rfg4"), *OUT)
rc, said, out = run(net, "check", "--base", "1.0.8")
c = result(out)
expect(rc == 0 and c["ours_latest"] == "1.2.4-rfg4" and c["ours_newer"] and c["ours_new"] == ["1.2.4-rfg4"] and
       "NEWER than the list's" in said, "check: a release after the list's newest is found, on a base of Xiegu's", said, c)
rc, said, out = run(net, "check", "--base", "1.2.4-rfg3")
expect(result(out)["ours_newer"] and "1.2.4-rfg4: NEWER than this base" in said, "      and on our 1.2.4-rfg3", said)
rc, said, out = run(net, "check", "--base", "1.2.4-rfg4")
c = result(out)
expect(not c["ours_newer"] and c["ours_new"] == ["1.2.4-rfg4"],
       "      a base that runs it already: listed still, but nothing newer", said, c)

the_list("1.2.4-rfg9", "1.2.4-rfg0")
github(net, *[release("1.2.4-rfg%d" % n) for n in (0, 9, 10)], release("1.2.5-rfg0"), release("1.2.3-rfg0"))
rc, said, out = run(net, "check", "--base", "1.0.8")
expect(result(out)["ours_new"] == ["1.2.5-rfg0", "1.2.4-rfg10"],
       "check: rfg10 after rfg9, 1.2.5-rfg0 after both, newest first; one older than the list's newest is not new", said)

the_list(*LISTED)
github(net, *OUT, release("1.2.4-rfg4", draft=True), release("1.2.4-rfg5", pre=True),
       release("1.2.4-rfg6", leave_out=("SHA256SUMS",)), release("1.2.4-rfg7", leave_out=("x6200_bb_fw_1.2.4-rfg7.xgf",)),
       release("1.2.5", tag="v1.2.5"), release("1.2.6-rfg0", tag="1.2.6-rfg0"), release("1.2.7-rfg0-test"),
       release("9.9.9-rfg0/../../../../gdyuldin"), release("1.22.333.4444-rfg55"))
rc, said, out = run(net, "check", "--base", "1.0.8")
expect(rc == 0 and result(out)["ours_new"] == [], "check: no draft, no pre-release, none without its .xgf or its "
       "SHA256SUMS, no other tag", said, result(out))

# ---- one site down, or both ------------------------------------------------------------------------------------------

github(net, release("1.2.4-rfg4"), *OUT)
xiegu(net, "1.0.9", "1.0.8")
rc, said, out = run(net, "check", "--base", "1.0.8")
first = result(out)
expect(first["newer"] and first["not_in_list"] == ["1.0.9"] and first["ours_newer"], "check: both have something newer",
       said, first)
xiegu_page = net.table.pop(XIEGU)
rc, said, out = run(net, "check", "--base", "1.0.8", out=out)
c = result(out)
expect(rc == 0 and c["xiegu_failed"] and c["latest"] == "1.0.9" and c["not_in_list"] == ["1.0.9"] and
       c["links"] == first["links"] and c["ours_new"] == ["1.2.4-rfg4"] and "ours_failed" not in c and
       "xiegu.eu: NOT CHECKED" in said, "check: xiegu.eu does not answer: its last word stays, GitHub is checked", said, c)
net.table[XIEGU] = xiegu_page
for what, answer in (("does not answer", None),
                     ("refuses (its rate limit)", urllib.error.HTTPError(API, 403, "rate limit exceeded", {}, None)),
                     ("answers something else", b'{"message": "Not Found"}'), ("answers a page", b"<!DOCTYPE html>"),
                     ("answers without an end", b" " * ((4 << 20) + 1)), ("has no release", b"[]"),
                     ("sends us to http", ("http://api.github.com/", json.dumps([release("1.2.4-rfg7")]).encode()))):
    net.table[API] = answer
    rc, said, out = run(net, "check", "--base", "1.0.8", out=out)
    c = result(out)
    expect(rc == 0 and c["ours_failed"] and c["ours_latest"] == "1.2.4-rfg4" and c["latest"] == "1.0.9" and
           "xiegu_failed" not in c and "GitHub: NOT CHECKED" in said,
           "check: GitHub %s: its last word stays, xiegu.eu is checked" % what, said, c)
before = open(os.path.join(out, "check.json")).read()
net.table.clear()
rc, said, out = run(net, "check", "--base", "1.0.8", out=out)
expect(rc == 1 and open(os.path.join(out, "check.json")).read() == before,
       "check: neither answers: exit 1, the last check stays as it was", said)

# ---- get ----------------------------------------------------------------------------------------------------------

the_list(*LISTED)
net = Net()
github(net, release("1.2.4-rfg5"), release("1.2.4-rfg4"), *OUT)
name = "x6200_bb_fw_1.2.4-rfg3.xgf"
for ask, v in (("1.2.4-rfg3", "1.2.4-rfg3"), ("ours", "1.2.4-rfg3"),
               ("1.2.4-rfg0", "1.2.4-rfg0"), ("1.2.4-rfg1", "1.2.4-rfg1")):
    f = "x6200_bb_fw_%s.xgf" % v
    rc, said, out = run(net, "get", ask)
    expect(rc == 0 and kept(out) == [f] and open(os.path.join(out, f), "rb").read() == xgf(v) and
           net.asked == [FILES + "v" + v + "/" + f] and "as the list has it" in said,
           "get %s: one in the list: that .xgf from its release, checked against the list, nothing else asked" % ask,
           said, net.asked, kept(out))
rc, said, out = run(net, "get", "1.2.4-rfg3", out=out)
expect(rc == 0 and kept(out) == ["x6200_bb_fw_1.2.4-rfg1.xgf", name], "      the newest beside the one before it", said,
       kept(out))
rc, said, out = run(net, "get", "1.2.4-rfg3", out=out)
expect(rc == 0 and "here already" in said and net.asked == [], "      a second time: here already, nothing asked", said)

new = "x6200_bb_fw_1.2.4-rfg4.xgf"
rc, said, out = run(net, "get", "1.2.4-rfg4")
line = ["1.2.4-rfg4", "2026-12-28", new, "680192", sha(xgf("1.2.4-rfg4")), "-", "-", "-"]
expect(rc == 0 and kept(out) == ["ours.txt", new] and open(os.path.join(out, new), "rb").read() == xgf("1.2.4-rfg4") and
       ours_txt(out) == [line] and net.asked == [API, FILES + "v1.2.4-rfg4/SHA256SUMS", FILES + "v1.2.4-rfg4/" + new],
       "get: a newer release: its .xgf checked against its own SHA256SUMS, kept, its line in ours.txt", said, net.asked,
       kept(out), ours_txt(out))
rc, said, out = run(net, "list", out=out)
expect(re.search(r"^1\.2\.4-rfg4 .* here$", said, re.M) and all(v in said for v in LISTED), "      it is one of the "
       "releases known then", said)
os.remove(os.path.join(out, new))
rc, said, out = run(net, "get", "1.2.4-rfg4", out=out)
expect(rc == 0 and new in kept(out) and net.asked == [FILES + "v1.2.4-rfg4/" + new], "      deleted, it comes again by "
       "that line", said, net.asked)
rc, said, out = run(net, "get", "1.2.4-rfg5", out=out)
expect(rc == 0 and [r[0] for r in ours_txt(out)] == ["1.2.4-rfg5", "1.2.4-rfg4"], "      the next one: its line first",
       said, ours_txt(out))
os.remove(os.path.join(out, "ours.txt"))
rc, said, out = run(net, "get", "1.2.4-rfg4", out=out)
expect(rc == 0 and ours_txt(out) == [line] and "here already" in said and FILES + "v1.2.4-rfg4/" + new not in net.asked,
       "      its file here without its line (ours.txt lost): the line again, not the file", said, net.asked)

good = dict(net.table)
for what, url, answer, why in (
        ("a damaged download", new, xgf("1.2.4-rfg4")[:-1] + b"\0", "NOT KEPT: what came is 680192 bytes"),
        ("cut short", new, xgf("1.2.4-rfg4")[:300000], "NOT KEPT: what came is 300000 bytes"),
        ("over 896 KiB", new, xgf("1.2.4-rfg4", 917520), "over 917504 bytes"),
        ("sent on to http", new, ("http://x/", xgf("1.2.4-rfg4")), "not https"),
        ("no answer", new, None, "no answer"),
        ("a SHA256SUMS for another file", "SHA256SUMS", sums({"x6200_bb_fw_1.2.4-rfg4.bin": b""}), "has no sum for it"),
        ("a SHA256SUMS with two sums for it", "SHA256SUMS", sums({new: b"1"}) + sums({new: xgf("1.2.4-rfg4")}),
         "has no sum for it"),
        ("no SHA256SUMS", "SHA256SUMS", urllib.error.HTTPError("", 404, "Not Found", {}, None), "404")):
    net.table = dict(good)
    net.table[FILES + "v1.2.4-rfg4/" + url] = answer
    rc, said, out = run(net, "get", "1.2.4-rfg4")
    expect(rc == 1 and kept(out) == [] and "failed: " in said and why in said,
           "get: %s: nothing is kept, and it says so" % what, said, kept(out))
    if what == "a damaged download":
        expect("NOT KEPT" in said and sha(xgf("1.2.4-rfg4")) in said and sha(answer) in said, "      with both sums", said)
net.table = dict(good)
net.table[FILES + "v1.2.4-rfg3/" + name] = xgf("1.2.4-rfg3") + b"0123456789abcdef"
rc, said, out = run(net, "get", "1.2.4-rfg3")
expect(rc == 1 and kept(out) == [] and "the list has" in said, "get: one in the list that comes with another sum: nothing "
       "is kept", said, kept(out))
net.table = dict(good)
listed = open(LIST).read()
with open(LIST, "w") as f:
    f.write(listed.replace(" 680192 ", " 680176 "))
rc, said, out = run(net, "get", "1.2.4-rfg3")
expect(rc == 1 and kept(out) == [] and "NOT KEPT" in said, "      or with another size than the list has", said, kept(out))
the_list(*LISTED)

os.makedirs(os.path.join(work, "damaged"))
with open(os.path.join(work, "damaged", name), "wb") as f:
    f.write(b"another build")
rc, said, out = run(net, "get", "1.2.4-rfg3", out=os.path.join(work, "damaged"))
beside = "x6200_bb_fw_1.2.4-rfg3-%s.xgf" % sha(xgf("1.2.4-rfg3"))[:8]
expect(rc == 0 and kept(out) == sorted([name, beside]) and open(os.path.join(out, name), "rb").read() == b"another build",
       "get: another file of that name stays as it is, the right one beside it", said, kept(out))
rc, said, out = run(net, "get", "1.2.4-rfg7")
expect(rc == 2 and kept(out) == [], "get: a version no release has: exit 2", said)
rc, said, out = run(net, "get", "1.2.4")
expect(rc == 2 and net.asked == [], "get 1.2.4, gdyuldin's own: not one of ours, nothing is asked anywhere", said, net.asked)

# An image that has the release since: its line is the one that counts
out = os.path.join(work, "updated")
os.makedirs(out)
with open(os.path.join(out, "ours.txt"), "w") as f:
    f.write("# ours.txt\n1.2.4-rfg4 2026-12-28 %s 680192 %s - - -\n1.2.4 2026-12-01 x6200_bb_fw.xgf 679344 %s - - -\n"
            "1.2.4-rfg5 2026-12-30 mine.xgf 16 %s - - -\n1.2.4-rfg6 2026-1" % (new, "0" * 64, "e" * 64, "1" * 64))
the_list("1.2.4-rfg4", *LISTED)
rels = fetch.releases(out)
expect([(r["version"], r["xgf_sha256"]) for r in rels if fetch.is_ours(r)] ==
       [(v, sha(xgf(v))) for v in ("1.2.4-rfg4",) + LISTED] and len(rels) == len(LISTED) + 2,
       "ours.txt: a release the list has is the list's; no line with another's version or name, or cut short", rels)

# ---- the published file, and who is asked --------------------------------------------------------------------------------

if len(sys.argv) > 2:
    fetch.LISTS = [os.path.join(TOP, "rootfs/usr/share/x6100/base_releases.txt")]
    real = open(sys.argv[2], "rb").read()
    net = Net()
    net.table[FILES + "v1.2.4-rfg3/" + name] = real
    rc, said, out = run(net, "get", "1.2.4-rfg3")
    expect(rc == 0 and open(os.path.join(out, name), "rb").read() == real, "get 1.2.4-rfg3 with the published file and "
           "OpenX6X00's own list: kept", said)
    net.table[FILES + "v1.2.4-rfg3/" + name] = real[:-1] + bytes([real[-1] ^ 1])
    rc, said, out = run(net, "get", "1.2.4-rfg3")
    expect(rc == 1 and kept(out) == [], "      one bit of it changed: not kept", said)
source = open(FETCH).read()
expect(set(re.findall(r"github\.com/(?:repos/)?([\w.-]+/[\w.-]+)", source)) == {"Guru-RF/X6200-Baseband"},
       "the fetcher knows one repository on GitHub, Guru-RF/X6200-Baseband")
expect(not re.search(r"authorization|token|api[_-]?key", source, re.I), "      and sends it no key")

print("our releases on GitHub (fixture): all pass" if not fails else "OUR RELEASES ON GITHUB: %d FAILED" % fails)
sys.exit(fails != 0)
