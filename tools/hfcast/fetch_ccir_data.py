#!/usr/bin/env python3
"""Fetch the CCIR coefficient maps hfcast-predict predicts the gateway list with (#153).

The radio ships none of them. The twelve monthly maps and the foF2 map are the
CCIR Report 322 and Report 340 data (hfcast-engine's NOTICE lists them array by
array); until their redistribution is settled they are not ours to put in a
firmware image. This script runs on YOUR PC, downloads the pinned hfcast-engine
source tarball straight from its own GitHub repository, checks the tarball's
SHA-256, writes the thirteen files and checks each one against this manifest.
Nothing here is committed to OpenX6X00 and the radio downloads nothing itself.

    python3 fetch_ccir_data.py                  # stages ./hfcast/coeffs/
    python3 fetch_ccir_data.py --dest /tmp/x    # another target

Then put the hfcast/ folder where the radio reads it:

    SD card  — copy it to the card's root, it becomes /mnt/hfcast/coeffs
    on the radio — copy it to /hfcast, the maps land in /hfcast/coeffs

x6100-winlink starts hfcast-predict as soon as a complete set is there, and the
gateway list gains its predicted-quality column within the hour. Without the
set everything else on the radio works exactly as before, column hidden; the
Winlink page's predictions log says the same.

The ITU publishes this same coefficient set itself (github.com/ITU-R-Study-Group-3/ITU-R-HF,
P533/Data COEFF01W..12W) under a free-use statement for implementers of the
Recommendations — in a different binary container that this engine does not
read; the VOACAP files staged here are the same coefficients in the container
VOACAP and voacapl use. See tools/hfcast/UPSTREAM.md.
"""

import argparse
import gzip
import hashlib
import io
import os
import sys
import tarfile
import urllib.request

# The same pin tools/hfcast/build.sh builds against: hfcast-engine v2.14.0, and
# the SHA-256 of the tar inside GitHub's tarball of that commit (build.sh checks
# it the same way). Keep the two in step when the pin moves.
HFCAST_COMMIT = "f9782529dcd2e40d67eba6725687c69124dab1c1"
TARBALL_URL = f"https://codeload.github.com/jonathanmcsweet/hfcast-engine/tar.gz/{HFCAST_COMMIT}"
TARBALL_TAR_SHA256 = "bc9992fd8be7b4efe5919b744394480d78aa6e6337263c8c77dbf0bc8ad5fa56"

# The set a CCIR method-30 prediction reads, measured from this pinned commit:
# name, size in bytes, SHA-256.
MANIFEST = {
    "coeff01w.bin": (38552, "ac032273a96d3c6d70b9df85162d8b59519a8b2a653349062509b68ce51067fc"),
    "coeff02w.bin": (38552, "c9fc358e9870299fc2ab7f1bc5151c15f0f2e98e94a7e1895abba67d48059a57"),
    "coeff03w.bin": (38552, "1993d8d6fd42cefba4cd5d2bb6a7c5df28f29551b0cbb4dd8002d0e5ff023070"),
    "coeff04w.bin": (38552, "c65322e7302a7b52015233ea05e39c88f0e6efddade679a25926d3b8609710d3"),
    "coeff05w.bin": (38552, "165d025bcd7345de6b954c3eeacb5aa5aadffcf02105b4dbbb15ba64f992818f"),
    "coeff06w.bin": (38552, "5f8b6439b5e0db94437817da06895cbe45cefa346461d4b9d3db8a9749d9aa85"),
    "coeff07w.bin": (38552, "5b69867018897ed9be26ec48615174cfd0c76dc8927d5ebc868273537a7b0da3"),
    "coeff08w.bin": (38552, "104ea8c5707f281afceec169d08bf4b804fdbbba8b2b44cdae1b63a350ec2e60"),
    "coeff09w.bin": (38552, "97ea78f802896bd033c0b563c11cc550b304c498a8689d351e824e5033db9801"),
    "coeff10w.bin": (38552, "7a7557c1c8100c2842c8c30dd83844d80ea958cf4cd080ccbbe56eadbfb91abc"),
    "coeff11w.bin": (38552, "144e0e4fbdeff474ce1feb65fffebe48b639435c99db939421814a1c9a4354ab"),
    "coeff12w.bin": (38552, "b78e44b1b13c557f7f43d48d48a24a13a6f05388a81647890857ff632d1e4d7c"),
    "fof2CCIR.daw": (94848, "bd78d04018c07996b0427b2da60b5a95471f74c832862fed93ebddee10437f7f"),
}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def fetch(url: str) -> bytes:
    print(f"== {url}")
    with urllib.request.urlopen(url, timeout=120) as r:   # noqa: S310: fixed https URL
        return r.read()


def main() -> int:
    ap = argparse.ArgumentParser(description="Stage the CCIR coefficient maps hfcast-predict reads (#153)")
    ap.add_argument("--dest", default="hfcast", help="target root; the maps go to DEST/coeffs (default ./hfcast)")
    args = ap.parse_args()

    raw = fetch(TARBALL_URL)
    tar = gzip.decompress(raw)
    got = sha256(tar)
    if got != TARBALL_TAR_SHA256:
        print(f"the tarball's tar is {got}, the pin says {TARBALL_TAR_SHA256}: refusing to use it", file=sys.stderr)
        return 1

    out = os.path.join(args.dest, "coeffs")
    os.makedirs(out, exist_ok=True)
    written = {}
    with tarfile.open(fileobj=io.BytesIO(tar)) as t:
        for m in t.getmembers():
            name = os.path.basename(m.name)
            if name in MANIFEST and m.isfile() and m.name.endswith("embedded/coeffs/" + name):
                member = t.extractfile(m)
                if member is None:
                    print(f"{name}: unreadable in the tarball", file=sys.stderr)
                    return 1
                data = member.read()
                size, want = MANIFEST[name]
                if len(data) != size or sha256(data) != want:
                    print(f"{name}: {len(data)} bytes, sha {sha256(data)[:16]}… — not the pinned set", file=sys.stderr)
                    return 1
                with open(os.path.join(out, name), "wb") as f:
                    f.write(data)
                written[name] = len(data)

    for name, (size, _) in MANIFEST.items():
        if name not in written:
            print(f"{name}: not in the tarball — the pin and this manifest disagree", file=sys.stderr)
            return 1

    total = sum(written.values())
    print(f"== {len(written)} files, {total} bytes, each checked against this manifest, in {out}")
    print(f"now put {os.path.abspath(args.dest)}/ on the radio's SD card (it reads /mnt/hfcast/coeffs),")
    print("or copy it onto the radio so the maps sit in /hfcast/coeffs. The gateway list picks the")
    print("quality column up on its own; the Winlink predictions log says the same until then.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
