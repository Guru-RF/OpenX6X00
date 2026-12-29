# SPDX-License-Identifier: LGPL-2.1-or-later
"""Check both APP entry points through the main screen's window table, without LVGL."""
from pathlib import Path
import re

src = Path(__file__).resolve().parents[2] / "src"
modes = (src / "dialog_modes.c").read_text().split("modes[] = {")[1].split("};")[0]
grid = (src / "apps_menu.c").read_text().split("apps[] = {")[1].split("};")[0]
bar = (src / "button_bar.cpp").read_text()
screen = (src / "screen_main.c").read_text()
windows = dict(re.findall(r"{(ACTION_APP_\w+),\s*&(dialog_\w+)}", screen))
assert '"DV"' not in modes and "ACTION_APP_FREEDV" in modes
for app, label in (("DV", "D-Star/Fusion"), ("ALLSTAR", "AllStarLink"), ("ECHOLINK", "EchoLink"),
                   ("SVX", "SVXConnect"), ("DMR", "DMR"), ("ZELLO", "Zello")):
    action = "ACTION_APP_" + app
    assert action not in modes and f'"{label}"' not in modes, label
    assert re.search(r'{"' + re.escape(label) + r'",[^}]*OPEN_APP,\s*' + action + r',\s*APPID_' + app + r'}', grid), label
    button = re.search(r'(btn_\w+) = app_btn\("[^"]+", ' + action + r'\)', bar)
    assert button and f"{{&{button[1]}, APPID_{app}}}" in bar, label
    assert windows[action] == "dialog_" + app.lower(), label
    if app in ("DV", "ALLSTAR", "ECHOLINK"):
        assert re.search(r"case " + action + r":[^;]*radio_set_digi_cap\(true\)", screen), label
print("PASS: network voice absent from Modes, APP tiles and buttons dispatch to separate windows")
