#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Run the FT8 template and map offline with Python Playwright and system Chromium."""
from pathlib import Path
import shutil
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[2] / "webserver/src/x6100_webserver"
html = (root / "views/ft8.html").read_text().replace("{{!me}}", '"ON6URE"').replace("{{!grid}}", '"JO21"')
errors = []


def check(ok, name):
    if not ok:
        errors.append(name)
        print("FAIL", name)


with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
    page = browser.new_page(viewport={"width": 1280, "height": 900}, has_touch=True, offline=True)
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    page.set_content(html[html.index("<style>"):html.index("<script")])
    page.add_style_tag(path=root / "static/css/apps.css")
    for js in ("jquery-3.7.1.min.js", "app_wall.js"):
        page.add_script_tag(path=root / "static/js" / js)
    page.evaluate("""() => {
        window.RadioSession = {autoOpen: () => () => {}};
        window.commands = [];
        AppWall.connect = opts => {
            window.link = opts;
            window.receive = (head, o) => opts.onText(head, JSON.stringify(o));
            return {act: s => !!commands.push(s), status: () => {}};
        };
    }""")
    page.add_script_tag(content=html.split("<script>")[-1].split("</script>")[0])
    page.evaluate("""() => {
        link.onOpen();
        receive('state', {freq:14074000});
        window.ft = {open:1, proto:1, slot:15000, txf:1500, in:-1, logged_s:-1};
        receive('ft8', ft);
        window.row = (id, odd, t, g) => receive('ft8r', {id, t:3, x:t+' CQ G4ABC '+g, odd,
                                                        c:'G4ABC', g, f:1140, snr:-7});
        row(1, 0, '12:00:00', 'IO91');
        row(2, 0, '12:00:00', 'IO91');
        row(3, 1, '12:00:15', '');
    }""")
    loc = page.locator
    page.wait_for_timeout(400)
    check([s[:1] for s in loc("#dec .sep").all_text_contents()] == ["A", "B"], "A/B grouping")
    check(loc("#slots .active").count() == 1, "one active slot")
    check(loc("#z-in").count(), "map zoom controls")
    check(loc("#b-band-up").count(), "band controls")
    dot = loc("#dots circle").first
    dot.tap()
    check(page.evaluate("commands.length") == 0, "tap alone sends no command")
    check(loc("#answer").is_visible(), "visible send confirmation")
    if loc("#answer").is_visible():
        loc("#cancel-answer").tap()
        check(page.evaluate("commands.length") == 0, "cancel")
        dot.tap()
        loc("#answer").tap()
        loc("#dec .go").last.tap()
        check(page.evaluate("commands.splice(0)") == ["ft8 reply 3"] * 2, "latest ID, same reply as list")
    if loc("#z-in").count():
        def view():
            return loc("#map").get_attribute("viewBox")

        initial = view()
        loc("#z-in").tap()
        zoomed = view()
        check(zoomed != initial, "zoom")
        box = dot.bounding_box()
        x, y = box["x"] + box["width"]/2, box["y"] + box["height"]/2
        page.mouse.move(x, y)
        page.mouse.down()
        page.mouse.move(x + 45, y + 15, steps=5)
        page.mouse.up()
        moved = view()
        check(moved != zoomed and not loc("#answer").is_visible(), "drag from dot pans without reply")
        page.evaluate("row(4, 0, '12:00:30', 'IO91')")
        page.wait_for_timeout(400)
        check(view() == moved, "new decode keeps pan")
        loc("#z-lock").tap()
        page.mouse.move(x, y)
        page.mouse.down()
        page.mouse.move(x - 30, y, steps=5)
        page.mouse.up()
        check(view() == moved, "locked")
        loc("#z-lock").tap()
        loc("#z-reset").tap()
        check(view() == initial, "reset")
    if loc("#b-band-up").count():
        loc("#b-band-up").tap()
        loc("#b-band-down").tap()
        check(page.evaluate("commands.splice(0)") == ["ft8 bandup", "ft8 banddown"], "preset commands")
        page.evaluate("receive('ft8', {...ft, sending:1})")
        check(loc("#b-band-up").is_disabled(), "no retune while sending")
        page.evaluate("receive('ft8', ft)")
        dot.tap()
        page.evaluate("receive('state', {freq:7074000})")
        check(not loc("#answer").is_visible() and not dot.count(), "no stale station after retune")
    browser.close()

assert not errors, errors
print("FT8 browser checks passed")
