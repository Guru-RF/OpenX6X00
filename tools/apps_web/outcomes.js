/* node tools/apps_web/outcomes.js — real PTT, page status lines and clipboard action, no radio. */
'use strict';
const assert = require('node:assert/strict');
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');

for (const view of ['panel.html', 'remote.html']) {
  const p = page(view), sent = [];
  p.run('static/js/radio_session.js');
  p.eval('var $st = $("#st"), stHolds = null;');
  p.eval(between(p.script, '  function status(', view === 'panel.html' ? '  /* An https page' : '  function wsUrl('));
  const el = p.doc.getElementById('pttbtn');
  const ptt = p.ctx.RadioPtt.create({el, status: p.ctx.status, send(s) { sent.push(s); return true; }});
  // No change on the radio means no tx 0 on Remote. The timeout must allow a fresh press.
  ptt.radioTx(false);
  ptt.press();
  ptt.release();
  p.timers.at(-1).fn();
  assert.equal(ptt.state, 'idle');
  assert.equal(p.$('#outcomes pre').text(), '');
  ptt.press();
  ptt.release();
  assert.equal(ptt.err('ptt: no TX here'), true);
  assert.equal(ptt.state, 'refused');
  assert.deepEqual(sent.splice(0), ['key PTT 1 1', 'key PTT 0', 'key PTT 1 2', 'key PTT 0']);

  // TX can arrive after the release. A refusal cannot confirm RX in its place.
  ptt.press();
  if (view === 'remote.html') ptt.release();
  ptt.radioTx(true);
  ptt.release();
  if (view === 'remote.html') ptt.lost();  // Also cover a disconnect during release.
  const timer = p.timers.at(-1);
  assert.equal(timer.ms, 1500);
  timer.fn();
  assert.match(el.textContent, /RX not confirmed/);
  assert.match(el.textContent, /last.*TX/i);
  assert.match(p.$('#st').text(), /check the radio/i);
  p.ctx.status('Connected');
  assert.match(p.$('#st').text(), /RX not confirmed/);
  ptt.radioTx(true);
  ptt.err('ptt: no TX here');
  ptt.press();
  assert.deepEqual(sent, ['key PTT 1 3', 'key PTT 0']);
  assert.match(el.textContent, /RX not confirmed/);
  assert.match(p.$('#st').text(), /RX not confirmed/);
  ptt.radioTx(false);
  p.ctx.statusCheck();
  assert.match(el.textContent, /^PTT/);
  assert.equal(p.$('#st').text(), '');
  assert.match(p.$('#outcomes pre').text(), /RX confirmed.*\n.*RX not confirmed.*\n.*TX confirmed/);
}

const p = page('panel.html'), storage = new Map(), copied = [];
const token = '0123456789abcdef0123456789abcdef';
p.ctx.sessionStorage = {getItem: k => storage.get(k), setItem: (k, v) => storage.set(k, v)};
p.run('static/js/radio_session.js');
p.eval('var $st = $("#st"), stHolds = null, pend = {1:{label:"secret"}}, link = {up:false}; function pendSave() {} function refreshField() {}');
p.eval(between(p.script, '  function status(', '  /* An https page'));
p.eval(between(p.script, '  function logRow(', '  function logReconcile('));
p.ctx.logAnswer('1', 'no');
p.ctx.status('Connected');
assert.match(p.$('#st').text(), /QSO not logged/);
// Navigate in the same tab. Feed a raw server error into the real Update page.
const update = page('update.html');
update.ctx.sessionStorage = p.ctx.sessionStorage;
update.ctx.localStorage.getItem = () => token;
update.ctx.location.hash = '#t=' + token;
update.ctx.navigator.clipboard = {writeText: async text => copied.push(text)};
update.scripts.forEach(file => update.run(file));
update.run(update.script, 'views/update.html');
update.ctx.fail({responseJSON: {msg: 'password=secret token=' + token}});
assert.match(update.$('#status').text(), /secret/);
assert.deepEqual(copied, []);
update.doc.querySelector('#outcomes button').click();
assert.equal(copied.length, 1);
assert.match(copied[0], /Update operation failed.*\n.*QSO not logged/);
assert.doesNotMatch(copied[0], /secret|password|token|0123456789abcdef/i);
for (let i = 0; i < 25; ++i) update.ctx.fail({});
assert.equal(update.$('#outcomes pre').text().split('\n').length, 20);
console.log('PTT release, persistent errors and local diagnostics OK');
