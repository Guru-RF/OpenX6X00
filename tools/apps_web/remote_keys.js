/* Run with node tools/apps_web/remote_keys.js. The Remote page's front keys and knobs worked from a keyboard or a
 * screen reader, as the Panel's are (panel_keys.js). */
'use strict';
const {page, between, Event} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const assert = require('node:assert/strict');

const p = page('remote.html'), doc = p.doc;
const sent = [], timers = [];
Object.assign(p.ctx, {
  act(line) { sent.push(line); return true; }, send(line) { sent.push(line); return true; },
  setTimeout(fn) { timers.push(fn); return timers.length; }, clearTimeout() {}, navigator: {},
  localStorage: {getItem() { return null; }, setItem() {}},
  ptt: {press() { sent.push('ptt'); }, release() {}}, hands: {opt: {space: false}, tap() { return false; }},
});
p.run('static/js/radio_session.js');
p.eval(between(p.script, 'const held = {}', '/* ---- Audio over TCI'));

function take() { timers.splice(0).forEach(fn => fn()); return sent.splice(0); }
const click = (el, detail) => el.dispatchEvent(new Event('click', {detail}));
const key = (el, k, repeat) => el.dispatchEvent(new Event('keydown', {key: k, repeat: !!repeat}));

/* A key: a press and its release; nothing more from the click that follows a pointer's own press */
const keys = doc.querySelectorAll('[data-key]').filter(el => el.dataset.key !== 'PTT');
assert.ok(keys.length >= 24);
for (const el of keys) {
  const name = el.dataset.key;
  click(el, 0);
  assert.deepEqual(sent, ['key ' + name + ' 1'], name + ' is down until the tap is over');
  assert.deepEqual(take(), ['key ' + name + ' 1', 'key ' + name + ' 0']);
  click(el, 1);
  assert.deepEqual(take(), [], name + ' after a pointer');
}
/* Enter held repeats: one press */
const gen = doc.querySelector('[data-key=GEN]');
assert.equal(key(gen, 'Enter'), true);
assert.equal(key(gen, 'Enter', true), false);
assert.deepEqual(take(), []);

/* - and + of the three knobs */
const steps = doc.querySelectorAll('[data-knob]');
assert.equal(steps.length, 6);
for (const el of steps) {
  click(el, 0);
  assert.deepEqual(take(), ['knob ' + el.dataset.knob + ' ' + el.dataset.step]);
  click(el, 1);
  assert.deepEqual(take(), []);
}

/* The push of VOL and the MFK: reached with Tab, Enter and Space once however long held, no PTT from Space */
const rings = doc.querySelectorAll('[data-push]');
assert.equal(rings.length, 2);
for (const el of rings) {
  const push = ['key ' + el.dataset.push + ' 1', 'key ' + el.dataset.push + ' 0'];
  assert.equal(el.getAttribute('tabindex'), '0');
  for (const k of ['Enter', ' ']) {
    assert.equal(key(el, k), false);
    assert.equal(key(el, k, true), false);
    assert.deepEqual(take(), push);
  }
  click(el, 0);
  assert.deepEqual(take(), push);
  click(el, 1);
  assert.deepEqual(take(), []);
}

/* PTT stays with its own rule, and so do the page's shortcuts */
click(doc.getElementById('pttbtn'), 0);
assert.deepEqual(take(), []);
key(doc.body, 'PageUp');
assert.deepEqual(take(), ['knob mfk 1']);
key(doc.body, 'Enter');
assert.deepEqual(take(), []);
console.log('Remote page keys and knobs OK');
