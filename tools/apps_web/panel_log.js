/* The Panel's Log tab with a dropped logq reply, a reload and a radio restart. */
'use strict';
const assert = require('node:assert/strict');
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const sent = [], saved = new Map(), outcomes = [];
const activation = {context: '123:P:BE-1234', programme: 'POTA', ref: 'BE-1234', count: 1,
  station: 'ON6URE', grid: 'JO21', profile: 'Portable', spot: 'Posted', qrz: 'Unconfirmed', wavelog: 'Waiting',
  last: {file: '20261104-1800_BE-1234.adi', n: 0, id: '0123456789ab', call: 'DL1ABC', rst_sent: '59', rst_rcvd: '57',
         freq: '14.200000', mode: 'SSB', qso_date: '20261104', time_on: '180414', my_pota_ref: 'BE-1234'}};

function open() {
  const p = page('panel.html');
  Object.assign(p.ctx, {FUNNEL: false, pref: {}, savePref() {}, status() {}, link: {up: true}, RadioLink: {age: () => '1 s'},
    radioOutcome(result) { outcomes.push(result); },
    send(line) { sent.push(line); return true; }, $box: p.$('#popbox'), pop: {open() {}}, popClose() {},
    localStorage: {get length() { return saved.size; }, key: i => [...saved.keys()][i], getItem: k => saved.get(k),
                   setItem: (k, v) => saved.set(k, v), removeItem: k => saved.delete(k)}});
  p.$('#tab-log').addClass('cur');
  p.eval(between(p.script, '/* ---- Field Ops ---- */', 'let screenOn ='));
  p.eval('logReconcile()');
  return p;
}

let p = open();
p.$.requests.pop().ok({...activation, count: 0, last: null});
p.$('#lg-call').val('DL1ABC');
p.$('#lg-rr').val('57');
p.$('#lg-log').trigger('click').trigger('click');
assert.equal(sent.length, 1);
assert.match(sent[0], /^logq \d+ @123:P:BE-1234\|DL1ABC\|59\|57\|$/);
const id = sent[0].split(' ')[1];
p = open();
assert.equal(sent[1], sent[0].replace('logq ', 'logq? '));
p.$.requests.pop().ok(activation);
p.eval('logAnswer("' + id + '", "pending"); logAnswer("' + id + '", "unknown")');
assert.deepEqual(outcomes, ["unknown"]);
p.$('#lg-call').val('DL1ABC');
p.$('#lg-log').trigger('click');
assert.equal(sent.filter(s => s.startsWith('logq ')).length, 1);
assert.doesNotMatch(p.$('#lgrows').text(), /Send again/);
for (const value of ['POTA', 'BE-1234', 'Portable', 'DL1ABC', '14.200000', 'SSB', '18:04:14 UTC', 'Posted', 'Unconfirmed', 'Waiting'])
  assert.ok(p.$('#lg-field').text().includes(value), value);

p.$('#lgrows button').first().trigger('click');
assert.equal(sent[2], sent[1]);
p.eval('logAnswer("' + id + '", "ok")');
assert.deepEqual(outcomes, ["unknown", "logged"]);
assert.equal(saved.size, 0);
assert.equal(p.$('#lg-call').val(), '');
p.$('#lg-call').val('W1AW');
p.$('#lg-correct').trigger('click');
// A newer contact arrives while the correction is open. The edit stays on the displayed one.
p.$.requests.pop().ok({...activation, count: 2, last: {...activation.last, n: 1, id: 'abcdef123456', call: 'F4ABC'}});
p.$('#popbox input').first().val('DL1XYZ');
p.$('#popbox .primary').trigger('click');
const edit = p.$.requests.at(-1);
assert.equal(edit.type, 'PUT');
assert.equal(edit.url, '/api/logs/20261104-1800_BE-1234.adi/0?id=0123456789ab');
assert.deepEqual(edit.body, {call: 'DL1XYZ'});
assert.equal(p.$('#lg-call').val(), 'W1AW');
assert.equal(sent.length, 3);
console.log('Panel activation, receipt query and correction OK');
