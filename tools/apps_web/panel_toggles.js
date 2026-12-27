/* Run with node tools/apps_web/panel_toggles.js. Exercise both the native setting
 * listener and the FT8 click handlers on the Panel's own buttons (#537). */
'use strict';
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const assert = require('node:assert/strict');

const p = page('panel.html');
const sent = [];
p.ctx.link = {send(line) { sent.push(line); return true; }};
p.ctx.state = {};  // The setting listener only sends after the first state update.
p.eval(between(p.script, 'function send(s)', 'function fmtFreq('));
p.eval(between(p.script, '/* ---- Controls ---- */', '$("#b-mode").on'));
for (const item of p.doc.querySelectorAll('#ftl li')) item.lastElementChild = item.children.at(-1);
p.eval(between(p.script, 'const PROTOS =', '/* The newest at the bottom'));
p.eval(between(p.script, '$("#ft-open").on', 'const cwEl ='));

function checkClick(id, expected) {
  sent.length = 0;
  p.doc.getElementById(id).click();
  if (sent.some(line => line.startsWith('set undefined')) || sent.length !== 1 || sent[0] !== expected) {
    console.error(id + ': expected only ' + expected + ', got ' + JSON.stringify(sent));
    process.exitCode = 1;
  }
}

for (const action of ['txcall', 'cq', 'auto', 'hold']) {
  checkClick('ft-' + action, 'ft8 ' + action);
}
p.eval('ft8 = {open:1, proto:1, gatherer:0, gathering:0, limit:15, in:-1}; showFt8()');
checkClick('ft-gatherer', 'ft8 gatherer 1');
checkClick('ft-limit', 'ft8 limit 30');
p.eval('ft8.gatherer = 1; ft8.limit = 0; showFt8()');
assert.equal(p.$('#ft-gatherer span').text(), 'Ready');
assert.equal(p.$('#ft-limit span').text(), 'Off');
checkClick('ft-cq', 'ft8 cq');
p.eval('Object.assign(ft8, {gathering:1, tx:1, cq:1, next:"W1AW ON6URE RR73"}); showFt8()');
assert.equal(p.$('#ft-gatherer span').text(), 'Running');
assert.equal(p.$('#ft-limit').prop('disabled'), true);
checkClick('ft-cq', 'ft8 stop');
checkClick('ft-gatherer', 'ft8 gatherer 0');
p.eval('ft8 = {open:1, proto:2, gatherer:0}; showFt8()');
assert.equal(p.$('#ft-gatherer').prop('disabled'), true);
for (const name of ['pre', 'att', 'nb', 'nr', 'atu']) {
  p.ctx.state[name] = 0;
  checkClick('b-' + name, 'set ' + name + ' 1');
  p.ctx.state[name] = 1;
  checkClick('b-' + name, 'set ' + name + ' 0');
}
if (!process.exitCode) console.log('Panel FT8 and setting toggles OK');
