// SPDX-License-Identifier: LGPL-2.1-or-later
// Exercise the view's actual editor factory with in-memory fields and no browser or HTTP calls.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const view = file => fs.readFileSync(path.join(process.argv[2], "views", file), "utf8");
const html = view("bands.html");
let editor;
function field() {
    return {
        val(v) { if (!arguments.length) return this.value; this.value = v; return this; },
        prop(name, v) { if (arguments.length === 1) return this[name]; this[name] = v; return this; },
        text(v) { this.caption = v; return this; }
    };
}
const context = {
    $: Object.assign(field, {ajax() {}}),
    listEditor: options => { editor = options; },
    mhzInput: hz => field().val(hz / 1e6),
    mhzToHz: input => Math.round(input.val() * 1e6),
    mode_map: {}, choice: (_, m) => field().val(m)
};
const script = html.split("<script>").at(-1).split("</script>")[0];
vm.runInNewContext(script, context);
assert.equal(editor.columns.length, 7);
assert.equal(editor.url, "/api/bands");
const payload = {name: "40m SSB", group: "Portable", start_freq: 7040000, stop_freq: 7200000,
                 params: {vfoa_mode: 0, tx_shift: 5000}, type: 1};
const fields = editor.columns.map(c => c.edit(payload));
assert.deepEqual(JSON.parse(JSON.stringify(editor.read(fields))), payload);
fields[1].val("  ");
assert.equal(editor.read(fields).group, "");
assert.equal(editor.columns[1].edit(editor.blank()).val(), "");
assert.equal(editor.columns[1].show({group: "Home"}).caption, "Home");
const display = view("display.html");
for (const [key, title] of [["band_key_mode", "Band keys follow current mode"],
                            ["dial_follow_mode", "Main dial follows mode"],
                            ["band_list_name", "Band name from list"],
                            ["mode_from_plan", "Mode from band plan"]]) {
    assert.equal(display.split('["' + key + '", "' + title + '"').length, 2);
    assert.ok(display.split('["' + key + '"')[1].split("\n")[0].includes('"sw"'));
}
