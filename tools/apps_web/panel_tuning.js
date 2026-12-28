/* node tools/apps_web/panel_tuning.js — Panel frequency entry and the X6200's symmetric filters (#40). */
'use strict';
const assert = require('node:assert/strict');
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const p = page('panel.html'), sent = [];
p.run('static/js/radio_session.js');
p.ctx.state = {freq: 7100000};
p.ctx.set = (...args) => sent.push(args);
p.eval('var tuneWant, tuneTimer, want = {}; function mayAct() { return true; } function showState() {}');
for (const [from, to] of [
  ['const MODES =', 'const AGCS ='], ['function fmtFilter(', '/* ---- Theme and layout'],
  ['function keyTone(', 'function hzToX('], ['function tuneTo(', 'function roundStep('],
  ['/* ---- Pop-ups ---- */', '/* ---- Controls ---- */']
]) p.eval(between(p.script, from, to));

const {parseFreq} = p.ctx;
for (const text of ['14074', '14074.000 kHz', ' 14.074 MHz ', '14.074mhz', '14074000 Hz'])
  assert.equal(parseFreq(text), 14074000, text);
assert.equal(parseFreq('14.074001 MHz'), 14074001);
assert.equal(parseFreq('.1 MHz'), 100000);
assert.equal(parseFreq('55000'), 55000000);
assert.equal(parseFreq('60000'), null);  // X6100, between HF and the transverter ranges
assert.equal(parseFreq('144500'), 144500000);
p.eval('nModes = 10');
assert.equal(parseFreq('59999.999'), 59999999);
assert.equal(parseFreq('60000'), 60000000);
assert.equal(parseFreq('1000 MHz'), 1000000000);

const find = sel => p.doc.querySelector('#pop ' + sel);
const tap = key => p.doc.querySelectorAll('#pop .pad button').find(b => b.textContent === key).click();
const invalid = ['', '.', '0', '-14074', '14..074', '14.074 MHz junk', '1e6 Hz', '100.0001', '99999 Hz', '1000001'];
for (const text of invalid) assert.equal(parseFreq(text), null, text);

for (const method of ['keyboard', 'paste', 'keypad']) {
  p.ctx.popFreq();
  const field = find('input'), tune = find('.ok');
  assert.equal(find('label').getAttribute('for'), field.id);
  if (method === 'keyboard') {
    p.type(field, '14074');
    p.type(field, '14074x');
    assert.ok(tune.disabled);
    assert.equal(find('[role=status]').textContent, 'Invalid frequency');
    p.key('keydown', 'Enter');
    assert.equal(p.ctx.want.freq, undefined);
    assert.equal(p.ctx.state.freq, 7100000);
    assert.equal(p.doc.activeElement, field);
  }
  if (method === 'keypad') {
    // The test DOM has no text selection API.
    field.selectionStart = field.selectionEnd = 0;
    field.setRangeText = (text, start, end) => {
      field.value = field.value.slice(0, start) + text + field.value.slice(end);
      field.selectionStart = field.selectionEnd = start + text.length;
    };
    ['kHz', 'MHz', ...'14.075⌫4'].forEach(tap);
  } else p.type(field, method === 'paste' ? ' 14074000 Hz ' : '14074');
  assert.equal(find('[role=status]').textContent, '14074000 Hz');
  assert.equal(p.ctx.want.freq, undefined);
  assert.equal(sent.length, 0);
  if (method === 'keyboard') p.key('keydown', 'Enter');
  else tune.click();
  p.timers.splice(0).forEach(t => t.fn());
  assert.deepEqual(sent.splice(0), [['freq', 14074000]]);
  assert.equal(p.ctx.state.freq, 7100000);
  delete p.ctx.want.freq;
}

for (const [mode, highs] of [[8, [2500, 3000, 4000, 5000, 6000]], [9, [5000, 6000, 7000, 8000]]]) {
  const edges = p.ctx.filterPresets({mode});
  assert.deepEqual(Array.from(edges, e => [...e]), highs.map(h => [0, h]));
  for (const [flo, fhi] of edges) {
    assert.deepEqual([...p.ctx.passband({mode, flo, fhi})], [-fhi, fhi]);
    assert.equal(p.ctx.filterWidth(mode, flo, fhi), mode === 9 ? 2 * fhi : fhi);
  }
}
console.log('Panel frequency entry and SAM/WFM filters OK');
