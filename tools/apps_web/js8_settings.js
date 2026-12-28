// Returning from Macros should refresh an open JS8 settings form without losing a draft.
'use strict';
const {page, between} = require('../../docs/audit/repro-2026-10-24/browser-dom.js');
const assert = require('node:assert/strict');

const p = page('js8.html');
let info = 'OLD';
p.$.ajax = request => {
  assert.equal(request.url, '/api/js8_texts');
  assert.equal(request.type, 'GET');
  request.success({info, status: '', groups: '@X6100'});
  request.complete();
};
p.eval(between(p.script, 'const fields = ["groups"', 'const MYCALL ='));
p.$('#js8-settings').prop('open', true).trigger('toggle');
const field = p.$('#js8-info');
assert.equal(field.val(), 'OLD');
info = 'NEW';
p.win.dispatchEvent(new p.Event('focus'));
assert.equal(field.val(), 'NEW');
p.type(field[0], 'DRAFT');
p.win.dispatchEvent(new p.Event('focus'));
assert.equal(field.val(), 'DRAFT');
