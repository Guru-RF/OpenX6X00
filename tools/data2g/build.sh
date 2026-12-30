#!/bin/bash
# stdout is the executable for the GUI's install rule. Use --host for tools/winlink.
set -euo pipefail
exec 3>&1 1>&2
here=$(cd "$(dirname "$0")" && pwd)
rev=e6f22a50d6c42ac737b74a7e761cab526595fc76  # v1.0.1
sha=f7a41779e537eaf95e9eaaf75f0ba8fd1f45fb73c6b1b78974c4b84e96edd253
cache=$HOME/.cache/openx6x00/data2g
mkdir -p "$cache"
archive=$cache/$rev.tar.gz
if [[ ! -f $archive ]]; then
    tmp=$(mktemp "$cache/download.XXXXXX")
    trap 'rm -f "$tmp"' EXIT
    curl -fsSL --retry 3 "https://codeload.github.com/arodland/Data2G/tar.gz/$rev" -o "$tmp"
    echo "$sha  $tmp" | sha256sum -c -
    mv "$tmp" "$archive"
fi
echo "$sha  $archive" | sha256sum -c -
src=$cache/$rev
if [[ ! -d $src ]]; then
    tmp=$(mktemp -d "$cache/source.XXXXXX")
    trap 'rm -rf "$tmp"' EXIT
    tar xzf "$archive" -C "$tmp" --strip-components=1
    mv -T "$tmp" "$src" || test -d "$src"
fi

args=()
if [[ ${1:-} == --host ]]; then
    CXX=${CXX:-g++}
else
    : "${CXX:?set CXX to Buildroot arm-buildroot-linux-gnueabihf-g++}"
    [[ $("$CXX" -dumpmachine) == arm*-linux-gnueabihf ]]
    args+=(-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=arm
           -DCMAKE_SYSROOT="$("$CXX" -print-sysroot)" -DCMAKE_CXX_FLAGS=-Wno-psabi)
fi
key=$(printf '%s\n' "$here" "$CXX" "$("$CXX" -dumpfullversion)" "${args[@]}" | sha256sum | cut -c1-16)
out=$cache/build-$rev-$key
cmake -S "$here" -B "$out" -DCMAKE_CXX_COMPILER="$CXX" -DCMAKE_BUILD_TYPE=Release \
    -DDATA2G_SOURCE="$src" "${args[@]}"
cmake --build "$out" --target x6x00-data2g -j "${JOBS:-4}"
mkdir -p "$out/doc"
cp "$src"/LICENSE{,_exception,_ion} "$here/UPSTREAM.md" "$out/doc/"
sed -n '1,/^\*\//p' "$src/native/third_party/pocketfft/pocketfft_hdronly.h" > "$out/doc/LICENSE_pocketfft"
echo "$out/x6x00-data2g" >&3
