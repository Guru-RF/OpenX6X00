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
    page.set_default_timeout(4000)
    header = '<header><div class="bar"><div class="brand"><small></small></div><nav></nav></div></header>'
    page.set_content(header + "<main>" + html[html.index('<div class="app-page'):html.index("<script")] + "</main>")
    for css in ("base.css", "apps.css", "ft8_mobile.css"):
        page.add_style_tag(path=root / "static/css" / css)
    for js in ("jquery-3.7.1.min.js", "radio_session.js", "app_wall.js", "ft8_desk.js",
               "ft8_control.js", "ft8_mobile.js"):
        page.add_script_tag(path=root / "static/js" / js)
    page.evaluate("""world => {
        window.fetch = async url => {
            if (url.startsWith("/static/img/world.svg")) return {text: () => world};
            throw Error("Unexpected request " + url);
        };
        $.ajax = o => {
            if (o.url === "/api/digital_modes") o.success([7074000,10136000,14074000,18100000].map(freq => ({freq,type:0})));
            else if (o.url === "/api/logs") o.success({qsos:[]});
            else o.error();
        };
        window.commands = [];
        window.RadioLink = {
            health() {},
            create(o) {
                window.link = o;
                window.receive = (head, obj) => o.onText(head + " " + JSON.stringify(obj));
                return {o, up:true, alive:true, ws:{readyState:1}, connect() {},
                        send(s) {
                            if (!s.startsWith("ft8 wf ") && !["screen 0", "panel 1", "conditions get"].includes(s))
                                commands.push(s);
                            return true;
                        }};
            }
        };
    }""", (root / "static/img/world.svg").read_text())
    page.add_script_tag(content=html.split("<script>")[-1].split("</script>")[0])
    page.evaluate("""() => {
        link.onOpen();
        link.onText("role operate 1 web");
        link.onText("ctl browser web 1");
        window.dial = freq => receive('state', {freq, app:'FT8', mode:3, pwr:5, atu:0, tx:0, tune:0});
        dial(14074000);
        window.ft = {open:1, proto:1, slot:15000, txf:1500, in:-1, logged_s:-1,
                     tx:0, sending:0, cq:0, cqrun:0, auto:0, nocall:0, next:""};
        receive('ft8', ft);
        link.onText("m -89");
        setInterval(() => link.onText("m -89"), 200);
        window.row = (id, odd, t, g) => receive('ft8r', {id, t:3, x:t+' CQ G4ABC '+g, odd,
                                                        c:'G4ABC', g, f:1140, snr:-7});
        row(1, 0, '12:00:00', 'IO91');
        row(2, 0, '12:00:00', 'IO91');
        row(3, 1, '12:00:15', '');
    }""")
    loc = page.locator
    page.wait_for_timeout(400)
    check(loc("#dec .parity").all_text_contents() == ["B", "A", "A"], "A/B on newest-first decodes")
    check(loc("#slots .active").count() == 1, "one active slot")
    check(loc("#land").get_attribute("d"), "map land loaded")
    check(loc("#z-in").count(), "map zoom controls")
    check(loc("#band-up").count(), "band controls")
    dot = loc("#dots circle").first
    dot.tap()
    check(page.evaluate("commands.length") == 0, "tap alone sends no command")
    check(loc("#answer").is_visible(), "visible send confirmation")
    if loc("#answer").is_visible():
        loc("#dismiss").tap()
        check(page.evaluate("commands.length") == 0, "cancel")
        dot.tap()
        loc("#answer").tap()
        page.evaluate("receive('ft8', {...ft, tx:1, next:'G4ABC ON6URE JO21'}); receive('ft8', ft)")
        loc("#dec button.message").first.tap()
        loc("#answer").tap()
        page.evaluate("receive('ft8', {...ft, tx:1, next:'G4ABC ON6URE JO21'}); receive('ft8', ft)")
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
    if loc("#band-up").count():
        dot.tap()
        page.evaluate("row(5, 1, '12:00:45', 'IO91')")
        page.wait_for_timeout(300)
        check(loc("#answer").is_disabled(), "station updated before confirmation")
        loc("#dismiss").tap()
        loc("#band-up").tap()
        check(loc("#band-dn").is_disabled(), "wait for dial confirmation")
        page.evaluate("dial(18100000)")
        loc("#band-dn").tap()
        page.evaluate("dial(14074000)")
        check(page.evaluate("commands.splice(0)") == ["ft8 bandup", "ft8 banddown"], "preset commands")
        page.evaluate("receive('ft8', {...ft, sending:1})")
        check(loc("#band-up").is_disabled(), "no retune while sending")
        page.evaluate("receive('ft8', ft); row(6, 0, '12:01:00', 'IO91')")
        dot.tap()
        page.evaluate("dial(7074000)")
        check(not loc("#answer").is_visible() and not dot.count(), "no stale station after retune")
    page.evaluate("dial(14074000); receive('ft8', {...ft, gatherer:1, gathering:0}); commands.splice(0)")
    check(loc("#b-cqrun").is_hidden(), "Gatherer has its own run")
    check(loc("#b-auto").text_content() == "Gatherer" and loc("#b-cq").text_content() == "Start run",
          "Gatherer selected: the buttons say so")
    loc("#b-cq").tap()
    page.evaluate("receive('ft8', {...ft, tx:1, cq:1, gatherer:1, gathering:1, next:'CQ ON6URE JO21'})")
    check(loc("#b-cq").text_content() == "End run", "a run can be ended")
    loc("#b-auto").tap()
    page.evaluate("receive('ft8', ft)")
    check(loc("#b-auto").text_content() == "Auto" and loc("#b-cq").text_content() == "Call CQ", "ordinary buttons again")
    loc("#b-auto").tap()
    page.evaluate("receive('ft8', {...ft, auto:1}); receive('ft8', ft)")
    check(page.evaluate("commands.splice(0)") == ["ft8 cq", "ft8 gatherer 0", "ft8 auto"], "Gatherer commands")
    loc("#b-cq").tap()
    page.evaluate("receive('ft8', {...ft, cq:1, tx:1, rep:1, next:'CQ ON6URE JO21'})")
    check(loc("#b-cqrun").is_disabled(), "cannot turn one CQ into a run")
    check(page.evaluate("commands.splice(0)") == ["ft8 cq"], "one CQ command")
    page.evaluate("receive('ft8', ft)")
    loc("#b-cqrun").tap()
    check(loc("#b-stop").is_enabled(), "Stop available before the first readback")
    loc("#b-stop").tap()
    check(page.evaluate("commands.splice(0)") == ["ft8 cqrun", "ft8 stop"], "immediate Stop")
    page.evaluate("receive('ft8', ft); link.onText('m -89')")
    for mode in ({"proto": 2}, {"hound": 1}):
        page.evaluate("mode => receive('ft8', {...ft, ...mode})", mode)
        check(loc("#b-cqrun").is_hidden(), f"no repeat in {mode}")
    page.evaluate("receive('ft8', {...ft, nocall:1})")
    check(loc("#b-cqrun").is_disabled(), "repeat requires callsign")
    page.evaluate("receive('ft8', ft); link.onText('role operate 0 web')")
    check(loc("#b-cqrun").is_disabled(), "repeat requires TX permission")
    page.evaluate("link.onText('role operate 1 web')")
    page.evaluate("dial(7074000)")
    page.set_viewport_size({"width": 390, "height": 844})
    loc("#b-cqrun").tap()
    page.evaluate("receive('ft8', {...ft, cq:1, cqrun:1, tx:1, rep:-1, next:'CQ ON6URE JO21'})")
    check(loc("#b-cqrun").text_content() == "Stop CQ" and loc("#b-cq").is_disabled(), "repeat confirmed")
    page.evaluate("receive('ft8', {...ft, cq:1, cqrun:1, tx:1, sending:1, rep:3, next:'W1AW ON6URE -07'})")
    loc("#b-cqrun").tap()
    check(page.evaluate("commands.splice(0)") == ["ft8 cqrun", "ft8 stop"], "Stop CQ works during a contact")
    page.evaluate("receive('ft8', ft); link.onText('m -89')")
    check(loc("#b-cqrun").text_content() == "Repeat CQ" and loc("#b-stop").is_disabled(), "stop confirmed")
    loc("#display-btn").tap()
    loc('#view-choices [data-chart="m-map"]').tap()
    page.evaluate("row(7, 1, '12:01:15', 'IO91')")
    dot.tap()
    check(loc("#answer").is_visible() and not page.evaluate("commands.length"), "phone map confirmation")
    loc("#dismiss").tap()
    loc("#bands").tap()
    loc("#presets button").last.tap()
    page.evaluate("dial(10136000); link.onText('ctl none 0')")
    page.wait_for_timeout(800)
    check(page.evaluate("commands.splice(0)") == ["ft8 bandup"], "control loss cancels remaining steps")
    browser.close()

assert not errors, errors
print("FT8 browser checks passed")
