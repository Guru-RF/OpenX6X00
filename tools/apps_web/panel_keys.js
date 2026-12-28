/* Run with node tools/apps_web/panel_keys.js. The Panel worked from a keyboard or a screen reader (#38): the front
 * keys and knobs of the Keys tab, the on or off of PRE, ATT, NB, NR and ATU, the arrows on the side tabs. */
'use strict';
const {page, between, Event} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const assert = require('node:assert/strict');

const p = page('panel.html'), doc = p.doc;
const sent = [], timers = [];
let fieldRefreshes = 0;
Object.assign(p.ctx, {
  refreshField() { ++fieldRefreshes; },
  act(line) { sent.push(line); return true; }, send(line) { sent.push(line); return true; },
  setTimeout(fn) { timers.push(fn); }, savePref() {}, pref: {}, navigator: {}, state: {freq: 14074000, step: 100},
  tuneTo(f) { sent.push('tune ' + f); }, cur() { return 14074000; },
  ptt: {press() { sent.push('ptt'); }, release() {}}, hands: {opt: {space: false}, tap() { return false; }},
});
p.run('static/js/radio_session.js');
p.eval(between(p.script, '/* ---- Keys (the Keys tab, PTT) ---- */', '/* ---- Audio over TCI'));
p.eval(between(p.script, '/* ---- The side tabs ---- */', 'const hashTab ='));

function take() { timers.splice(0).forEach(fn => fn()); return sent.splice(0); }
const click = (el, detail) => el.dispatchEvent(new Event('click', {detail}));

/* A key: a press and its release; nothing more from the click that follows a pointer's own press */
const keys = doc.querySelectorAll('[data-key]');
assert.ok(keys.length >= 25);
for (const el of keys) {
  const name = el.dataset.key;
  click(el, 0);
  assert.deepEqual(sent, ['key ' + name + ' 1'], name + ' is down until the tap is over');
  assert.deepEqual(take(), ['key ' + name + ' 1', 'key ' + name + ' 0']);
  click(el, 1);
  assert.deepEqual(take(), [], name + ' after a pointer');
}
/* Enter held repeats: one press */
const f1 = doc.querySelector('[data-key=F1]');
assert.equal(f1.dispatchEvent(new Event('keydown', {key: 'Enter'})), true);
assert.equal(f1.dispatchEvent(new Event('keydown', {key: 'Enter', repeat: true})), false);
assert.deepEqual(take(), []);
/* PTT stays with its own rule */
click(doc.getElementById('pttbtn'), 0);
assert.deepEqual(take(), []);

/* In the narrow layout the strip stays above the chosen task, ahead of the radio. */
const phone = between(p.source, '@media (max-width: 520px)', '\n}');
assert.match(phone, /\.compact \.pn-strip\s*\{[^}]*display:flex[^}]*position:sticky/);
assert.match(phone, /\.compact \.pn-radio\s*\{[^}]*order:1/);
for (const id of ['phone-trx', 'phone-stop', 'phone-ptt', 'phone-log']) {
  assert.ok(doc.querySelector('.pn-strip #' + id), id);
}
p.key('keydown', ' ', doc.getElementById('phone-ptt'));
p.key('keyup', ' ', doc.getElementById('phone-ptt'));
assert.deepEqual(take(), ['ptt']);
p.eval(between(p.script, '$("#phone-log").on', '/* The fields outlive'));
doc.getElementById('phone-log').click();
assert.equal(doc.activeElement.id, 'lg-call');
assert.equal(fieldRefreshes, 1);
assert.equal(doc.getElementById('phone-log').textContent, 'Save');
p.$('#lg-log').on('click', () => sent.push('log'));
p.$('#lg-call').val('W1AW');
doc.getElementById('phone-log').click();
assert.deepEqual(take(), ['log']);
doc.querySelector('[data-tab=spots]').click();

for (const el of doc.querySelectorAll('[data-knob]')) {
  click(el, 0);
  assert.deepEqual(take(), ['knob ' + el.dataset.knob + ' ' + el.dataset.step]);
  click(el, 1);
  assert.deepEqual(take(), []);
}

const onOff = between(p.script, '["pre", "att", "nb", "nr", "atu"].forEach', '$("#b-filter span")');
for (const v of [1, 0]) {
  p.ctx.s = {pre: v, att: v, nb: v, nr: v, atu: v};
  p.eval(onOff);
  for (const k of Object.keys(p.ctx.s)) assert.equal(doc.getElementById('b-' + k).getAttribute('aria-pressed'), String(!!v), k);
}

/* The arrows: from tab to tab, round the ends, without tuning or opening one; elsewhere they tune */
const tabs = doc.querySelectorAll('.tabs button');
tabs[0].focus();
p.key('keydown', 'ArrowRight');
assert.equal(doc.activeElement, tabs[1]);
p.key('keydown', 'ArrowLeft'); p.key('keydown', 'ArrowLeft');
assert.equal(doc.activeElement, tabs.at(-1));
p.key('keydown', 'ArrowRight');
assert.equal(doc.activeElement, tabs[0]);
assert.equal(tabs[0].getAttribute('aria-selected'), 'true');
assert.deepEqual(take(), []);
doc.getElementById('snd').focus();
p.key('keydown', 'ArrowRight');
assert.deepEqual(take(), ['tune 14074100']);

/* Enter held on a button that opens a dialog: its repeats do not press the button focused there, a new press does */
const pop = doc.createElement('div'), yes = doc.createElement('button');
pop.appendChild(yes);
doc.body.appendChild(pop);
const modal = p.eval('RadioSession.dialog')(pop, () => {});
modal.open();
assert.equal(doc.activeElement, yes);
assert.equal(yes.dispatchEvent(new Event('keydown', {key: 'Enter', repeat: true, bubbles: true})), false);
assert.equal(yes.dispatchEvent(new Event('keydown', {key: 'Enter', bubbles: true})), true);
modal.close();
console.log('Panel front keys, switches and side tabs OK');
