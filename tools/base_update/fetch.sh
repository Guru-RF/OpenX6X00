#!/bin/bash
#
# Fetches X6200 base firmware into build/base_update, by rootfs/usr/sbin/x6x00-base-fetch (the radio's own fetcher,
# run here). Xiegu's: its update zip streamed from xiegu.eu and the base file taken out of it as it goes by (the zip's
# card image, its FAT partition, rootfs.tar, ./usr/firmware/*.xgf). Neither the zip (370 MB) nor the card image is
# kept; the download stops once the file is through (about two thirds of the zip). OpenX6X00's own: the .xgf of a
# release of Guru-RF/X6200-Baseband on GitHub. Each file is checked against rootfs/usr/share/x6100/base_releases.txt
# (size, SHA-256); Xiegu's are kept with its release note (FILE.xgf.txt).
#
#     tools/base_update/fetch.sh                 the latest of Xiegu's in the list (1.0.8)
#     tools/base_update/fetch.sh 1.0.6           a release in the list: 1.0.3, 1.0.6, 1.0.7 (xiegu.eu's), 1.0.8, and
#                                                OpenX6X00's own (1.2.4-rfg3, 1.2.4-rfg1, 1.2.4-rfg0)
#     tools/base_update/fetch.sh ours            the latest of OpenX6X00's own in the list
#     tools/base_update/fetch.sh all             every release in the list that is on xiegu.eu or GitHub
#     tools/base_update/fetch.sh --discover      what the list does not have, and its line for base_releases.txt:
#                                                each "X6200 Firmware Upgrade vX.Y.Z" of xiegu.eu's downloads page,
#                                                kept as unverified (FILE.xgf.json), and each newer release of
#                                                OpenX6X00's own, kept when its SHA-256 is the one in its SHA256SUMS
#                                                (its line in ours.txt, which flash.sh reads)
#     tools/base_update/fetch.sh --url URL       an update zip by its address, unverified unless the list has it
#     tools/base_update/fetch.sh --zip FILE      the same from a zip here
#
# A file of your own: put it in build/base_update/ as NAME.xgf; flash.sh --file takes it (with --unknown-ok when it is
# not one the list knows). Needs Python 3 (its zlib module, or libz).
#
set -euo pipefail
TOP=$(cd "$(dirname "$0")/../.." && pwd)
B=$TOP/build/base_update
FETCH=(python3 "$TOP/rootfs/usr/sbin/x6x00-base-fetch")
mkdir -p "$B"

case "${1:-latest}" in
    --url | --zip)
        [ -n "${2:-}" ] || { echo "$1 needs an argument"; exit 1; }
        exec "${FETCH[@]}" get "$1" "$2" --out "$B" ;;
    --discover)
        # Both sites, read by the same tool (check): the releases there that the list does not have
        CHECK=$B/discover
        mkdir -p "$CHECK"
        rm -f "$CHECK/check.json"
        "${FETCH[@]}" check --out "$CHECK" --base 0
        new() { python3 -c 'import json,sys; c=json.load(open(sys.argv[1])); print(*c.get(sys.argv[2], []))' "$CHECK/check.json" "$1"; }
        XIEGU=$(new not_in_list)
        OURS=$(new ours_new)
        [ -n "$XIEGU$OURS" ] || { echo "nothing there that the list does not have"; exit 0; }
        rc=0
        for version in $XIEGU; do
            link=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["links"][sys.argv[2]])' "$CHECK/check.json" "$version")
            "${FETCH[@]}" get --url "$link" --out "$B" || rc=1
        done
        for version in $OURS; do
            "${FETCH[@]}" get "$version" --out "$B" || rc=1
        done
        exit $rc ;;
    -*)
        awk 'NR > 1 && /^#/ { sub(/^# ?/, ""); print; next } NR > 1 { exit }' "$0"
        exit 1 ;;
    *)
        exec "${FETCH[@]}" get "${1:-latest}" --out "$B" ;;
esac
