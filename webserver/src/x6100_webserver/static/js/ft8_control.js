/* FT8 receive freshness, control handoff and single-slot reply selection.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Bound once, before AppWall connects. Keep this state local to the FT8
 * socket. In particular the independent listen-only socket never claims
 * control. The shared session still handles pairing, roles and ownership.
 */
function bindFt8Control(link, session, wire) {
  "use strict";
  const el = id => document.getElementById(id);
  const sheet = el("sheet"), auto = el("auto-control"), strip = el("queue-info");
  const signal = el("connection"), ownerButton = session.$ctl[0], next = el("field-next");
  const now = () => performance.now();
  const live = () => link.up && !link.stalled && link.ws?.readyState === 1;
  const visible = () => link.alive && !document.hidden;
  const focused = () => visible() && document.hasFocus();
  const operator = () => !session.pending && ["operate", "admin"].includes(session.role);
  const local = () => !session.ctl.mine && session.ctl.who === "local";
  const active = id => sheet.open && !el(id).hidden;
  const status = session.o.status;
  const {onOpen, onClose, onStall, onText} = link.o;
  const key = "ft8.phone.autoControl";
  let enabled = false, capable = false;
  try { enabled = localStorage.getItem(key) === "1"; } catch (_) {}
  function capability(supported) {
    capable = supported;
    auto.checked = capable && enabled;
    auto.disabled = !capable;
    auto.title = capable ? "" : "Automatic control requires radio support";
  }
  capability(false);

  // A "tx" event reports an edge, "state" reports RF and tuner status, and
  // "ft8" distinguishes being armed from actually sending. Require them to
  // agree, followed by a new RX meter. Stale or malformed data locks actions.
  let rig, digital, meter = -Infinity, epoch = 0;
  const off = v => v === 0 || v === false;
  const panelRX = () => off(rig?.tx) && off(rig?.tune) && Number.isFinite(rig.freq) && rig.freq > 0;
  const idle = () => panelRX() && off(digital?.sending);
  const receiving = () => live() && visible() && !wire.syncing && !wire.keyed &&
    !session.radioTx && idle() && now() - meter < 1800;
  wire.fresh = receiving;

  // A missed TX-off event can leave the session stuck in TX. Clear only
  // that flag, only after a numbered ping and a run of measured RX frames.
  // A very short transmission may not produce a new panel snapshot.
  let probe, edge = 0, afterEdge = false;
  function verifyRX() {
    const at = now();
    if (!probe) {
      if (!link.pingAt && link.ping()) probe = {number:link.pings, last:-Infinity, count:0};
      return;
    }
    if (!probe.answered || at - probe.last < 65) return;
    if (at - probe.last > 400) { probe.count = 0; probe.first = at; }
    probe.last = at;
    if (++probe.count < 2 || at - probe.first < 90) return;
    if (!afterEdge && (probe.count < 5 || at - edge < 550)) return;
    session.radioTx = false;
    probe = null;
  }

  // Recover an inconsistent panel by re-subscribing after delayed frames
  // have drained. A timer can force a reconnect, never grant RX or control.
  let sync, syncTimeout, staleSince, lastSample = -Infinity, rescueTimeout;
  function clearSync() {
    clearTimeout(syncTimeout);
    staleSince = sync = null;
    wire.syncing = false;
  }
  function reconnect() {
    if (!link.ws) link.tryNow();
    else if (link.ws.readyState === 1) link.ws.close();
  }
  function resample(force = false) {
    if (!visible() || !live() || sync || (!force && now() - lastSample < 8000)) return false;
    lastSample = now();
    invalidate();
    wire.syncing = true;
    if (!link.ping()) { reconnect(); return false; }
    sync = {number:link.pings};
    syncTimeout = setTimeout(() => {
      if (sync && visible()) reconnect();
      else clearSync();
    }, 3200);
    return true;
  }
  wire.resample = resample;
  link.o.onPong = function(text) {
    if (!live()) return;
    if (probe && text === "pong " + probe.number) probe.answered = true;
    if (sync && !sync.answered && text === "pong " + sync.number) {
      sync.answered = true;
      wire.pause();
      // A plain "panel 1" is ignored for an existing subscription.
      if (!link.send("panel 0") || !link.send("panel 1")) reconnect();
    }
  };
  function rescue() {
    if (!visible() || !link.up || !link.stalled || !link.ws || rescueTimeout) return;
    const socket = link.ws;
    if (!link.syncPing && link.ping()) link.syncPing = link.pings;
    rescueTimeout = setTimeout(() => {
      rescueTimeout = null;
      if (visible() && link.stalled && link.ws === socket) socket.close();
    }, 5000);
  }
  function wake() {
    if (!visible()) return;
    if (!link.up) link.tryNow();
    else if (link.stalled) rescue();
  }
  setInterval(() => {
    if (!visible() || !live() || sync || el("role").textContent !== "Offline") {
      staleSince = null;
      return;
    }
    staleSince ??= now();
    if (now() - staleSince > 1300) resample();
  }, 500);

  // One grant in flight. Only handback is automatic: "control take" could
  // displace another remote operator in the time between a meter and a tap.
  const automatic = () => capable && auto.checked && operator() && local();
  const dashboard = () => digital && rig && (digital.open ?
    rig.app === Ft8Desk.PROTOS[digital.proto] : !rig.app);
  wire.follow = automatic;
  wire.autoLabel = () => !automatic() ? "" : !idle() || wire.keyed ?
    "Control returns in RX" : dashboard() ? "Taking control…" : "Radio in control";
  let retryAt = 0, claim, timeout, prompt;
  function discard() {
    clearTimeout(timeout);
    if (prompt && active("takeover")) sheet.close();
    prompt = claim = null;
    session.taking = false;
  }
  function awaitGrant(action) {
    const request = claim = {action, role:session.role, tx:session.tx, until:now() + 2200};
    timeout = setTimeout(() => {
      if (claim !== request) return;
      discard();
      if (!automatic() && live()) status("Control not confirmed. Check the radio.", true);
    }, 2200);
  }
  function handback(action = null) {
    if (!automatic() || !focused() || !receiving() || !dashboard()) return;
    if (claim) {
      if (action && !claim.action && now() < claim.until) claim.action = action;
      return;
    }
    if (now() < retryAt && !action) return;
    if (link.send("control handback")) {
      session.taking = true;
      awaitGrant(action);
    }
  }
  auto.onchange = () => {
    discard();
    enabled = auto.checked;
    try { localStorage.setItem(key, enabled ? "1" : "0"); } catch (_) {}
    wire.draw();
    handback();
  };
  session.o.status = function(msg, ...args) {
    if (capable && auto.checked && /^(Control taken at the radio|In control: this browser)/.test(msg)) return;
    status(msg, ...args);
  };

  // Preserve at most one harmless action during a short handoff. Never
  // replay arm, CQ, Stop, a band step, tuner key, or a reply after a grant.
  const context = () => active("options") ? "options" : active("steps") ? "steps" : sheet.open ? "other" : "";
  const dial = () => [rig.freq, rig.mode, rig.vfo, rig.app, digital.open, digital.proto, session.role, session.tx].join("|");
  function record(node, e) {
    const rect = node.id === "wfb" && node.getBoundingClientRect();
    return {node, id:node.id, message:node.dataset.id, owner:session.ctl.who, name:session.ctl.name,
      before:context(), dial:dial(), tone:digital.txf, hold:digital.hold, power:rig.pwr,
      max:digital.maxrep, until:now() + 900, x:rect && e.clientX - rect.left, width:rect && rect.width};
  }
  function resume(t) {
    if (!t || !focused() || !receiving() || !session.ctl.mine || session.ctl.who !== "browser" ||
        dial() !== t.dial || now() > t.until || context() !== (t.manual ? "" : t.before)) return;
    const n = t.node;
    if (!n.isConnected || n.disabled) return;
    if (t.id === "bands" || (n.matches("button.message") && n.dataset.id === t.message)) {
      n.click(); // Only a chooser or reply review.
    } else if (t.manual) {
      if (t.before === "options") el("settings").click();
      if (t.before === "steps") strip.click();
    } else if (auto.checked) {
      if (t.id === "wfb" && t.tone === digital.txf) {
        const r = n.getBoundingClientRect();
        if (r.width > 0 && r.width === t.width && t.x >= 0 && t.x < r.width)
          n.dispatchEvent(new MouseEvent("click", {bubbles:true, clientX:r.left + t.x}));
      } else if (active("options") && (
        (["b-up","b-dn"].includes(t.id) && digital.txf === t.tone) ||
        (["less","more"].includes(t.id) && rig.pwr === t.power) ||
        (t.id === "b-hold" && digital.hold === t.hold) || t.id === "b-tune" ||
        (t.id === "b-open" && !digital.open && !rig.app))) {
        n.click();
      } else if (active("steps") && n.parentElement === el("retry-choices") && digital.maxrep === t.max) {
        n.click();
      }
    }
  }

  // Stop bypasses handoff and all deferred actions. Keep the normal
  // authorization checks on the radio, even when the front panel owns it.
  wire.sendStop = () => live() && operator() &&
    (session.ctl.mine || ["none","local"].includes(session.ctl.who)) && link.send("ft8 stop");
  const direct = ["b-tx","b-cq","b-cqrun","b-auto","b-mode","band-up","band-dn","quick-atu",
                  "b-atu","answer","start-tune"].map(el);
  const assisted = ["wfb","bands","b-up","b-dn","less","more","b-hold","b-tune","b-open"];
  const taps = new WeakMap();
  // The map and keyboard may open a takeover without a button tap. Keep
  // the owner snapshot even when there is no action to restore.
  wire.prepareTakeover = () => {
    if (!receiving() || !operator() || session.ctl.mine || session.ctl.who === "none") return true;
    if (automatic()) { handback(); return true; }
    if (claim) return true;
    prompt = record(signal);
    el("take-hint").textContent = "Tap the control again after switching.";
    return false;
  };
  function before(e) {
    const n = e.target.closest?.("button,#wfb");
    if (!n || n.disabled) return;
    if (n.id === "b-stop" || (n.id === "b-cqrun" && digital?.cqrun)) {
      e.stopImmediatePropagation();
      discard();
      wire.stop();
      return;
    }
    if (n.id === "take-cancel" || n.id === "dismiss") {
      prompt = null;
      if (claim) claim.action = null;
      return;
    }
    if (n.id === "take-action") {
      const t = prompt;
      prompt = null;
      if (!t || !active("takeover") || !receiving() || !operator() || dial() !== t.dial ||
          session.ctl.mine || session.ctl.who !== t.owner || session.ctl.name !== t.name) {
        e.stopImmediatePropagation();
        sheet.close();
        return;
      }
      t.manual = true;
      t.until = now() + 2200;
      awaitGrant(t);
      return;
    }
    const linkTap = n === signal || n === ownerButton;
    const readout = n === strip && !digital?.next && el("console").dataset.state !== "tx";
    if (linkTap || readout) {
      if (!live() || el("role").textContent === "Offline") {
        e.stopImmediatePropagation();
        if (live()) resample(true);
        else wake();
        return;
      }
      if (readout && !session.pending && session.role === "view") {
        e.stopImmediatePropagation();
        session.pairOpen();
        return;
      }
      if (readout && !digital?.open && !rig?.app && !session.can()) {
        e.stopImmediatePropagation();
        el("settings").click();
        return;
      }
    }
    if (active("takeover") || !operator() || session.ctl.mine || session.ctl.who === "none") return;
    const waterfall = n.id === "wfb" && el("tap-tone").matches('[aria-pressed="true"]');
    const action = direct.includes(n) || (n.id === "b-open" && digital?.open);
    const review = n.matches("button.message,#retry-choices button");
    if (!linkTap && !readout && !action && !review && !assisted.includes(n.id)) return;
    if (n.id === "wfb" && !waterfall) return;
    if (claim && !automatic()) { e.stopImmediatePropagation(); return; }
    if (!receiving()) {
      e.stopImmediatePropagation();
      if (!automatic()) status("Wait for RX to take control", false);
      return;
    }
    if (automatic()) {
      e.stopImmediatePropagation();
      handback(linkTap || readout || action ? null : record(n, e));
      return;
    }
    taps.set(e, record(n, e));
    if (linkTap || readout) {
      e.stopImmediatePropagation();
      wire.ask();
      after(e);
    }
  }
  function after(e) {
    const tap = taps.get(e);
    if (!tap || !active("takeover") || !receiving() || tap.dial !== dial() || tap.owner !== session.ctl.who) return;
    el("take-hint").textContent = tap.node.matches("button.message") ? "You’ll review the reply before sending." :
      tap.id === "bands" ? "Choose a band after taking control." : "Tap the control again after switching.";
    prompt = tap;
  }
  window.addEventListener("click", before, true);
  document.addEventListener("click", after);
  for (const id of ["quick-atu","b-atu"]) {
    el(id).addEventListener("pointerup", before, true);
    el(id).addEventListener("pointerup", after);
  }
  // A server refusal is not an instruction to show a second takeover dialog.
  let refusing = false;
  session.takeOpen = () => { if (!refusing && !active("takeover")) wire.ask(); };

  // A choice belongs to a single observed FT8 transmission. Never let it
  // cross a dial, session, message or controller change, or a second TX.
  let chosen, expiry, lastRF = -Infinity;
  const lostChoice = "Next reply cancelled · radio state changed";
  function cancelChoice(reason) {
    if (!chosen) return;
    clearTimeout(expiry);
    chosen.node.classList.remove("chosen-next");
    chosen = null;
    next.hidden = true;
    next.textContent = "";
    if (reason) status(reason, true);
  }
  wire.cancel = cancelChoice;
  next.onclick = () => cancelChoice("Next reply cancelled");
  function controls() {
    return focused() && live() && !wire.syncing && operator() && session.ctl.mine &&
      session.ctl.who === "browser" && session.tx && !session.taking && !wire.stopping() &&
      !document.querySelector(".spop:not([hidden])") &&
      rig?.app === "FT8" && !rig.tune && Number.isFinite(rig.freq) && rig.freq > 0 &&
      digital?.open && digital.proto === 1 && digital.tx && !digital.nocall &&
      !digital.hound && !digital.gatherer;
  }
  wire.pick = (node, item, msg) => {
    if (!digital?.sending) {
      cancelChoice("Previous Next reply cancelled");
      return false;
    }
    if (!controls() || sheet.open || !rig.tx || now() - lastRF > 1500 || !node.isConnected ||
        !wire.review(item) || !item.call || !/^[A-Z0-9/]{3,20}$/i.test(item.call) ||
        /(?:^|\s)(?:73|RR73)\s*$/.test(msg)) {
      status("Reply unavailable · select a live station in RX", true);
      return true;
    }
    if (chosen?.item.id === item.id) {
      cancelChoice("Next reply cancelled");
      return true;
    }
    cancelChoice();
    chosen = {node, item, epoch, dial:dial(), msg:digital.next, until:now() + 15000};
    expiry = setTimeout(() => cancelChoice("Next reply expired"), 15000);
    node.classList.add("chosen-next");
    next.textContent = "Next · " + item.call + " ×";
    next.setAttribute("aria-label", "Cancel next reply to " + item.call);
    next.hidden = false;
    return true;
  };
  function matches(t) {
    return controls() && t.epoch === epoch && t.dial === dial() && now() <= t.until &&
      now() - lastRF <= 1600 && t.node.isConnected && !t.node.disabled && wire.review(t.item) &&
      t.node.dataset.id === String(t.item.id) && t.node.dataset.call === t.item.call &&
      (!digital.next || digital.next === t.msg);
  }
  function checkChoice(head, body) {
    if (head === "t") {
      const values = body.trim().split(/\s+/).map(Number);
      // The TX edge and panel meters are produced by different threads. Allow
      // one trailing meter while both snapshots still describe this send.
      if (chosen && (now() - lastRF > 1600 || chosen.rxSeen)) cancelChoice(lostChoice);
      if (chosen && chosen.offAt !== undefined) {
        if (chosen.trailing || now() - chosen.offAt > 150 || !rig?.tx || !digital?.sending)
          cancelChoice(lostChoice);
        else chosen.trailing = true;
      }
      lastRF = values.length === 3 && values.every(Number.isFinite) ? now() : -Infinity;
    }
    if (!chosen) return;
    const t = chosen;
    if (!matches(t) || head === "err" || head === "role" || (head === "tx" && body === "1") ||
        (head === "ft8" && t.ending && digital.sending) || (head === "state" && t.rxSeen && rig.tx)) {
      cancelChoice(lostChoice);
      return;
    }
    if (head === "tx" && body === "0") t.offAt ??= now();
    if (head === "ft8" && !digital.sending) t.ending = true;
    if (head === "state" && panelRX()) t.rxSeen = true;
    if (head !== "m" || !t.ending || !t.rxSeen || !receiving()) return;
    // AppWall and the desk have both consumed the fresh RX meter. Clear
    // the choice before issuing its single command; a refusal is final.
    cancelChoice();
    if (!wire.sendReply(t.item)) status(lostChoice, true);
  }
  window.addEventListener("click", e => {
    const id = e.target.closest?.("button")?.id;
    if (chosen && ["b-tx","b-cq","b-cqrun","b-auto","b-mode","b-open","b-clear","clear-phone"].includes(id))
      cancelChoice("Next reply cancelled");
  }, true);

  function invalidate() {
    epoch++;
    cancelChoice("Next reply cancelled");
    discard();
    probe = null;
    lastRF = meter = -Infinity;
  }
  function reset() {
    invalidate();
    clearSync();
    clearTimeout(rescueTimeout);
    rescueTimeout = rig = digital = null;
    capability(false);
    lastSample = -Infinity;
    retryAt = 0;
    conflictSince = null;
    afterEdge = wire.keyed = session.radioTx = session.pending = session.tx = false;
    session.role = "view";
    session.name = "-";
    session.ctl = {who:"none", name:"", mine:false};
  }
  link.o.onOpen = function(...args) { reset(); return onOpen.apply(this, args); };
  link.o.onClose = function(...args) { reset(); return onClose.apply(this, args); };
  link.o.onStall = function(stalled) {
    invalidate();
    clearSync();
    clearTimeout(rescueTimeout);
    rescueTimeout = null;
    onStall.call(this, stalled);
    if (stalled) rescue();
  };
  for (const name of ["pagehide","blur","offline"]) window.addEventListener(name, invalidate);
  for (const name of ["online","pageshow"]) window.addEventListener(name, wake);
  document.addEventListener("visibilitychange", () => { invalidate(); wake(); });

  function update(head, body) {
    if (head === "tx" || head === "t" || head === "err") {
      probe = null;
      meter = -Infinity;
      afterEdge = false;
      edge = now();
    }
    if (head === "ft8cap" && body === "handback") capability(true);
    if (head === "state" || head === "ft8") {
      let frame;
      try { frame = JSON.parse(body); } catch (_) {} // AppWall reports the bad message.
      if (head === "state") {
        rig = frame;
        afterEdge = panelRX();
      } else digital = frame;
      if (sync?.answered && frame) sync[head] = true;
      if (!idle()) { probe = null; meter = -Infinity; }
    }
    if (head === "m") {
      const valid = /^-?\d+(?:\.\d+)?$/.test(body.trim()) && Number.isFinite(Number(body));
      if (valid && !idle()) {
        conflictSince ??= now();
        if (now() - conflictSince > 1100) resample();
      } else conflictSince = null;
      meter = valid && idle() && live() && visible() ? now() : -Infinity;
      if (session.radioTx && meter > -Infinity) verifyRX();
      wire.keyed = !!session.radioTx;
    }
    if (head === "tx" || head === "t") {
      conflictSince = null;
      wire.keyed = head === "t" || body !== "0";
    }
    if (sync?.state && sync.ft8 && (head === "t" || (head === "m" && meter > -Infinity))) clearSync();
  }

  // Session callbacks run synchronously inside AppWall's text handler. Apply
  // RF locks before rendering, then consider handback or a Next reply only
  // after the session, panel and desk all see the same new frame.
  let conflictSince = null;
  link.o.onText = function(text, ...args) {
    const space = text.indexOf(" "), head = space < 0 ? text : text.slice(0, space);
    const body = space < 0 ? "" : text.slice(space + 1);
    if (head === "m" && !live()) return;
    const was = session.ctl, role = session.role, tx = session.tx;
    const before = receiving(), keyed = wire.keyed, syncing = wire.syncing;
    const refused = head === "err" && wire.stopping();
    update(head, body);
    refusing = head === "err";
    try { onText.call(this, text, ...args); } finally { refusing = false; }
    if (head === "err") {
      if (automatic() && claim) retryAt = now() + 800;
      if (refused) status("Stop unconfirmed · check the radio now", true);
      else if (capable && auto.checked && /^controlled by the radio/.test(body)) status("", false);
    }
    const moved = was.who !== session.ctl.who || was.name !== session.ctl.name || was.mine !== session.ctl.mine;
    if (moved || role !== session.role) epoch++;
    if (head === "ctl" && local()) {
      if (was.who !== "local") retryAt = now() + 160;
      else if (claim) retryAt = now() + 650;
    }
    if (head === "err" || role !== session.role || tx !== session.tx ||
        (prompt && (moved || !receiving() || prompt.dial !== dial()))) discard();
    if (claim?.action && (!receiving() || claim.action.dial !== dial())) claim.action = null;
    if (head === "ctl" && claim) {
      const request = claim;
      discard();
      if (!was.mine && session.ctl.mine && now() <= request.until &&
          request.role === session.role && request.tx === session.tx) resume(request.action);
    }
    if (head === "m") handback();
    checkChoice(head, body);
    if (before !== receiving() || keyed !== wire.keyed || syncing !== wire.syncing) wire.draw();
  };
  const normalTitle = strip.title;
  function describe() {
    const idleLine = !digital?.next && el("console").dataset.state !== "tx";
    const offline = !live() || el("role").textContent === "Offline";
    const managed = automatic() && !offline;
    ownerButton.hidden = managed || (operator() && local() && !receiving());
    for (const button of direct) {
      if (button.hasAttribute("data-wait-control") !== managed) {
        button.toggleAttribute("data-wait-control", managed);
        button.toggleAttribute("inert", managed);
      }
    }
    strip.title = offline ? "Reconnect" : !idleLine ? normalTitle :
      !operator() ? "Pair to operate" : session.can() ? wire.autoLabel() || "Take control" :
      !digital?.open && !rig?.app ? "Radio controls" : normalTitle;
    if (offline || (idleLine && managed)) strip.removeAttribute("aria-haspopup");
    else strip.setAttribute("aria-haspopup", "dialog");
  }
  const observer = new MutationObserver(describe);
  for (const node of [el("next"), el("role")]) observer.observe(node, {childList:true});
  describe();
}
