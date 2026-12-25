/* Run with node tools/apps_web/panel_toggles.js. Exercise both the native setting
 * listener and the FT8 click handlers on the Panel's own buttons (#537). */
'use strict';
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');

const p = page('panel.html');
const sent = [];
p.ctx.link = {send(line) { sent.push(line); return true; }};
p.ctx.state = {};  // The setting listener only sends after the first state update.
p.eval(between(p.script, 'function send(s)', 'function fmtFreq('));
p.eval(between(p.script, '/* ---- Controls ---- */', '$("#b-mode").on'));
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
for (const name of ['pre', 'att', 'nb', 'nr', 'atu']) {
  p.ctx.state[name] = 0;
  checkClick('b-' + name, 'set ' + name + ' 1');
  p.ctx.state[name] = 1;
  checkClick('b-' + name, 'set ' + name + ' 0');
}
if (!process.exitCode) console.log('Panel FT8 and setting toggles OK');
