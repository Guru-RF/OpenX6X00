"""Compile the production APP menu with a headless LVGL regression fixture."""
from pathlib import Path
import sys

repo, out = map(Path, sys.argv[1:])
out.mkdir(parents=True, exist_ok=True)
(out/'test.c').write_text((repo/'src/apps_menu.c').read_text() + '\n' +
                         (repo/'tools/apps_menu/fixture.c').read_text())
