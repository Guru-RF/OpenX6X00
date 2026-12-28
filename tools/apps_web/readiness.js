/* Remote on a local link without internet. The station check can fail independently of RX audio. */
'use strict';
const {page, Event} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const assert = require('node:assert/strict');
const p = page('remote.html'), sent = [];
p.ctx.navigator.onLine = false;
p.doc.getElementById('cv').getContext = () => ({});
p.ctx.AudioContext = class { resume() {} };
p.run('static/js/radio_session.js');
p.ctx.RadioLink = {create: () => ({up: true, connect() {}, send(s) { sent.push(s); return true; }})};
p.eval(p.script);

const checks = p.doc.getElementById('readiness');
checks.open = true;
checks.dispatchEvent(new Event('toggle'));
const req = p.$.requests.find(r => r.url === '/api/station/readiness');
assert.ok(req);
req.fail(503);
p.doc.getElementById('snd').click();
assert.equal(sent.length, 1);
assert.match(sent[0], /audio_start:0;/);

checks.dispatchEvent(new Event('toggle'));
const state = {station: 'ON6URE · JO20', clock: 'NTP', storage: 'read-only · 100 MB free',
  mic: 'Hand', app: 'FT8', ft8: 'check card for logging', winlink: 'ARDOP · Winlink off', cw: 'close FT8'};
p.$.requests.at(-1).ok(state);
for (const [k, value] of Object.entries(state)) assert.equal(p.$('#check-' + k).text(), value);
assert.equal(p.$('#snd').attr('aria-pressed'), 'true');
assert.equal(sent.length, 1, 'checking must not send anything to the radio');
for (const [button, row] of [['station', 'station'], ['audio', 'mic'], ['storage', 'storage']]) {
  p.doc.getElementById(button + '-settings').click();
  assert.equal(sent.pop(), 'settings ' + row);
}
