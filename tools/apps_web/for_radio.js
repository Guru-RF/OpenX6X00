/* node tools/apps_web/for_radio.js — the two pages share one keyboard policy and one browser preference. */
'use strict';
const assert = require('node:assert/strict');
const {page, between, Event} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');

const storage = new Map();
function load(view) {
  const p = page(view);
  p.ctx.localStorage = {getItem: k => storage.get(k), setItem: (k, v) => storage.set(k, v)};
  p.run('static/js/radio_session.js');
  const hands = p.ctx.RadioPttHands.create({el: p.doc.getElementById('pttopts')});
  const ptt = p.doc.getElementById('pttbtn');
  const option = p.doc.querySelector('[data-o=space]');
  function check(target, space = false, arrows = true) {
    for (const [key, expected] of [[' ', space], ['Enter', false], ['ArrowRight', arrows]]) {
      const result = p.ctx.RadioSession.forRadio({target, key}, ptt, hands.opt.space);
      assert.equal(result, expected, view + ' ' + (target.id || target.tagName) + ' ' + JSON.stringify(key));
    }
  }
  return {p, check, option, ptt};
}

for (const view of ['panel.html', 'remote.html']) {
  storage.clear();
  assert.equal(load(view).option.checked, false);
  storage.set('x6100ptt', '{"space":"true"}');
  assert.equal(load(view).option.checked, false);
  storage.set('x6100ptt', JSON.stringify({tap: true, hs: 'off', mute: false}));
  const {p, check, option, ptt} = load(view);
  const doc = p.doc;
  assert.equal(option.checked, false);
  check(doc.body);
  check(doc.documentElement);
  check(ptt, true);
  check(doc.getElementById('snd'));
  const field = doc.querySelector(view === 'panel.html' ? '#lg-call' : '#pic');
  check(field, false, false);

  option.checked = true;
  option.dispatchEvent(new Event('change'));
  assert.equal(JSON.parse(storage.get('x6100ptt')).tap, true);
  check(doc.body, true);
  check(doc.documentElement, true);
  check(ptt, true);
  check(doc.getElementById('snd'));
  check(doc.querySelector('a[href]'));
  check(field, false, false);
  check(option, false, false);
  const reloaded = load(view);
  assert.equal(reloaded.option.checked, true);
  reloaded.check(reloaded.p.doc.body, true);

  const session = p.ctx.RadioSession.create({el: doc.getElementById('ses'), send() {}});
  const pair = doc.querySelector('.ses');
  pair.focus();
  pair.click();
  assert.equal(doc.activeElement, doc.querySelector('.spop input'));
  check(doc.body, false, false);
  check(ptt, false, false);
  p.key('keydown', 'Tab', null, {shiftKey: true});
  assert.equal(doc.activeElement.textContent, 'Cancel');
  p.key('keydown', 'Tab');
  assert.equal(doc.activeElement, doc.querySelector('.spop input'));
  p.key('keydown', 'Escape');
  assert.equal(doc.activeElement, pair);
  assert.equal(session.pairing, false);
  session.sessionsOpen();
  p.key('keydown', 'Escape');
  session.onText('sessions', '[]');
  assert.equal(doc.activeElement, pair);
  check(doc.body, true);

  if (view === 'panel.html') {
    check(doc.querySelector('[role=tab]'));
    p.eval(between(p.script, '/* ---- Pop-ups ---- */', '/* ---- Controls ---- */'));
    const freq = doc.getElementById('freq');
    freq.focus();
    p.ctx.popFreq();
    check(doc.body, false, false);
    check(ptt, false, false);
    assert.equal(doc.activeElement, doc.querySelector('#pop button'));
    p.key('keydown', 'Escape');
    assert.equal(doc.activeElement, freq);
  }
}
console.log('Panel and Remote keyboard shortcuts OK');
