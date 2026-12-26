#!/bin/bash
# OpenX6X00 - hfcast-engine (the VOACAP prediction engine ported from Fortran to Rust:
# https://github.com/jonathanmcsweet/hfcast-engine) for the radios: one ARMv7 binary, built with the official Rust
# toolchain at the pinned version (Rust 1.99.1, the same one tools/xara caches and uses; hfcast needs 1.87 or
# newer), from the pinned commit's source (GitHub's tarball of it, which carries the coefficient files the published
# crate excludes) with our patches for hfcast-predict, a std-only server for Pat's voacap-api engine
# (issue #153). The server reads the transmit power from Pat's antenna cards (tools/pat 0018).
#
#   CC=<the radios' gcc> tools/hfcast/build.sh    prints the binary's path on stdout, and nothing else
#   tools/hfcast/build.sh --host                  the same for this PC (x86_64 Linux), for tools/pat's tests
#   tools/hfcast/build.sh --test                  the server's own tests (cargo test of the patched bin), on this PC
#
# buildroot/local-build.sh runs it (in the build container and on the GitHub runner) with CC set to the buildroot
# tree's own cross gcc (glibc 2.36, the GUI's toolchain) and gives the path to the GUI's CMake (-DHFCAST_BINARY),
# which installs it as /usr/bin/hfcast-predict and the doc/ beside it (hfcast's licence, its NOTICE and
# docs/licence.md on the coefficient data, and the Rust standard library's notices) in
# /usr/share/x6100/licenses/hfcast. hfcast has no dependencies on purpose, so there are no crates to fetch: the
# pinned tarball and the toolchain are the whole input. Everything is kept in $HOME/.cache/openx6x00: the toolchain
# (shared with tools/xara), the source tarball and the binary, under a name made of the hfcast version and commit,
# the Rust version, the target and the hash of the patches, of this script and of the linker. A second run with
# nothing changed prints that path and downloads nothing.
#
# Copyright (c) 2026 OpenX6X00 contributors (issue #153); hfcast-engine itself is Apache-2.0, see UPSTREAM.md.
set -eo pipefail
exec 3>&1 1>&2          # stdout is the binary's path only: everything else goes to stderr

HERE=$(cd "$(dirname "$0")" && pwd)
# v2.14.0, tagged 3 August 2026 (its Cargo.toml says 2.14.0). The SHA-256 is the tar in GitHub's tarball of the
# commit, which any clone gives back: git archive --format=tar --prefix=hfcast-engine-$HFCAST_COMMIT/ $HFCAST_COMMIT
HFCAST_VER=2.14.0
HFCAST_COMMIT=f9782529dcd2e40d67eba6725687c69124dab1c1
HFCAST_URL=https://codeload.github.com/jonathanmcsweet/hfcast-engine/tar.gz/$HFCAST_COMMIT
HFCAST_TAR_SHA256=bc9992fd8be7b4efe5919b744394480d78aa6e6337263c8c77dbf0bc8ad5fa56
# Rust 1.99.1 (2026-10-15), as tools/xara pins it (hfcast's .rust-version asks for 1.87). The hashes are
# static.rust-lang.org's (<file>.sha256), the same four parts tools/xara fetches into the same directory.
RUST_VER=1.99.1
RUST_URL=https://static.rust-lang.org/dist
RUST_PARTS=(
    "rustc-$RUST_VER-x86_64-unknown-linux-gnu 2ff05ff9c08a90861e7f6e4065b40a8b87463b4576186fd613871c3e37f2091f"
    "cargo-$RUST_VER-x86_64-unknown-linux-gnu 53f3521949404d595efb06a55c12c5658d4ed1c75566f33d3d514eaebe70bd8a"
    "rust-std-$RUST_VER-x86_64-unknown-linux-gnu 109b074225bf5b9ea3820890876bfdf4ed161adbfaf94b2b4b5984c85ee5d958"
    "rust-std-$RUST_VER-armv7-unknown-linux-gnueabihf 53fdf6581a24f510def5173813a0d23518a8cde547b9fbf4876499f19feda18c"
)
GLIBC_MAX=2.36          # the radios' (buildroot 2023.02, both trees)

HOST=0 TEST=0
case "$1" in
    "") ;;
    --host) HOST=1 ;;
    --test) HOST=1 TEST=1 ;;
    *) echo "usage: [CC=<cross gcc>] tools/hfcast/build.sh [--host|--test]"; exit 2 ;;
esac
[ "$(uname -m)" = x86_64 ] || { echo "tools/hfcast/build.sh: the pinned Rust toolchain is for x86_64 hosts, not $(uname -m)"; exit 1; }

if [ $HOST = 1 ]; then
    TARGET=x86_64-unknown-linux-gnu
    LINKER=${CC:-cc}
else
    TARGET=armv7-unknown-linux-gnueabihf
    LINKER=${CC:-}
    [ -n "$LINKER" ] || { echo "tools/hfcast/build.sh: CC must name the radios' gcc (arm-buildroot-linux-gnueabihf-gcc)"; exit 1; }
    case "$("$LINKER" -dumpmachine)" in
        arm*-linux-gnueabihf) ;;
        *) echo "tools/hfcast/build.sh: $LINKER is not a gcc for arm-linux-gnueabihf"; exit 1 ;;
    esac
fi
command -v "$LINKER" > /dev/null || { echo "tools/hfcast/build.sh: no $LINKER"; exit 1; }

CACHE=$HOME/.cache/openx6x00
RUST=$CACHE/rust-$RUST_VER
DL=$CACHE/hfcast/dl
PATCHES=("$HERE"/patches/*.patch)
[ -e "${PATCHES[0]}" ] || PATCHES=()
# The linker is part of the result: its version and target, and its C library's
KEY=$( (cat "${PATCHES[@]}" "$HERE/build.sh"; "$LINKER" --version | head -1; "$LINKER" -dumpmachine
        cat "$("$LINKER" -print-file-name=libc.so.6)" 2> /dev/null || true) | sha256sum | cut -c1-12)
OUT=$CACHE/hfcast/hfcast-$HFCAST_VER-${HFCAST_COMMIT:0:12}-rust$RUST_VER-$TARGET-$KEY/hfcast-predict

if [ $TEST = 0 ] && [ -x "$OUT" ] && [ -f "$(dirname "$OUT")/doc/LICENSE" ]; then
    echo "== hfcast $HFCAST_VER, commit ${HFCAST_COMMIT:0:12} (Rust $RUST_VER, $TARGET, patches $KEY): built already"
    echo "$OUT" >&3
    exit 0
fi
mkdir -p "$DL"

sha() {   # FILE [tar]: its SHA-256, or with tar the SHA-256 of the tar in the gzip FILE
    if [ "$2" = tar ]; then gunzip -c "$1" 2> /dev/null; else cat "$1"; fi | sha256sum | cut -d' ' -f1
}

fetch() {   # URL FILE SHA256 [tar]: downloaded once, kept only with the pinned hash (with tar: of the tar in it)
    [ -f "$2" ] && [ "$(sha "$2" $4)" = "$3" ] && return 0
    echo "== $1"
    if command -v curl > /dev/null; then
        curl -fsSL --retry 3 -o "$2.tmp.$$" "$1"
    else
        wget -q -O "$2.tmp.$$" "$1"
    fi
    [ "$(sha "$2.tmp.$$" $4)" = "$3" ] \
        || { echo "tools/hfcast/build.sh: $1 does not have the pinned SHA-256"; rm -f "$2.tmp.$$"; exit 1; }
    mv -f "$2.tmp.$$" "$2"
}

# The toolchain: rustc, cargo and the two standard libraries (this PC's for build scripts, the target's), each
# part unpacked into one directory, as rustup would. Shared with tools/xara: an xara build has it already.
if [ ! -x "$RUST/bin/cargo" ]; then
    T=$(mktemp -d "$CACHE/rust-$RUST_VER.tmp.XXXXXX")
    trap 'rm -rf "$T"' EXIT     # a download or unpack that fails leaves nothing in the cache
    mkdir "$T/root"
    for p in "${RUST_PARTS[@]}"; do
        name=${p% *}
        fetch "$RUST_URL/$name.tar.xz" "$DL/$name.tar.xz" "${p#* }"
        tar xJf "$DL/$name.tar.xz" -C "$T"
        for c in $(cat "$T/$name/components"); do
            (cd "$T/$name/$c" && tar cf - --exclude=manifest.in .) | tar xf - -C "$T/root"
        done
        rm -rf "${T:?}/$name"
    done
    # Moved into place whole (a build next to this one may have done it in the meantime)
    [ -x "$RUST/bin/cargo" ] || { rm -rf "$RUST"; mv "$T/root" "$RUST"; }
    rm -rf "$T"
    trap - EXIT
fi
"$RUST/bin/rustc" --version | grep -q "^rustc $RUST_VER " \
    && "$RUST/bin/cargo" --version | grep -q "^cargo $RUST_VER " \
    && [ -d "$RUST/lib/rustlib/$TARGET/lib" ] \
    || { echo "tools/hfcast/build.sh: $RUST is not Rust $RUST_VER with $TARGET"; exit 1; }

fetch "$HFCAST_URL" "$DL/hfcast-$HFCAST_COMMIT.tar.gz" $HFCAST_TAR_SHA256 tar

SRC=$(mktemp -d "$CACHE/hfcast/src.XXXXXX")
trap 'rm -rf "$SRC"' EXIT
echo "== hfcast $HFCAST_VER, commit $HFCAST_COMMIT"
tar xzf "$DL/hfcast-$HFCAST_COMMIT.tar.gz" -C "$SRC"
cd "$SRC/hfcast-engine-$HFCAST_COMMIT"
for p in "${PATCHES[@]}"; do
    echo "   $(basename "$p")"
    git apply "$p"
done

# Rust as pinned and nothing else: no rustup, no flags, wrappers or directories from the environment
for v in $(compgen -e); do
    case $v in CARGO_*|RUSTC*|RUSTDOC*|RUSTFLAGS|RUSTUP_*) unset "$v" ;; esac
done
export PATH=$RUST/bin:$PATH RUSTC=$RUST/bin/rustc
export CARGO_HOME=$CACHE/hfcast/cargo CARGO_TARGET_DIR=$SRC/target
T_VAR=CARGO_TARGET_$(echo $TARGET | tr a-z- A-Z_)_LINKER
export "$T_VAR=$LINKER"
# The binary names neither this build's directory nor the cache's; no symbols
export RUSTFLAGS="--remap-path-prefix=$SRC=/build --remap-path-prefix=$CARGO_HOME=/cargo"
export CARGO_PROFILE_RELEASE_STRIP=symbols
# Nor from a cargo config file: cargo reads one in each parent of the build's directory and in its CARGO_HOME, and
# one there (a [source] mirror, [build] flags or a wrapper) would change what is built. hfcast has no dependencies,
# so nothing is fetched either way; the check stays because the cache lives in $HOME like xara's.
CONFIGS=("$CARGO_HOME/config.toml" "$CARGO_HOME/config")
d=$(cd .. && pwd -P)
while :; do
    CONFIGS+=("${d%/}/.cargo/config.toml" "${d%/}/.cargo/config")
    [ "$d" = / ] && break
    d=$(dirname "$d")
done
for f in "${CONFIGS[@]}"; do
    [ ! -e "$f" ] \
        || { echo "tools/hfcast/build.sh: cargo would read $f, which can change what it builds: move it aside"; exit 1; }
done

echo "== Cargo.lock as it is (hfcast has no dependencies)"
cargo fetch --locked --target $TARGET

if [ $TEST = 1 ]; then
    echo "== cargo test (the patched server)"
    cargo test --frozen --release --features embedded-coefficients --bin hfcast-predict
    exit 0
fi

echo "== $TARGET binary"
# No embedded-coefficients here on purpose: the CCIR Report 322/340 maps in the pinned tarball are not ours to
# ship in a firmware image while their redistribution status is open (docs/licence.md, NOTICE). The binary reads
# them at run time from the operator's coefficient directory (hfcast-predict --coeffs, staged by
# fetch_ccir_data.py); a radio without the set simply shows no predicted quality. The PC test build keeps the
# feature: it runs from the source checkout, which carries the files, and does not leave the machine.
cargo build --frozen --release --bin hfcast-predict --target $TARGET
BIN=$SRC/target/$TARGET/release/hfcast-predict

# The notices that go with the binary: hfcast's Apache-2.0 licence, its NOTICE (what the coefficient data
# is, array by array), its docs/licence.md (how that data was measured and what it does not settle) and the Rust
# standard library's notices. There are no crates: hfcast takes no dependencies on purpose.
DOC=$SRC/doc
mkdir "$DOC"
cp LICENSE "$DOC/LICENSE"
cp NOTICE "$DOC/NOTICE"
cp docs/licence.md "$DOC/licence.md"
gzip -9 -n -c "$RUST/share/doc/rust/COPYRIGHT-library.html" > "$DOC/rust-std-COPYRIGHT.html.gz"
echo "== notices: LICENSE, NOTICE, licence.md, rust-std-COPYRIGHT.html.gz"

if [ $HOST = 0 ]; then
    READELF=${LINKER%gcc}readelf
    command -v "$READELF" > /dev/null || READELF=readelf
    # A 32-bit little-endian ELF (7f 'E' 'L' 'F' 01 01) for ARM (e_machine 0x28, bytes 18-19)
    ELF=$(od -An -tx1 -N20 "$BIN" | tr -d ' \n')
    [ "${ELF:0:12}" = 7f454c460101 ] && [ "${ELF:36:4}" = 2800 ] \
        || { echo "tools/hfcast/build.sh: the result is not a 32-bit ARM ELF"; exit 1; }
    # What the radios have: the C library only
    NEEDED=$("$READELF" -dW "$BIN" | sed -n 's/.*(NEEDED).*\[\(.*\)\]$/\1/p' | sort | tr '\n' ' ')
    for n in $NEEDED; do
        case $n in libc.so.6|libm.so.6|libgcc_s.so.1|ld-linux-armhf.so.3) ;;
            *) echo "tools/hfcast/build.sh: the binary needs $n, which the radios may not have"; exit 1 ;;
        esac
    done
    GLIBC=$("$READELF" --dyn-syms -W "$BIN" | grep -o 'GLIBC_[0-9.]*' | sed 's/GLIBC_//' | sort -uV | tail -1)
    [ "$(printf '%s\n%s\n' "$GLIBC" $GLIBC_MAX | sort -V | tail -1)" = $GLIBC_MAX ] \
        || { echo "tools/hfcast/build.sh: the binary needs glibc $GLIBC, the radios have $GLIBC_MAX"; exit 1; }
    echo "== needs $NEEDED(glibc $GLIBC at most)"
fi
mkdir -p "$(dirname "$OUT")"
rm -rf "$(dirname "$OUT")/doc"
mv "$DOC" "$(dirname "$OUT")/doc"
mv -f "$BIN" "$OUT.tmp.$$"
mv -f "$OUT.tmp.$$" "$OUT"
echo "== $(wc -c < "$OUT") bytes, sha256 $(sha256sum "$OUT" | cut -d' ' -f1)"
echo "$OUT" >&3
