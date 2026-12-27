/* Run with node tools/apps_web/js8_band.js. The JS8 page's band activity says where the radio went when the band or
 * the frequency changes, as the radio's own list does (#582). */
'use strict';
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const assert = require('node:assert/strict');

const p = page('js8.html');
Object.assign(p.ctx, {js8: null, chat: {msgs: [], live: {}}, notes: -1, chatAdd() {}, showStations() {}, pick() {},
                      showNote() {}, showJs8() {}, autoOpen() {}, COL: {}, heardAt: [], map: {heard() {}}, wf: {redraw() {}, row() {}}});
p.run('static/js/app_wall.js');
p.ctx.AppWall = p.eval('AppWall');
p.ctx.AppWall.flag = () => null;
let link;
p.ctx.AppWall.connect = o => { link = o; };
p.eval(between(p.script, 'const pad = AppWall.pad', 'const ME ='));
p.eval('const SUB_L = [];');
p.eval(between(p.script, 'const $band = $("#band")', 'function showStations('));
p.eval(between(p.script, 'radio = AppWall.connect({', 'AppWall.fit();'));

let id = 0;
const at = (where, open = 1) => link.onText('js8', JSON.stringify({open, where}));
const msg = (x, more) => link.onText('js8r', JSON.stringify(Object.assign({id: ++id, utc: 120000, snr: 1, f: 1500, fr: 'G4ABC', x}, more)));
/* the list as it reads: the messages, and the band lines */
const list = () => p.doc.querySelectorAll('#band > .row:not(.thead), #band > .moved').map(el =>
  el.classList.contains('moved') ? '-- ' + el.textContent : el.querySelector('.m').textContent);

/* At the connection the state comes before the messages kept: no line above them */
link.onOpen(); at('JS8 40M'); msg('one'); at('JS8 40M'); msg('two');
assert.deepEqual(list(), ['one', 'two']);
at('JS8 20M'); at('JS8 20M'); msg('three');
assert.deepEqual(list(), ['one', 'two', '-- JS8 20M', 'three']);
/* Bands stepped through with nothing heard: the last one only */
at('JS8 17M'); at('JS8 15M'); at('JS8 14078.5 kHz'); msg('four');
assert.deepEqual(list(), ['one', 'two', '-- JS8 20M', 'three', '-- JS8 14078.5 kHz', 'four']);
/* The app closed has no band; opened again on another one it says so */
at('', 0); assert.equal(list().length, 6);
at('JS8 14078.5 kHz'); assert.equal(list().length, 6);
at('', 0); at('JS8 10M');
assert.equal(list().at(-1), '-- JS8 10M');
/* Connected again, on another band: the lists start over, the messages kept without a line */
link.onOpen(); at('JS8 80M'); msg('five');
assert.deepEqual(list(), ['five']);
/* Nothing heard yet: nothing to set apart, and the hint stays alone */
link.onOpen(); at('JS8 80M'); at('JS8 40M');
assert.deepEqual(list(), []);
/* The name is text, never markup */
msg('six'); at('<b>x</b>');
assert.deepEqual(list(), ['six', '-- <b>x</b>']);
console.log('JS8 band lines OK');
