/* node --test tools/apps_web/ft8_control_test.js
 * SPDX-License-Identifier: LGPL-2.1-or-later */
"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const js = path.join(__dirname, "../../webserver/src/x6100_webserver/static/js");
const source = ["radio_session", "ft8_control"].map(name =>
  fs.readFileSync(path.join(js, name + ".js"), "utf8")).join("\n");

// Exercise the real session, feeding the same frames as AppWall. No timers,
// network, radio, or ambient permissions from the test host.
function fixture({auto = true, capable = true, owner = "local 0", role = "operate 1"} = {}) {
  let clock = 0;
  const sent = [], listeners = {}, buttons = {};
  const button = id => buttons[id] ||= {
    id, isConnected:true, dataset:{}, hidden:true, clicked:0,
    closest() { return this; }, matches() { return false; },
    classList:{add() {}, remove() {}},
    addEventListener() {}, setAttribute() {}, removeAttribute() {}, toggleAttribute() {}, hasAttribute() {},
    click() { this.clicked++; }, close() { this.open = false; }
  };
  const window = {addEventListener(name, fn) { (listeners[name] ||= []).push(fn); }};
  const sandbox = vm.createContext({
    window, performance:{now:() => clock}, Ft8Desk:{PROTOS:["FT4","FT8","FT2"]},
    setInterval() {}, setTimeout() {}, clearTimeout() {},
    localStorage:{getItem:k => k === "ft8.phone.autoControl" && auto ? "1" : null, setItem() {}},
    MutationObserver:class { observe() {} },
    $:() => {
      const e = {0:button("owner")};
      for (const k of ["on","empty","append","attr","prop","text","toggleClass"]) e[k] = () => e;
      return e;
    }
  });
  vm.runInContext(source, sandbox);
  const doc = sandbox.document = {getElementById:button, querySelector:() => null,
    hasFocus:() => true, addEventListener() {}};
  const send = cmd => { sent.push(cmd); return true; };
  const session = window.RadioSession.create({send, status() {}});
  const link = {
    up:true, alive:true, ws:{readyState:1}, pings:0, send,
    ping() { this.pings++; return true; },
    o:{onOpen() { session.onOpen(); }, onClose() {}, onStall() {},
      onText(s) { const i = s.indexOf(" "); session.onText(s.slice(0,i), s.slice(i+1)); }}
  };
  const wire = {
    draw() {}, pause() {}, stopping:() => false, review:() => true,
    sendReply:item => send("ft8 reply " + item.id),
    stop() { wire.cancel(); wire.sendStop(); },
    ask() {
      if (wire.prepareTakeover()) return;
      button("takeover").hidden = false;
      button("sheet").open = true;
    }
  };
  sandbox.bindFt8Control(link, session, wire);
  const emit = (s, ms = 100) => { clock += ms; link.o.onText(s); };
  const panel = (tx, extras) => emit("state " + JSON.stringify({tx, tune:0, freq:7074000, app:"FT8", ...extras}));
  const app = (sending, extras) => emit("ft8 " + JSON.stringify({open:1, sending, proto:1, tx:1, ...extras}));
  const tap = id => {
    const event = {target:button(id), stopImmediatePropagation() { this.stopped = true; }};
    for (const listener of listeners.click) {
      listener(event);
      if (event.stopped) return;
    }
    if (id === "take-action") { button("sheet").close(); session.ctlClick(); }
  };
  const pick = () => {
    const row = button("decoded");
    row.dataset = {id:"19", call:"W1ABC"};
    wire.pick(row, {id:19, call:"W1ABC"}, "CQ W1ABC FN31");
  };
  const transmit = extras => {
    emit("tx 1"); panel(1); app(1, extras); emit("t 5.0 1.10 0.0");
  };
  function finish() { emit("tx 0"); panel(0); app(0); emit("m -83"); }
  link.o.onOpen();
  emit("role " + role + " web");
  emit("ctl " + owner);
  if (capable) emit("ft8cap handback");
  panel(0); app(0);
  return {sent, emit, panel, app, transmit, finish, pick, wire, link, session, tap, button, doc};
}

test("handback waits for an RX meter and does not restart on each turn", () => {
  const r = fixture();
  for (let i = 0; i < 5; i++) r.panel(0, {vol:i});
  assert.deepEqual(r.sent, []);
  r.emit("m -90");
  r.emit("m -90");
  assert.deepEqual(r.sent, ["control handback"]);
  r.emit("ctl local 0");
  r.emit("m -90");
  r.emit("m -90", 700);
  assert.deepEqual(r.sent, ["control handback","control handback"]);
  r.emit("ctl browser web 1");
  r.emit("m -90");
  assert.equal(r.sent.length, 2);
});

test("no automatic take from a remote owner, viewer, or older radio", () => {
  for (const options of [{capable:false}, {auto:false}, {role:"view 0"}, {owner:"none 0"},
                         {owner:"browser other 0"}, {owner:"tci 0"}, {owner:"wfview 0"}]) {
    const r = fixture(options);
    r.emit("m -90");
    assert.deepEqual(r.sent, []);
  }
});

test("manual takeover from strip or map asks once and only sends control take", () => {
  for (const map of [false, true]) {
    const r = fixture({auto:false});
    r.emit("m -87");
    if (map) r.wire.ask();
    else r.tap("queue-info");
    assert.equal(r.button("sheet").open, true);
    assert.deepEqual(r.sent, []);
    r.tap("take-action");
    assert.deepEqual(r.sent, ["control take"]);
  }
});

test("stale confirmation cannot take from another owner", () => {
  const r = fixture({auto:false});
  r.emit("m -87");
  r.tap("connection");
  r.emit("ctl browser other 0");
  r.tap("take-action");
  assert.deepEqual(r.sent, []);
});

test("Stop sends immediately during TX, even with handback pending", () => {
  const r = fixture();
  r.emit("m -90");
  r.transmit();
  r.tap("b-stop");
  assert.deepEqual(r.sent, ["control handback","ft8 stop"]);
  r.emit("ctl browser web 1");
  r.finish();
  assert.equal(r.sent.length, 2);
});

test("no Stop to another remote operator or from a disconnected or unpaired page", () => {
  for (const options of [{owner:"browser other 0"}, {owner:"tci 0"}, {owner:"wfview 0"}, {role:"view 0"}, {}]) {
    const r = fixture(options);
    r.transmit();
    if (!Object.keys(options).length) r.link.up = false;
    r.tap("b-stop");
    assert.deepEqual(r.sent, []);
  }
});

test("stale TX edge needs a matching pong and independent RX measurements", () => {
  const r = fixture();
  r.emit("tx 1");
  r.panel(0);
  r.emit("m -88");
  r.link.o.onPong("pong 2");
  r.emit("m -88");
  assert.equal(r.wire.fresh(), false);
  r.link.o.onPong("pong 1");
  r.emit("m -88");
  assert.equal(r.wire.fresh(), false);
  r.emit("m -88");
  assert.equal(r.wire.fresh(), true);
  assert.deepEqual(r.sent, ["control handback"]);
});

test("resubscription requires panel, application, then a new meter", () => {
  const r = fixture({auto:false});
  r.emit("m -80");
  r.wire.resample();
  r.emit("m -80");
  assert.equal(r.wire.fresh(), false);
  r.link.o.onPong("pong 1");
  assert.deepEqual(r.sent, ["panel 0","panel 1"]);
  r.panel(0); r.emit("m -80"); r.app(0);
  assert.equal(r.wire.fresh(), false);
  r.emit("m -80");
  assert.equal(r.wire.fresh(), true);
});

test("Next sends once, after the current message finishes and RX is measured", () => {
  const r = fixture({owner:"browser web 1"});
  r.transmit(); r.pick();
  assert.equal(r.button("field-next").hidden, false);
  r.emit("tx 0"); r.panel(0); r.app(0);
  assert.deepEqual(r.sent, []);
  r.emit("m -81"); r.emit("m -82");
  assert.deepEqual(r.sent, ["ft8 reply 19"]);
});

test("one trailing meter after TX off is allowed only before a new RX or TX snapshot", () => {
  const r = fixture({owner:"browser web 1"});
  r.transmit(); r.pick(); r.emit("tx 0"); r.emit("t 3 1 0", 40);
  assert.deepEqual(r.sent, []);
  r.panel(0); r.app(0); r.emit("m -84");
  assert.deepEqual(r.sent, ["ft8 reply 19"]);
  for (const change of [t => t.panel(0), t => t.app(0), t => t.emit("tx 1"),
                        t => t.emit("t 3 1 0", 20), t => t.emit("tx 0", 200)]) {
    const t = fixture({owner:"browser web 1"});
    t.transmit(); t.pick(); t.emit("tx 0"); change(t); t.emit("t 2 1 0", 30); t.finish();
    assert.deepEqual(t.sent, []);
  }
});

test("Next never crosses loss of control, band change, stale data, cancellation or a disconnect", () => {
  for (const cancel of [
    r => r.emit("ctl local 0"), r => r.panel(1, {freq:14074000}), r => r.emit("t 5 1 0", 2000),
    r => r.app(1, {tx:0}), r => r.pick(), r => r.link.o.onClose(), r => r.link.o.onStall(true),
    r => r.emit("err bad"), r => { r.doc.hidden = true; }, r => { r.wire.review = () => false; }
  ]) {
    const r = fixture({owner:"browser web 1", auto:false});
    r.transmit(); r.pick(); cancel(r); r.finish();
    assert.deepEqual(r.sent, []);
  }
});

test("Stop supersedes Next; Hound and Gatherer do not accept Next", () => {
  const r = fixture({owner:"browser web 1"});
  r.transmit(); r.pick(); r.tap("b-stop"); r.finish();
  assert.deepEqual(r.sent, ["ft8 stop"]);
  for (const special of [{hound:1}, {gatherer:1}]) {
    const s = fixture({owner:"browser web 1"});
    s.transmit(special); s.pick(); s.finish();
    assert.deepEqual(s.sent, []);
  }
});
