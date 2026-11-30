# hfcast-engine (built from source, patched)

hfcast-engine is VOACAP — the HF propagation prediction program NTIA/ITS maintains from the CCIR/ITU-R
models — translated from Fortran into Rust by Jonathan McSweet, and checked cell by cell against the
original program (its `portcheck` harness runs both over 23,040 sweep cells). It carries no
dependencies on purpose: everything is the Rust standard library.

On the radio it answers the VOACAP column of Pat's Winlink gateway list (issue #153). Pat has always
predicted with that column when a `voacapl` was on the machine; the radios have no Fortran and no
`itshfbc` data tree, so the column was switched off in Pat's config. This builds the engine for the
radios and puts a small server of ours on top of it that speaks the protocol Pat's `voacap-api`
prediction engine already speaks: no Pat patch is needed for the protocol (patch 0017 to tools/pat
is only for the power, below).

Source: https://github.com/jonathanmcsweet/hfcast-engine (Apache-2.0)
Pinned: tag `v2.14.0`, commit `f9782529dcd2e40d67eba6725687c69124dab1c1` (3 August 2026). The source
is GitHub's tarball of the commit, `https://codeload.github.com/jonathanmcsweet/hfcast-engine/tar.gz/<commit>`:

- the tar in it (what `build.sh` pins): `bc9992fd8be7b4efe5919b744394480d78aa6e6337263c8c77dbf0bc8ad5fa56`,
  byte for byte what any clone gives back: `git archive --format=tar --prefix=hfcast-engine-<commit>/ <commit>`
  (git 2.51, 29 November 2026; checked against codeload's own gzip the same day).

The published crates.io crate is not used, and could not be: it excludes the 637 KB of ionospheric
coefficient files (see the licence note below), and the radio needs them. Building from the pinned
repository enables hfcast's own `embedded-coefficients` feature instead, and the compiled binary needs
no data tree at all.

## The local patch (`patches/`)

- `0001-hfcast-predict-server.patch` adds one file, `src/bin/hfcast-predict.rs` (our code, Apache-2.0
  like the crate it sits on): a std-only HTTP server on 127.0.0.1 answering exactly the two calls Pat
  makes — `GET /version` and `POST /predict`, the method-30 card deck in and the reference's printed
  listing back out. Pat generates the deck itself (`internal/propagation/voacap/encode.go`); the
  server reads its CIRCUIT, MONTH, SUNSPOT, FREQUENCY, SYSTEM, FPROB, ANTENNA, LABEL and TIME cards
  into an `hfcast::api::Request` and prints `hfcast::api::listing(..., Task::Systems)` with the
  CCIR coefficients (`<embedded>`). It refuses anything it cannot answer as the reference would: any
  method but 30, and URSI88 or IRTAM coefficients, which need a tree the radio does not carry.
  - One difference from the canonical listing: the echoed `TIME` card is the request's own. The engine
    always runs all 24 UTC hours; Pat reads the hour it asked for out of the echoed card and takes
    that hour's rows from the tables. Echoing `TIME h h` back is what lets it find its own hour.
  - One worker thread answers, and the listener queues (a ninth waiting deck is refused with a 503,
    which Pat's log notes against that one gateway row): Pat calls with as many workers as the
    processor has cores, and on the radio those cores belong to the GUI, the modem and possibly a
    live Winlink session. The supervisor also starts the server at nice 10 (x6100-winlink). A
    prediction must never disturb the radio.
  - Tests in the file: Pat's deck parsing (including the packed `%5.0f%5.2f` SYSTEM fields and the
    "-20.00" decks real VOACAP test files carry), refusal of other methods and coefficient sets, and
    an end to end run of the circuit of Pat's own VOACAP fixture: hour 8's SNR row "39 43" and REL row
    "0.82 0.94" appear exactly once in the listing (each pinned against the reference-verified
    engine). Pat's own client end to end was checked against this server with Pat v1.0.1 patched
    (its voacap-api predictor over the same deck: LQI 38 at 50 W, LQI 8 at 5 W, midnight edge cases
    apart): the gateway row's numbers come out of the listing exactly as they do from `voacapl`.
  - The patch is not offered upstream: the server is ours and speaks one host's protocol; the pin
    note stays true without it ever being upstreamed.
- `0002-month-card-columns.patch` reads the MONTH card by its columns (11-15 year, 16-20 month),
  not by whitespace tokens. Pat writes it `MONTH     %5d%5.2f`: a month under 10 starts with its
  field's space and looks separated (every test deck ever written used one), but Oct through Dec
  fill the field and pack against the year (`202611.00`), which the token scan read as one number
  and answered 400 — the gateway list's quality column was dead for most of the year (found live on
  a radio in November). The number scan stays as the fallback for non-columnar cards, and the fix
  carries a regression test with the packed November card end to end.

## The build (`build.sh`)

- Rust: the same pinned 1.99.1 toolchain tools/xara downloads (hfcast needs 1.99's predecessor-level
  Rust: its `.rust-version` is 1.87; the four parts and hashes are shared and cached in
  `$HOME/.cache/openx6x00/rust-1.99.1`).
- Build: `cargo build --frozen --release --bin hfcast-predict --features embedded-coefficients`,
  target `armv7-unknown-linux-gnueabihf`, linker the caller names in `CC` (buildroot's own gcc from
  `buildroot/local-build.sh`, as for XARA). `Cargo.lock` has no dependencies, so nothing is fetched.
  Stripped, `--remap-path-prefix`, no cargo config read (the same checks tools/xara makes).
- Checked: a 32-bit ARM ELF needing only `libc.so.6`, `libm.so.6`, `libgcc_s.so.1` and
  `ld-linux-armhf.so.3`, at most glibc 2.36. Measured (Debian 14.2's arm-linux-gnueabihf-gcc, the
  closest PC cross-gcc to the radios'): 1510740 bytes, needs glibc 2.35, SHA-256
  `fe8d63e0c8d71ff27e3c038d42fcb836a6d9e0f23593d1ad7d97376a25a01570`; it answers `/version` and a
  full listing under qemu-arm. The buildroot gcc build (the image's) not measured yet.
- Kept as `$HOME/.cache/openx6x00/hfcast/hfcast-<ver>-<commit>-rust<ver>-<target>-<hash>/hfcast-predict`,
  the hash over the patch, this script and the linker; beside it `doc/`: hfcast's `LICENSE` (Apache-2.0),
  its `NOTICE` (what the coefficient data is, array by array), its `docs/licence.md` (how that was
  measured and what it does not settle) and the Rust standard library's notices.
- `buildroot/local-build.sh` passes the path to the GUI's CMake (`-DHFCAST_BINARY`), which installs it
  as `/usr/bin/hfcast-predict` and `doc/` as `/usr/share/x6100/licenses/hfcast`: in the card image and
  in the update bundle. Both radios, one binary (as XARA's).
- `--host` builds it for the PC (for tests with Pat), `--test` runs the patched server's tests.

## On the radio

x6100-winlink starts `/usr/bin/hfcast-predict --port 8310` at nice 10 while Pat runs, and writes
Pat's config with `prediction.engine = "voacap-api"`, the base URL `http://127.0.0.1:8310` and
`prediction.transmit_power` — the power the radio is set to, not Pat's fixed 50 W, so the list shows
the paths these watts can work (tools/pat patch 0017; #153 asks for exactly this). Without the program
in the image (an older image, or the licence question below not settled), the supervisor keeps
Pat's engine `disabled` and the column stays hidden as it has always been.

## Speed

One point-to-point method-30 prediction, all 24 hours, measures 17 ms on this PC (x86_64, one thread).
The engine's serial parity path is what answers (its threaded driver is not used for this task), so
one gateway costs one core briefly, never all four. The full list's time on an X6100 is a bench
measurement still to take (the reporter of #153 offered; the report of the first run belongs in #153).

## The coefficient data's licence — open, owner's call

hfcast's `NOTICE` and `docs/licence.md` record what the 637 KB of ionospheric coefficients built into
the binary are: CCIR Reports 322/340 era data, which ITU-R Study Group 3 publishes for implementers
"free from any copyright assertions" (its P.372/P.533 reference software carries the same), plus
NTIA/ITS work which is a US Government work. hfcast itself ships these files in its repository (not in
the crates.io package) and its Android app carries them compiled in, exactly as this build does; the
author records the question rather than claiming to have closed it. Both texts go into the image at
/usr/share/x6100/licenses/hfcast. Whether the image carries the binary until the owner has read them
is the owner's decision (#153); the build and the branch keep it ready either way.

## A newer version

A new pin is a newer tag: change `HFCAST_VER`, `HFCAST_COMMIT` and `HFCAST_TAR_SHA256` (recompute the
tar's hash with the `git archive` line above), rebase the patch onto the new source, and rerun
`build.sh --test` plus the Pat-client end-to-end check. The golden rows in the tests ("39 43",
"0.82 0.94") are the reference's numbers: if a new release moves them, that is a parity story worth
reading before accepting it.
