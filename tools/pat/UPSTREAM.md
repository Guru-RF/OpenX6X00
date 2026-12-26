# Pat (built from source, patched)

Pat is a Winlink email client by Martin Hebnes Pedersen (LA5NTA) and contributors, written in
Go. On the radio it is the Winlink client: its web mailbox on port 8080, ARDOP through
ardopcf, the frequency through the GUI's rigctld-compatible server.

The build pins the official `v1.1.0` release at `83966f5d19f38f71440b499b8bf8c5fb9c9a73bb`,
published 2026-12-06 at 19:34:35 UTC. Its predecessor is `v1.0.1` at
`2ad31e8fc1f1748ac1b00cac9d88da54e3e0efe2`. The build checks the commit after cloning the tag.
[Upstream release](https://github.com/la5nta/pat/releases/tag/v1.1.0)

License: MIT, Copyright (c) 2020 Martin Hebnes Pedersen (LA5NTA) (`LICENSE` in the source)

Not vendored: `build.sh` clones the tag at build time. `build.sh`, `patches/` and this file
are ours.

## The build (`build.sh`)

- Go: the official toolchain, `go1.27.3.linux-amd64.tar.gz` from go.dev, SHA-256
  `65efbc80fdc1fa2cd2631cad5b481777a68e8725f34e89f50fc6ac714e379b40` (from
  https://go.dev/dl/?mode=json&include=all). Pat v1.1.0 needs Go 1.26 or newer (`go 1.26.0`
  in its `go.mod`, for its updated modules; v1.0.0 needed 1.24); buildroot's
  Go (1.20 in both trees) is too old, so Pat is built outside buildroot. The pin is in the
  script, not in the Dockerfile, so the container and the GitHub runner use the same Go.
- Downloaded once into `$HOME/.cache/openx6x00/go-<version>` (in the container
  `/work/.brhome/.cache`), with the hash checked before it is unpacked.
- The patches below applied in order with `git apply --index`, then `web/dist/js/*.map` removed (the
  web UI's source maps: 3 MB of the binary, used only by a browser's developer tools).
- `GOTOOLCHAIN=local GOFLAGS=-mod=readonly`, the public module proxy and checksum database,
  `go mod download` and `go mod verify`: a module that does not match `go.sum` stops the build.
- `CGO_ENABLED=0 GOOS=linux GOARCH=arm GOARM=7 go build -trimpath -ldflags="-s -w -buildid="`:
  one static binary for both radios. Historical v1.0.1 sizes follow (v1.0.1 with our patches 0001 to 0010:
  14090364 bytes, SHA-256 `0a13e38e2191d19bdacbbcd0c55bb7554dbd5b34dcaf32b6b548801525bbb992`,
  the same from a full clone and from a fresh shallow one as `build.sh` makes it, 19 Nov; with
  0001 to 0011: 14090364 bytes, SHA-256
  `8ddc0da9e39c9f8ac10329b8624ec75dc2ecaf826d62bbf4d6e7cae870239edf`, built by hand from a
  checkout of `2ad31e8` with the patches applied and the maps removed as `build.sh` does, with
  its Go and flags, 24 Nov; not yet from `build.sh` itself; with 0001 to 0012: 14090364 bytes,
  SHA-256 `0d2bcfe06d3b1dae8a8763c677c40edd1e032f2f48aecf177c62e74174aa941d`, built by hand the
  same way, 5 Dec, not yet from `build.sh` itself; with 0001 to 0013: 14090364 bytes, SHA-256
  `6f8ec389c0ae340613ee8ccac26d26adefc22351896792fedc31892be575edac`, built by hand the same way,
  5 Dec, where the same build of 0001 to 0012 gave the hash above; not yet from `build.sh` itself). With
  v1.0.0, two builds with Go's build cache wiped in between gave the same SHA-256; with v1.0.1,
  `build.sh` and a build with nothing cached did: a fresh clone in another directory, the Go
  toolchain downloaded again (its SHA-256 checked) and empty module and build caches; v1.1.0 with
  0001 to 0017 from `build.sh`: 14155900 bytes, SHA-256
  `00d62d89cdd2f64b3d4a25ef7f8255de9d89fcb3fda7c19ef703c9cb26b8473d`, 11 Dec; with 0001 to
  0018 from `build.sh`: 14155900 bytes, SHA-256
  `48aa26251ad2d3b8bd6c606a3fe98caf9b4d8f0b951f7c01155e68c6543b8a39`, 20 Dec).
- The binary is kept as `$HOME/.cache/openx6x00/pat/pat-<tag>-go<version>-<hash>/pat`, the
  hash being that of the patches and of `build.sh`; a second run prints that path and
  downloads nothing. Go's module cache (`gopath/`) is read-only, as Go makes it:
  `chmod -R u+w` it before removing it.
- `buildroot/local-build.sh` passes the path to the GUI's CMake (`-DPAT_BINARY`), which
  installs it as `/usr/bin/pat`: it is in the card image and in the update bundle.

No `make.bash`: it runs the tests and its `embed` steps download data. The web UI's build
(`web/dist`), the fallback gateway list and the sunspot table are committed upstream, so no
node or npm either.

Without cgo, Pat loses the Linux kernel AX.25 engine and serial hamlib; ARDOP, VARA, PACTOR,
AGWPE, telnet and rigctld over TCP stay.

Name and version: Pat asks forks to consider another name and not to bump the version unless
they do (`internal/buildinfo/VERSION.go`), since the Winlink CMS uses it. We keep both: it
reports itself as Pat v1.1.0 with upstream revision `83966f5`. The firmware pin, toolchain and
downstream patches identify the radio build.

## Patch review for v1.1.0

| Patch | Decision | Radio behavior |
| --- | --- | --- |
| 0001 | Keep | The outer guard enforces local host names, Funnel refusal, same-origin API and socket access, request headers and frame policy. Upstream adds cross-origin protection and requires POST for connect and disconnect. APP > Mail uses POST. |
| 0002 | Rebase | Automatic release and recovery lookups stay local. Explicit account requests return fixed errors if they fail. |
| 0003 | Rebase | Cap ARDOP bandwidth after upstream resolves the configured PACTOR engine. |
| 0004 | Keep | Append supervisor notes and resume tailing after truncation. |
| 0005 | Rebase | Keep text rendering, download headers, page CSP, template escaping and external page handlers. Delegate through the upstream protected router. Upstream handles the message row ID and recovery error. Regenerate the shipped JS from source. |
| 0006 | Partly replaced upstream | Upstream carries the form instance in the URL, polling request and outbound POST. Keep the radio guard's narrow same-host form submission exception and its tests. |
| 0007 | Implementation replaced upstream | Keep the local mailbox-root text reply regression test. Upstream resolves the reply against that mailbox. |
| 0008–0010 | Keep each | Preserve modem selection, abort while the channel is busy, and cancellation of a pending modem switch. |
| 0011 | Keep | The radio GUI's expiring listen file controls incoming P2P calls. |
| 0012 | Keep | Validate a complete gateway download before replacing the old cache. Recover with the last usable cache or the embedded list (#439, #440). |
| 0013 | Keep | The shared incoming and outgoing session lock excludes a modem change through dial, tune and exchange (#443). |
| 0014 | Add | Preserve the portable PUBLIC-only profile and its rmslist.json cache. Match VARA gateways by URL transport after upstream relabels Mercury. Return an unknown distance and bearing when position is unavailable. The mailbox displays a dash. |
| 0015 | Add | A Pat Configure save keeps the saved locator when its runtime override is unchanged. |
| 0016 | OpenX serial PACTOR build | Remove the optional PTB driver and module, keep the serial driver and reject unsupported engines before saving the profile. |
| 0017 | Add | Accept sandboxed HTML form submissions when Chromium omits the Referer (#505). |
| 0017 | Add | Predict the gateway list at `prediction.transmit_power` when the host sets one (the radio's Winlink page does), 50 W unchanged as the default (#153). |
| 0018 | Add | `rmslist?slim=1` answers without `prediction.output_raw`: the raw VOACAP listing is 98.7 % of the answer's bytes and the radios' gateway list shows only the quality (#153). The web mailbox asks without the flag and keeps its Prediction Details modal; `ReadRMSList` and the CLI are untouched. |

For ICS 213 General Message and other HTML forms, Pat signs the submit URL with a
per-process key. The signature covers the host, port and form query, including the
composer instance. The guard checks it only for `POST /api/form` with `Origin: null`
and no `Referer`. A supplied Referer must still match Pat, and a foreign Origin
still gets 403. Run `CGO_ENABLED=0 go test -mod=readonly -count=1 ./api ./internal/forms`
in the patched Pat source tree. `TestGuardGeneralMessage` exercises the rendered
action on LAN and Tailscale hosts.

Winlink still selects ARDOP by default, keeps the operator's extra service codes, disables
prediction and version reports, and sets rig and modem endpoints on loopback. The web mailbox
keeps its existing LAN bind. OpenX uses the serial PACTOR driver for both `pactor` and
`pactor+serial`. An explicit unsupported engine or PACTOR listener in a saved profile produces
a configuration error before the supervisor writes its managed fields. Serial PACTOR supports outbound calls.

The upstream init command and configuration form require a six-character locator. Loading JSON
alone does not enforce that validation. On the radio, an explicit Winlink locator takes
precedence over the saved station QTH. A short or invalid selection starts Pat with an empty
runtime locator. The supervisor leaves an existing on-disk locator intact until a full grid is
available. Missing distances remain unknown. The global station QTH and other radio modes keep
their existing grid formats.

## Historical patch notes through v1.0.1

Each one made with `git format-patch` against `v1.0.1` (0008 against a stand-in, below); `git
apply` takes them in order. On the way from `v1.0.0`: 0001 to 0004 rebased as they were (line
offsets only); 0005 and 0006 rebased onto v1.0.1's own changes to the same files (below); 0007 is
new, for a v1.0.1 regression; 0008 is new, for #296; 0009 and 0010 are new, for an Abort that did
not end a connection (the bench X6100, 19 Nov); 0011 is new, for #357; 0012 is new, for #439; 0013 is
new, for a modem chosen on the radio during a connection.

- `0001-http-guard.patch`: a guard around Pat's HTTP handler (`api/guard.go`, wrapped in
  `api.ListenAndServe`). Pat has no login, and a plain GET of `/api/connect` keys the
  transmitter, so a web page on another site could make the browser of anyone on the radio's
  network do it. Nothing that came through Tailscale Funnel, from the internet: tailscaled's serve
  proxy marks such a request with a `Tailscale-Funnel-Request` header, and Pat stays on the
  radio's network and the tailnet whatever is funneled by mistake. The Host header must be an IP address, `localhost`, the hostname,
  `<hostname>.local`, `<hostname>.<domain>` for a domain the radio's network gives it (the
  `search` and `domain` lines of `/etc/resolv.conf`, which NetworkManager writes; not a domain
  that is a public suffix alone, such as `nl` or `co.uk`), a name listed in
  `/mnt/own_names.conf` (the web configurator's Network page, #105), end in `.ts.net`, or be the
  radio's MagicDNS short name (the first part of `name=` in `/run/tailscale/status`: `x6200-1`
  while the tailnet still has an earlier card's machine as `x6200`), the names the web
  configurator takes (no DNS rebinding). Pat reads the two files itself at each request, by the
  same rule as the web configurator and the radio's sockets (`src/tci_ws.c`). For
  `/api/` and `/ws`: an Origin header, when present, must name the same host:port as Host,
  and Sec-Fetch-Site, when present, must be `same-origin` or `none`. What changes something
  (`/api/connect` and `/api/disconnect` on any method, every API request that is not a GET or
  HEAD) must also come with an Origin or jQuery's `X-Requested-With`, which Pat's page sends:
  an `<img>` or a link on another site reaches a plain `http://` address on the LAN with
  neither Origin nor Sec-Fetch-Site. 403 otherwise. Pages are sent with
  `X-Frame-Options: SAMEORIGIN`, so another site cannot frame the mailbox and have its buttons
  clicked. With unit tests (`api/guard_test.go`).
- `0002-no-phone-home.patch`: the web UI no longer makes the radio contact the internet each
  time it is opened. `/api/new-release-check` (which asked api.getpat.io) answers 204, "no
  newer release": this Pat comes with the radio's own updates. `GET
  /api/winlink-account/password-recovery-email` (which sent the callsign and the password to
  winlink.org in the URL) answers a placeholder address, which the UI takes for "an address
  is set". Setting an address (PUT) still goes to winlink.org.
- `0003-ardop-bandwidth-cap.patch`: the config's ARDOP bandwidth (`ardop.arq_bandwidth`, which
  the radio's Winlink page sets) is the widest a connection may use. Pat's gateway list fills in
  each gateway's widest bandwidth (`bw=2000MAX` for one listed as ARDOP 2000), the connect dialog
  takes it over, the browser remembers it, and a connection's `bw=` wins over the config: at the
  radio's 7 W at most, a 200 Hz session connected where 2000MAX did not (#18). `Connect()` lowers an ARDOP
  `bw=` above the config's Max to `<Max>MAX` and logs it ("ARDOP bandwidth 500MAX, the widest set
  on the radio (Operating > Winlink), not the 2000MAX asked"); a gateway that runs a wider
  bandwidth takes it and negotiates down. A `bw=` at or under it, or none, is left as it is.
  With a test (`app/ardop_bandwidth_test.go`).
- `0004-log-append.patch`: Pat's log (`--log`, the mailbox's log pane) is opened with `O_APPEND`
  (still emptied at each start), where Pat used `os.Create`. The supervisor adds lines of its own
  to it ("OpenX6X00: ...": a refused transmission, what to do after a failed connection, no
  password set), which Pat's next line wrote over before, and trims it, which left Pat's next line
  behind a hole of zeros. The log pane's `tailFile` reads a file that became shorter than what it
  read again from its start. With a test (`api/tail_test.go`).
- `0005-web-ui-xss.patch`: what a received message, another station or the network sends is shown
  as text in the web mailbox, never as markup. A Winlink message reaches the inbox from anyone who
  writes to `<call>@winlink.org`, and Pat's page put strings from it into the page with jQuery's
  `.html()` (or `.append()` of a string): an attachment named `<img src=x onerror=...>` (the name
  comes unchanged from the message's `File:` line) ran as script on Pat's own page, port 8080,
  which can read and send mail, connect and transmit, and open the radio's TCI socket. Pat
  v1.0.1 escapes some of them itself ("Harden web UI against untrusted message and form
  content": the message list's addresses, date and message ID, the message window's From, To,
  Cc and the attachments' names, the forms' names); the patch keeps the rest. Now text
  (`.text()`, text nodes, attributes set with `.attr()`): the message window's date and the
  attachments' addresses (now encoded), the message list's row id (`htmlEscape` escapes quotes
  too), the log pane, the status text (the remote's address), the prompt of the messages to
  download (senders, subjects), the status bar's messages, the composer's and the password
  recovery's errors, the connect dialog's aliases, the gateway list's prediction and the forms'
  catalog (the folders' names, the version). The message body was sanitized already
  (bluemonday). The text-only template editor (since v1.0.1 served at `/api/forms` by
  `RenderTemplateEditor`, where v1.0.0 had `/ui/template` and `/api/template`) shows its
  template as markup: the insertion tags' values (the subject, sender and body of the message
  replied to among them) go into it escaped (`readProcessedTemplate`). With a test
  (`internal/forms/preview_test.go`).

  An attachment is sent as it came in the message (`serveAttachment`), never as a page of Pat's:
  before, an `.html` or `.svg` one opened as a page (its type guessed from its name or its first
  bytes) in a sandbox that let its scripts run, send requests to Pat and open pop-ups. Now
  `Content-Disposition: attachment`, `application/octet-stream`, `X-Content-Type-Options:
  nosniff` and `Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; sandbox`
  (runs and loads nothing), and no `Access-Control-Allow-Origin: null`. A JPEG, PNG or GIF (the
  pictures the message window shows) is still shown in a tab, inline as its own type, under the
  same policy; the message window saves the others under their names (`download`) rather than
  opening a tab. A form Pat renders (`rendertohtml=true`) keeps upstream's sandbox
  (`sandboxHandler` since v1.0.1, which also drops `allow-popups-to-escape-sandbox`), which forms
  need, and gets nosniff. With a test (`api/attachment_test.go`).

  Pat's pages (`/ui`, `/ui/config`) and the files under `/dist` come with a
  Content-Security-Policy whose scripts are Pat's own files only, never inline, so that markup
  which still reaches a page from a message runs nothing: `default-src 'self'; script-src 'self';
  style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self' ws: wss:; object-src
  'none'; base-uri 'self'; form-action 'self'; frame-ancestors 'self'` (inline styles, which the
  pages and Bootstrap set; `data:` pictures, the composer's previews; `ws:` and `wss:` for the
  browsers in which `'self'` does not cover the socket, such as Safari before 15.4). Not with
  `PAT_WEB_DEV_ADDR` (upstream's development server runs inline script). The pages' three inline
  handlers (the prompt's form `onsubmit`, the callsign's `oninput`, Revert's `onclick`) and the
  one `app.js` wrote (the "reload the page" link) are `data-` attributes that
  `static/page-handlers.js`, loaded before the bundles, acts on. With tests (`web/csp_test.go`).
  The Winlink forms Pat serves at `/api/forms` are pages of their own, full of inline script, and
  get no such policy; since v1.0.1 upstream serves them, and the text-only template editor with
  its template's text in an inline script, in the same CSP sandbox as a rendered form
  (`sandboxHandler`: the page gets no origin of Pat's, and the guard, 0001, refuses what it sends
  to the API but a form's submit). Every answer of Pat's says `X-Content-Type-Options: nosniff` (`Handler.ServeHTTP`), not only the attachments':
  the API's JSON and text (the message list, a message, the template editor) hold what messages
  hold, and a browser takes them for nothing but their own type, never for a page, script or
  style of Pat's, which is what the policy's `'self'` counts on. With a test
  (`api/nosniff_test.go`).

  The patch changes `web/src` and, to match it, `web/dist` by hand (`app.js`, `index.html`,
  `config.html`, `static/page-handlers.js`; no node in the build: a `--word-diff` of the patched
  tree against `v1.0.1` shows the minified changes); `config.js` and `template.js` need none.
  For v1.0.1, whose `app.js` upstream rebuilt, the hand edits were carried over with a 3-way merge
  of the bundles cut into one statement a line, and where v1.0.1 now escapes the same string
  the patch takes upstream's code. It should go upstream, its `web/src` and Go parts (upstream
  rebuilds `web/dist`); a report for la5nta/pat is drafted, not sent.

- `0006-form-reply.patch`: Reply on a received Winlink form (an ICS 213, say) opens the form's
  reply page, which Pat shows in a CSP sandbox (the attachment handler, `rendertohtml` with
  `in-reply-to`). The browser sends that page's submit as from no site (`Origin: null`,
  `Sec-Fetch-Site: cross-site`) and without Pat's `forminstance` cookie (the composer set it
  500 ms after opening the window; Firefox sends the sandboxed page's submit with the cookie as it
  was when the window opened, or with none). The guard (0001) answered it 403, and upstream Pat
  answers it 400 (`named cookie not present`) in Firefox, so the reply never reached the
  composer. Now the composer sets its key before it opens the reply form and puts it in the
  form's address (`forminstance=`); `RenderForm` puts it in the form's submit address, and
  `PostFormDataHandler` keeps the submit under it before any cookie (a number below 10^9 only).
  Since v1.0.1 Pat shows a new form and the text-only template editor (`/api/forms`) in that
  sandbox too: the forms' catalog opens them with the key in their address as well (the cookie
  is set before they open, but a browser may send a cross-site POST without a cookie that has no
  SameSite), and their submit addresses keep the address's parameters.
  The guard lets `POST /api/form` through with `Origin: null` when its Referer is Pat's own origin
  (`formReply`): no page can set that header, and another site's page, sandboxed or not, sends its
  own address or none; any other request with `Origin: null` stays refused. Since v1.0.1 that
  rule carries every form's submit, not only a reply's. A browser adds the header
  `Sec-Fetch-Site: cross-site` over `https://` or to `localhost` only, not to a plain `http://`
  address on the LAN such as the radio's: the guard takes the submit either way.
  `web/dist/js/app.js` by hand, as in 0005. With tests (`api/guard_test.go`, with and without
  `Sec-Fetch-Site`; `internal/forms/reply_test.go`). Checked in a headless Firefox with Winlink's
  Standard Forms 1.1.22.0 (ICS 213 General Message and its `ICS213_SendReply`), on a PC and on
  the bench X6100: before, "Forbidden: cross-origin request"; after, the reply window closes and
  the reply is in the composer. Again with v1.0.1 on a PC (Firefox 158, Pat and Firefox in a
  network namespace with loopback only): a new ICS 213, its reply, a form from the catalog and a
  text-only reply template all reach the composer, also with Pat at a LAN-like address
  (`http://10.99.0.1`, where Firefox sends no `Sec-Fetch-Site`); upstream v1.0.1 alone still
  answers the reply form `named cookie not present`. Upstream's part (the key in the address)
  should go upstream with the report.
- `0007-template-reply.patch`: a text-only template opened as a reply (Reply, then a template
  without a `Form:` line from the forms' catalog) gets the message replied to. v1.0.1 serves the
  template editor itself (`serveTemplateEditor`) and reads `in-reply-to` (`in/<MID>`) with an
  empty mailbox root, so from Pat's working directory: 500, `Unable to open file
  (in/<MID>.b2f)`, where v1.0.0's `/api/template` had the mailbox. `GetFormTemplateHandler` now
  takes the mailbox's root, as `PostFormDataHandler` does; `in-reply-to` stays inside it
  (`IsInPath`). With a test (`internal/forms/template_reply_test.go`). Should go upstream (not
  reported).

- `0008-modem-switch.patch`: a connection through ARDOP or VARA HF switches the radio's modem
  first (#296). The radio runs one modem at a time, ARDOP, or Mercury or XARA (Pat's VARA HF), the
  one chosen on the radio's Winlink page; a connection through the other transport (Pat's Connect
  dialog, its API, APP > Mail, a schedule) went nowhere. `Connect()` now runs the command named in
  `OPENX6X00_MODEM_SWITCH` (the supervisor sets it to `x6100-winlink`) as `<command> switch
  ardop|varahf` before it sets up the TNC: that switches the modem when the other one runs, waits
  until it is ready and exits 0, with `bw=<Hz>` for VARA HF (the radio's bandwidth for the modem
  that runs, which the config Pat read at its start may not have; a connection's own `bw=` stays);
  exit status 1, nothing dialed, the reason in Pat's log. One switch at a time, and none while a
  connection through the other transport is under way. Without the variable, and for every other
  transport, as upstream. Not Pat's prehook: that runs once the link is up, on it (for a node's
  commands), and only for a URL that names it: too late to choose the modem. With a test
  (`app/radio_modem_test.go`, with a stand-in switch). The radio's own: not for upstream.

  Written on a PC without Pat's source at hand (no network but loopback in that round): the
  `connect.go` hunk goes by the lines 0003 leaves there, so it has no `index` line, which
  `git apply` does without. `radio_modem.go` and its test were built and run against wl2k-go
  v1.0.1 from the module cache (`go vet`, `go test -race`, an ARMv7 build), with a stand-in for
  `Connect()` around the hunk. Not built into Pat yet: `build.sh` builds it the first time and runs
  no tests, so `go test ./app/` in the patched tree is the check to make then. Done on 19 Nov
  with 0009 and 0010 on top: `go vet ./...`, `go test -race ./app/`, the ARMv7 build.

- `0009-busy-channel-abort.patch`: an abort while Pat waits for a clear channel ends the dial at
  once. ARDOP's and VARA's dialers (wl2k-go's `ardop`, Pat-Vara) wait through the busy function
  with a context made from `context.Background()`, which ends when the channel clears and never
  with the dial's. An abort (`/api/disconnect`: the mailbox's status line, APP > Mail's Abort)
  while the busy-channel prompt was open went on until the prompt's 5 minutes were up. With VARA
  HF, Connect returned only then: on the bench X6100 "Got abort signal while dialing varahf,
  cancelling...", and "aborted while waiting for clear channel" three and a half minutes later,
  an ARDOP connection refused meanwhile. With ARDOP, Connect returned at once, but its dial went
  on in the background with the prompt open, which holds back the next prompt (the password's),
  and called the gateway once the channel cleared. Connect now keeps its dial's context for the
  busy function (`app/busy_abort.go`), and `onBusyChannel` ends with it too: the prompt goes away
  (the mailbox and APP > Mail get `PromptAbort`) and the dial ends, as the prompt's own Abort ends
  it; a wait that only begins after its Connect returned (ARDOP's background dial) ends at once.
  Connect logs "Connect cancelled" for it, where VARA HF's dialer gave "aborted while waiting for
  clear channel". The prompt's Abort and Continue answers, the channel clearing and the 5 minute
  timeout are as upstream. With tests (`app/busy_abort_test.go`): the wait and its prompt, and
  Connect through a stand-in VARA HF modem and a stand-in ARDOP TNC on loopback; its `TestMain`
  gives the package's tests a state directory of their own, where Connect's account check finds a
  recent mark and asks nothing of the internet. The stand-ins say the channel is busy once, before
  their version: the dialers read that flag from a goroutine of their own without a lock, and a
  change of it while they look is a race of theirs. Should go upstream, better as the dial's
  context given to the busy function in wl2k-go and Pat-Vara (not reported).
- `0010-modem-switch-abort.patch`: Pat's Abort while the radio's modem switches (0008) ends the
  connection there. The switch takes up to 45 s, and Pat is not dialing yet: `/api/disconnect`
  found nothing to end (400), and Pat dialed once the switch was over.
  `AbortActiveConnection` now ends a switch that runs first (`radioModemAbort`): the switch command
  gets SIGTERM, on which it stops waiting and exits (`x6100-winlink`), and it is killed if it is
  still there 2 s later; nothing is dialed, and Pat's log says "OpenX6X00: no connection through
  VARA HF: Abort was chosen while the modem switched; Pat did not call". The modem goes on to the
  one the switch wrote into the settings, which the supervisor finishes as a choice made on the
  Winlink page; going back would stop the new modem and start the old one again, for a connection
  nobody waits for. A switch that does not end within 90 s gets SIGTERM too, where it was killed.
  Pat's mailbox shows Ready during a switch, as before, so its status line offers Abort only once
  Pat dials; APP > Mail's Abort and the API reach the switch. With tests
  (`app/radio_modem_test.go`: a stand-in switch that waits, one that ignores SIGTERM, and Connect).
  The radio's own: not for upstream.
- `0011-listen-gate.patch`: P2P listening only while the radio's APP > Mail has Listen on (#357):
  the radio may transmit only with someone at it. With `OPENX6X00_LISTEN_GATE` set (the
  supervisor sets it to `/run/winlink/listen`), Pat takes neither the config's `listen` (the
  Configure page's "Listen for inbound P2P traffic", which a Save and its reload used to turn on
  until the supervisor wrote `[]` again at Pat's next start) nor `--listen`: it listens on the
  transport that file names (`ardop` or `varahf`) while the file is fresh, and on nothing else.
  The GUI writes it each second while Listen is on, stamped with the time since boot
  (`CLOCK_BOOTTIME`, the clock `/proc/uptime` reads: the wall clock may jump when the radio sets
  its clock), and removes it when listening ends; one not stamped for 3 s is from a GUI that is
  gone or hangs. Pat looks at it twice a second, and a listener turned on another way (the
  interactive mode's `listen`) goes too. Each change is a line in Pat's log ("OpenX6X00: P2P
  listening on ardop: ..."), and a session that came in goes on to its end. Unset, as anywhere
  else, Pat listens as upstream. The Configure page's box under ARDOP and VARA HF says it is not
  used on the radio. With tests (`app/listen_gate_test.go`: the file, its age, the listeners
  kept to it) and, with a real Mercury, `make modems` (`tools/winlink`: Pat B listens only once
  the file is there, though given `--listen`, and stops 3 s after its last stamp). The radio's
  own: not for upstream.
- `0012-gateway-list-cache.patch`: a gateway list download cut short no longer stays as Pat's
  list (#439). Pat wrote the list it downloads straight into its cache file (`rmslist*.json` in
  its data directory, `/mnt/winlink/pat` on the radio, one for each set of service codes) and
  gave back the copy's error, so a download that did not finish (the connection closed early,
  the client of the request gone, as APP > Mail's helper after its 60 s, Pat stopped, the power
  gone) left part of the list there. Every later call took that file, which Pat never checks,
  and failed on it with `unexpected EOF` (`/api/rmslist` 500, APP > Mail's "Gateways: Pat:
  unexpected EOF", the mailbox's list empty), and Pat never downloaded the list again: only its
  Update cache (a forced download) or the file removed by hand ended it. The DATA partition keeps
  the file through updates, rollbacks and new card images. v0.3.14 gave Pat new service codes
  (#324), so a new cache file name, and every radio with internet downloads the list at its
  first Connect after the update. `GetGatewayStatusCached` now reads the list whole before it
  uses or keeps it: a download cut short, or one that is not whole JSON, is a download that
  failed, which gives the embedded list and keeps it, as upstream does when the request fails;
  the cache file is written beside its place and renamed over it once all of it is on disk; a
  cache file that is not whole JSON is downloaded again as a missing one is, with a line in
  Pat's log ("OpenX6X00: the gateway list on the card is not whole ..."). A forced download cut
  short is an error, as before, and leaves the cache file as it was. With tests
  (`internal/cmsapi/cache_test.go`: a download cut short, a cache file cut short, a whole one,
  a forced download cut short) and `make mail` (`tools/winlink`: APP > Mail's helper against
  Pat, with Winlink's service a stand-in on loopback). Should go upstream (not reported).
- `0013-session-lock.patch`: a modem chosen on the radio no longer ends a connection under way.
  APP > Mail's Modem (`x6100-winlink modem`) has the supervisor restart Pat, and Pat ends a
  connection as it stops. The app looks at Pat's status first, but reads it only every 2 to 15 s,
  and the status says nothing during the first part of a connection: the account check, the
  radio's modem switch (0008), the QSY and the 3 s after it. On a PC, with the supervisor and
  this Pat (0001 to 0012) and stand-ins for XARA and the GUI's rigctld, Modem pressed in those
  3 s was taken; Pat began to stop (its web server first), dialed the gateway 3 s later all the
  same, and the supervisor's second SIGINT ended that call 7 s after it began, the radio left on
  the gateway's frequency. Now, with `OPENX6X00_SESSION_LOCK` set (the supervisor sets it to
  `/run/winlink/session.lock`), Pat holds that file's lock shared from Connect's start to its
  end, and while a call that came in runs, from its accept (`app/radio_session.go`). The
  supervisor's `modem` takes it exclusively without waiting, and is refused while a connection
  holds it; it keeps it until the Pat it restarts is gone. A connection Pat would begin
  meanwhile is refused before anything is switched or sent, with a line in Pat's log
  ("OpenX6X00: no connection: the radio's modem is being changed ..."), and a call that comes
  in then is ended at its accept. The lock goes with each connection's end and with Pat, also a
  Pat that was killed. A lock file that cannot be opened or locked stops no connection (a line
  in the log). Unset, as anywhere else, Pat is as upstream. With tests
  (`app/radio_session_test.go`: the lock shared, refused during a change, none without the file;
  Connect refused before its switch, Connect holding it during the switch, a call refused at
  its accept and the next one holding it through its exchange) and, against an amd64 build of
  this Pat, the same PC run: Modem in those 3 s refused, the same Pat dialing on; refused too
  when a Connect or a call began while the command waited for the settings file. The radio's
  own: not for upstream.
- `0017-prediction-power.patch`: the gateway list predicts at the radio's power, not Pat's
  fixed 50 W (#153's companion). `prediction.transmit_power` in the config says what the host
  sends Winlink at (the supervisor writes the radio's own setting, 5 W when its radio file is
  absent); rmslist takes it for the VOACAP deck's antenna cards, and 50 W stays the default
  wherever the config says nothing, so laptop Pat is unchanged. The list then shows the paths
  those watts can work; a QRP radio was being promised paths it cannot hold. Our build only:
  upstream's own TODO (making it configurable) is left as the patch resolves it.
- `0018-rmslist-slim.patch`: `slim=1` answers rmslist without the raw VOACAP listing (#153's
  companion). With a prediction engine answering, every row carries a ~47 KB listing: the VARA
  HF list measured 60.4 MB on an X6100 and the helper parsing it peaked at 275 MB resident on a
  1 GB radio. The radios' gateway list shows one quality % per row, so it asks with `slim=1` and
  reads under a megabyte (0.81 MB VARA HF, 0.29 MB ARDOP measured); `link_quality` and
  `output_values` stay. The web mailbox asks without the flag and keeps its Prediction Details
  modal — it is the only other reader of `output_raw`. The clearing happens on the in-memory
  list just before the answer is written: `ReadRMSList`'s signature, the CLI and Pat's own cache
  are untouched, and a client that asks without the flag is answered exactly as before.

`pat_ui_test.js` (ours, not in a patch) runs Pat's mailbox and configuration pages and their
scripts from a patched source in jsdom, against a stand-in for Pat's server that answers with such
names and lines, and checks that the pages run without inline script: `NODE_PATH=<a node_modules
with jsdom> node tools/pat/pat_ui_test.js <patched source>` (its first lines say how to make one).
Against v1.0.0 without 0005, 8 of its 48 checks passed; against v1.0.1 without our patches, 18
do. An x86 Pat built from the patched source, with such a
message in its inbox, sent the headers above, and its page in jsdom showed the message as text.

Not a patch: the version report (daily) and the app's own recovery-email check (every 14 days),
both to api.winlink.org, stay off through `version_reporting_disabled: true` in the config,
which the supervisor writes.

What still goes to the internet, and only when there is one: the Winlink account check at a
connect (cached 100 days), the gateway list download (the list built in is the fallback, also for
a download cut short, 0012), the
forms update, a HEAD request to www.google.com when a form is opened, and from Pat's
configuration page the account check when the callsign is typed, the account sign-up and the
recovery-email address when one is set.

## Licences of what is compiled in

Pat, wl2k-go, Pat-Vara and the serial ptc-go driver use MIT. Patch 0016 removes
the separate upstream PTB dependency from go.mod and go.sum before module resolution.

The other Go modules (`go version -m` of the
binary):

- MIT: adhocore/gronx, adrg/xdg, aymerick/douceur, clipperhouse/uax29, creack/goselect,
  kelseyhightower/envconfig, mattn/go-runewidth, pd0mz/go-maidenhead, peterh/liner,
  go.uber.org/multierr
- BSD: dario.cat/mergo, albenik/go-serial, fsnotify/fsnotify, gorilla/css, gorilla/mux,
  gorilla/websocket (2-clause), howeyc/crc16, microcosm-cc/bluemonday, paulrosania/go-charset,
  spf13/pflag, golang.org/x/image, x/net, x/sync, x/sys, x/term
- Apache-2.0: bndr/gotabulate
- MPL-2.0: hashicorp/go-version v1.9.0, unmodified; its source is at
  https://github.com/hashicorp/go-version

v1.0.1 dropped gorhill/cronexpr (GPL-3.0 or Apache-2.0; the schedule now uses adhocore/gronx),
nfnt/resize (ISC; the picture conversion now uses golang.org/x/image) and
clipperhouse/stringish.

The web UI bundle compiled in (`web/dist`): MIT (Bootstrap 3.2, jQuery, URI.js,
bootstrap-select, bootstrap-tokenfield; `web/dist/static/LICENSES.md` in the source, served by
Pat at `/dist/static/LICENSES.md`).
