#!/bin/bash
# VerityRF is its own GPL-3.0-or-later program. Build after tools/xara/build.sh
# for its pinned Rust installation. Only the executable path goes to stdout.
set -euo pipefail
exec 3>&1 1>&2
here=$(cd "$(dirname "$0")" && pwd)
cache=$HOME/.cache/openx6x00
rust=$cache/rust-1.99.1
version=0.1.28
url=https://modem.verityrf.com/$version/verityrf-$version-source.tar.gz
sha=e8390d010ef9812feb0e29fcb36bb212b73aad8d3fbd53cd2dcbacd14fd812f1
case ${1:-} in
    --host) target=x86_64-unknown-linux-gnu; linker=cc ;;
    "") target=armv7-unknown-linux-gnueabihf; linker=${CC:?set CC to the radio cross gcc} ;;
    *) echo "usage: $0 [--host]"; exit 2 ;;
esac
[ -x "$rust/bin/cargo" ] || { echo "Run tools/xara/build.sh --host first for Rust 1.99.1"; exit 1; }
key=$( (cat "$here"/{build.sh,socket.patch,x6x00.rs}; "$linker" --version; "$linker" -dumpmachine) | sha256sum | cut -c1-16)
base=$cache/verityrf
out=$base/$version-$target-$key
if [ -x "$out/verityrf" ]; then echo "$out/verityrf" >&3; exit 0; fi
mkdir -p "$base"
tmp=$(mktemp -d "$base/build.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
archive=$base/$version.tar.gz
if ! echo "$sha  $archive" | sha256sum -c --status; then
    if command -v curl >/dev/null; then
        curl -fsSL --retry 3 "$url" -o "$tmp/source"
    else
        wget -q -O "$tmp/source" "$url"
    fi
    echo "$sha  $tmp/source" | sha256sum -c -
    mv "$tmp/source" "$archive"
fi
tar xzf "$archive" -C "$tmp"
cd "$tmp/verityrf-$version"
git apply "$here/socket.patch"
cp "$here/x6x00.rs" crates/verityrf-audio/src/
for var in $(compgen -e); do
    case $var in CARGO_*|RUSTC*|RUSTDOC*|RUSTFLAGS|RUSTUP_*) unset "$var" ;; esac
done
export PATH=$rust/bin:$PATH RUSTC=$rust/bin/rustc CARGO_HOME=$base/cargo CARGO_TARGET_DIR=$tmp/target
# The first image build has only a toolchain here, no target zlib yet.
export LIBZ_SYS_STATIC=1 VERITYRF_NO_HAMLIB=1 CARGO_PROFILE_RELEASE_STRIP=symbols
export RUSTFLAGS="--remap-path-prefix=$tmp=/build --remap-path-prefix=$CARGO_HOME=/cargo"
export "CARGO_TARGET_$(echo "$target" | tr a-z- A-Z_)_LINKER=$linker"
export "CC_${target//-/_}=$linker"
if [ "$target" = armv7-unknown-linux-gnueabihf ]; then
    export "AR_${target//-/_}=${linker%gcc}ar"
fi
args=(-p verityrf --target "$target" --no-default-features)
cargo build --locked --release --bin verityrf "${args[@]}"
bin=$tmp/target/$target/release/verityrf
if [ "$target" = armv7-unknown-linux-gnueabihf ]; then
    elf=${linker%gcc}readelf
    command -v "$elf" >/dev/null || elf=readelf
    "$elf" -h "$bin" | grep -q 'Machine:.*ARM'
    for lib in $("$elf" -d "$bin" | sed -n 's/.*(NEEDED).*\[\(.*\)\]$/\1/p'); do
        case "$lib" in
            libc.so.6|libm.so.6|libgcc_s.so.1|ld-linux-armhf.so.3) ;;
            *) echo "Unexpected dependency: $lib"; exit 1 ;;
        esac
    done
fi

doc=$tmp/install/doc
mkdir -p "$doc"
cp LICENSE "$doc/"
gzip -9nc "$rust/share/doc/rust/COPYRIGHT-library.html" >"$doc/rust-std-COPYRIGHT.html.gz"
cargo tree --frozen "${args[@]}" -e normal --prefix none --format '{p} {l}' |
    grep -v ' (/' | sed 's/ (\*)$//' | sort -u >"$tmp/crates"
{
    echo "VerityRF $version, modified 2026-12-30 for OpenX6X00 Winlink audio and PTT"
    echo "Source: $url (SHA-256 $sha), plus tools/verityrf in this firmware's source."
    echo "https://github.com/Guru-RF/OpenX6X00/tree/main/tools/verityrf"
    while read -r name ver licence; do
        dir=("$CARGO_HOME"/registry/src/*/"$name-${ver#v}")
        printf '\n==== %s %s (%s)\n\n' "$name" "$ver" "$licence"
        for f in LICENSE-MIT LICENSE-MIT.md LICENSE LICENSE.txt license; do
            if [ -f "$dir/$f" ]; then break; fi
        done
        cat "$dir/$f"
        if [ -f "$dir/LICENSE-UNICODE" ]; then cat "$dir/LICENSE-UNICODE"; fi
        if [ "$name" = libz-sys ]; then cat "$dir/src/zlib/LICENSE"; fi
    done <"$tmp/crates"
} >"$doc/THIRD-PARTY"
cp "$bin" "$tmp/install/verityrf"
mv -T "$tmp/install" "$out" || test -x "$out/verityrf"
echo "$out/verityrf" >&3
