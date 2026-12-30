#!/usr/bin/env node
/* The Winlink page's own script (webserver/.../views/winlink.html) under Node, on the small DOM of the audit's
 * browser-dom.js: the Before you connect card from the radio file's values as /api/winlink gives them. The Power
 * row: PWR under Winlink's 7 W, over it, the X6200 on its battery, where it is 5 W and the row says why, and a
 * transverter's TX power limit (#104), 0.5 W, said as such. The SWR hold row: none, on the radio's band (red), on
 * another band (the radio transmits), and from a GUI before #147 (every band held). The Filter row for XARA's
 * three bandwidths, the Connections card's Modem row with XARA's speed, and the Station card's rows for the modem
 * chosen (XARA's bandwidth and the VARA HF licence tick box with XARA only). The whole page, its first answer and
 * its refreshes: the Station card's Modem row follows the radio's choice, which Pat's connection through the other
 * transport changes (#296), unless a choice made on the page is not saved yet. The Session row while APP > Mail
 * listens for P2P calls (#357).
 * Prints PAGE OK; exits 1 at the first failure. Run from winlink_web_test.py, or `node winlink_page_test.js` */
'use strict';
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');

let failed = false;
function check(what, ok, got) {
  console.log((ok ? '  ok: ' : 'FAIL: ') + what + (got !== undefined ? ' (' + got + ')' : ''));
  if (!ok) failed = true;
}

const p = page('winlink.html');
p.eval(between(p.script, '// 14105000 as "14.105.000"', '// The outcomes the supervisor keeps apart'));

/* The radio file of a GUI with a modem on its socket, simplex on 14.105 in USB-D, its filters wide */
const RADIO = {modem: 'connected', rx: 14105000, tx: 14105000, mode: 'USB-D', simplex: '', filter_low: 100,
               filter_high: 2900, tx_filter_low: 0, tx_filter_high: 0, pwr: 5.0, cap: 7.0, cap_battery: 0, app: '',
               locked: 0, swr_hold: 0, refused: '', refused_age: null};
function power(radio) {
  p.ctx.st = {state: 'running', modem_choice: 'ardop', bandwidth: 500, radio: Object.assign({}, RADIO, radio)};
  p.eval('renderRadio(st)');
  return p.$('#r-pwr').text() + ', ' + p.$('#r-pwr-n').text();
}

const UNDER = "The radio's PWR; Winlink at most ", BATTERY = ', as the radio runs on its battery';
const XVTR = ", the transverter's TX power limit";
let row = power({});
check('PWR 5 W: 5.0 W, Winlink at most 7 W', row === '5.0 W, ' + UNDER + '7 W', row);
row = power({pwr: 10.0});
check('PWR 10 W: 7.0 W, and that it is Winlink\'s most', row === '7.0 W, PWR is 10.0 W: Winlink sends at most 7 W', row);
row = power({cap: 5.0, cap_battery: 1});
check('the X6200 on its battery: 5.0 W, and why', row === '5.0 W, ' + UNDER + '5 W' + BATTERY, row);
row = power({pwr: 3.0, cap: 5.0, cap_battery: 1});
check('on its battery at PWR 3 W: 3.0 W, and why at most 5', row === '3.0 W, ' + UNDER + '5 W' + BATTERY, row);
row = power({pwr: 8.0, cap: 5.0, cap_battery: 1});
check('on its battery, PWR not down yet: 5.0 W', row === '5.0 W, PWR is 8.0 W: Winlink sends at most 5 W' + BATTERY, row);
row = power({cap_battery: undefined});
check('a GUI that writes no cap_battery: as before', row === '5.0 W, ' + UNDER + '7 W', row);
row = power({pwr: 0.5, cap: 0.5, cap_transverter: 1});
check('a transverter\'s 0.5 W limit: 0.5 W, at most 0.5 W, and why', row === '0.5 W, ' + UNDER + '0.5 W' + XVTR, row);
row = power({pwr: 2.0, cap: 0.5, cap_transverter: 1});
check('on the transverter, PWR not down yet: 0.5 W', row === '0.5 W, PWR is 2.0 W: Winlink sends at most 0.5 W' + XVTR, row);

function swr(radio) {
  p.ctx.st = {state: 'running', modem_choice: 'ardop', bandwidth: 500, radio: Object.assign({}, RADIO, radio)};
  p.eval('renderRadio(st)');
  const red = p.$('#r-swr').css('color') === 'var(--err)';
  return p.$('#r-swr').text() + ', ' + p.$('#r-swr-n').text() + (red ? ' (red)' : '');
}

row = swr({});
check('no SWR hold', row === 'None, 5 minutes without TX on a band after high SWR stops a Winlink transmission there',
      row);
row = swr({swr_hold: 230, swr_hold_where: 'on 30m', swr_hold_here: 1});
check('the hold on 30 m, the radio there: red', row === '4 min left on 30m, High SWR stopped a Winlink transmission ' +
      'on 30m: no TX there until the hold ends. Check the antenna and the tuner (red)', row);
row = swr({swr_hold: 230, swr_hold_where: 'on 30m', swr_hold_here: 0});
check('the hold on 30 m, the radio on 40 m: it transmits', row === '4 min left on 30m, High SWR stopped a Winlink ' +
      'transmission on 30m. The radio is outside that hold: it transmits here', row);
row = swr({swr_hold: 230, swr_hold_where: 'near 7.250.000 MHz', swr_hold_here: 1});
check('a hold off the bands, by its frequency', row === '4 min left near 7.250.000 MHz, High SWR stopped a Winlink ' +
      'transmission near 7.250.000 MHz: no TX there until the hold ends. Check the antenna and the tuner (red)', row);
row = swr({swr_hold: 230});
check('a GUI before #147: the hold everywhere', row === '4 min left, High SWR stopped a Winlink transmission: no TX ' +
      'until the hold ends. Check the antenna and the tuner (red)', row);

function filter(st, radio) {
  p.ctx.st = Object.assign({state: 'running', modem_choice: 'xara', bandwidth: 500, mercury_bandwidth: 2300,
                            radio: Object.assign({}, RADIO, radio)}, st);
  p.eval('renderRadio(st)');
  const red = p.$('#r-filter').css('color') === 'var(--err)';
  return p.$('#r-filter').text() + ', ' + p.$('#r-filter-n').text() + (red ? ' (red)' : '');
}
row = filter({xara_bandwidth: 2300});
check("XARA at 2300 Hz: VARA HF's 350-2650 Hz, the RX filter covers it",
      row === "100-2900 Hz, Covers XARA's 350-2650 Hz at 2300 Hz", row);
row = filter({xara_bandwidth: 500});
check('XARA at 500 Hz: 1240-1760 Hz', row === "100-2900 Hz, Covers XARA's 1240-1760 Hz at 500 Hz", row);
row = filter({xara_bandwidth: 2750}, {tx_filter_low: 160, tx_filter_high: 3000});
check('XARA at 2750 Hz: 120-2880 Hz, past a TX filter from 160 Hz (red)', row === "100-2900 Hz, Does not cover " +
      "XARA's 120-2880 Hz at 2750 Hz; TX filter 160-3000 Hz: widen the TX filter (red)", row);
row = filter({modem_choice: 'mercury'});
check("Mercury 1.9.25 at 2300 Hz: 375-2625 Hz", row === "100-2900 Hz, Covers Mercury's 375-2625 Hz at 2300 Hz", row);
row = filter({modem_choice: 'mercury', mercury_bandwidth: 2750});
check("Mercury at 2750 Hz: 125-2875 Hz", row === "100-2900 Hz, Covers Mercury's 125-2875 Hz at 2750 Hz", row);
row = filter({modem_choice: 'mercury', mercury_bandwidth: 500});
check("Mercury at 500 Hz: 1200-1800 Hz", row === "100-2900 Hz, Covers Mercury's 1200-1800 Hz at 500 Hz", row);

p.eval(between(p.script, 'const PW_STATE', '// 14105000 as "14.105.000"'));     // the names the rows say
p.eval(between(p.script, '// The outcomes the supervisor keeps apart', 'const form = EditFlow.form'));
function modemRow(st) {
  p.ctx.st = Object.assign({state: 'running', service: 'running', session: 'idle', modem: 'ready'}, st);
  p.eval('renderConnections(st)');
  return p.$('#c-modem').text() + ', ' + p.$('#c-modem-n').text();
}
row = modemRow({modem_choice: 'ardop', data2g: 'running'});
check('temporary Data2G overrides the saved modem in status', row === "Ready, Data2G on the radio's audio", row);
row = modemRow({modem_choice: 'xara'});
check("XARA ready, its REGISTERED line not read yet", row === "Ready, XARA on the radio's audio", row);
row = modemRow({modem_choice: 'xara', speed: 'free'});
check("XARA at the free speed", row === "Ready, VARA's free speed levels, XARA on the radio's audio", row);
row = modemRow({modem_choice: 'xara', speed: 'full'});
check('XARA at full speed, the licence ticked',
      row === "Ready, full speed (VARA HF licence ticked), XARA on the radio's audio", row);
row = modemRow({modem_choice: 'xara', modem: 'waiting', speed: 'free'});
check('waiting for the audio: the speed too', row === "Waiting for the radio's audio, VARA's free speed levels, " +
      "XARA on the radio's audio", row);
row = modemRow({modem_choice: 'mercury', speed: 'free'});
check('Mercury: no speed of its own', row === "Ready, Mercury on the radio's audio", row);
row = modemRow({state: 'off', modem_choice: 'xara', speed: 'full'});
check('off: Off', row === "Off, XARA on the radio's audio", row);

function sessionRow(st) {
  p.ctx.st = Object.assign({state: 'running', service: 'running', session: 'idle', modem: 'ready',
                            modem_choice: 'ardop'}, st);
  p.eval('renderConnections(st)');
  return p.$('#c-session').text();
}
row = sessionRow({});
check('no connection, nothing listens: Idle', row === 'Idle', row);
row = sessionRow({listening: 'ardop', listen_hz: '7101500'});
check("APP > Mail's Listen on (#357): listening, and where",
      row === 'Listening for P2P calls on 7.101.500 (APP > Mail)', row);
row = sessionRow({session: 'connected', listening: 'ardop', listen_hz: '7101500'});
check('a call answered: Connected', row === 'Connected', row);
row = sessionRow({state: 'off', listening: 'ardop'});
check('off: Off', row === 'Off', row);

p.eval(between(p.script, "// The chosen modem's rows only", '$("#modem").on("change", showModem);'));
const ROWS = ['#row-bandwidth', '#row-mercury-bandwidth', '#row-xara-bandwidth', '#row-vara-licence'];
function shown(modem) {
  p.$('#modem').val(modem);
  p.eval('showModem()');
  return ROWS.filter(r => p.$(r)[0].style.display !== 'none').join(' ');
}
row = shown('ardop');
check("ARDOP: its bandwidth only", row === '#row-bandwidth', row);
row = shown('mercury');
check("Mercury: its bandwidth only", row === '#row-mercury-bandwidth', row);
row = shown('xara');
check("XARA: its bandwidth and the VARA HF licence", row === '#row-xara-bandwidth #row-vara-licence', row);

/* The whole page, as a browser runs it: edit_flow.js, then its script; the answers to its requests given here */
const q = page('winlink.html');
q.run('static/js/edit_flow.js');
q.run(q.script, 'views/winlink.html');
const ST = {state: 'running', text: 'Running as N0AAA', pat: 'running', enabled: true, mycall: '', locator: '',
            bandwidth: 500, modem_choice: 'ardop', mercury_bandwidth: 2300, xara_bandwidth: 2300, vara_licence: false,
            installed: true, xara_installed: true, host_ok: true, port: 8080, password: 'page', radio: {}};
function answer(st) {
  const r = q.$.requests.pop();
  r.ok(Object.assign({}, ST, st));
}
function station() {
  const rows = ROWS.filter(r => q.$(r)[0].style.display !== 'none').join(' ');
  return q.$('#modem').val() + ' (' + rows + ')' + (q.$('#status').hasClass('form-unsaved') ? ', Unsaved' : '');
}
function refreshed(st) {
  q.eval('refresh()');
  answer(st);
  return station();
}
answer({});
row = station();
check('the first answer: ARDOP', row === 'ardop (#row-bandwidth)', row);
q.$('#modem').val('verityrf').trigger('change');
q.$('#conf').trigger('submit');
const selection = q.$.requests.pop();
check('Save chooses VerityRF', selection.body.modem_choice === 'verityrf');
selection.ok(Object.assign({}, ST, {modem_choice: 'verityrf'}));
check('no XARA licence or other modem settings', station() === 'verityrf ()', station());
let leave;
q.ctx.fetch = (url, opts) => { leave = JSON.parse(opts.body); return Promise.resolve(); };
q.win.dispatchEvent(new q.Event('pagehide'));
check('leaving releases this visit', leave && leave.verityrf_keep === false &&
      leave.verityrf_page === selection.body.verityrf_page);
row = refreshed({});
check('back to ARDOP', row === 'ardop (#row-bandwidth)', row);
row = refreshed({modem_choice: 'xara'});
check("Pat's VARA HF connection switched to XARA: the row follows, nothing to save",
      row === 'xara (#row-xara-bandwidth #row-vara-licence)', row);
q.$('#modem').val('mercury').trigger('change');
row = refreshed({modem_choice: 'ardop'});
check('Mercury chosen here, not saved: kept as chosen', row === 'mercury (#row-mercury-bandwidth), Unsaved', row);
q.$('#modem').val('xara').trigger('change');
row = refreshed({modem_choice: 'ardop'});
check("the choice back to the radio's: the row follows again", row === 'ardop (#row-bandwidth)', row);
q.$('#mycall').val('N0AAA').trigger('input');
row = refreshed({modem_choice: 'mercury'});
check('another field being edited: the row follows, the edit kept and unsaved',
      row === 'mercury (#row-mercury-bandwidth), Unsaved' && q.$('#mycall').val() === 'N0AAA', row);

if (failed) process.exit(1);
console.log('PAGE OK');
