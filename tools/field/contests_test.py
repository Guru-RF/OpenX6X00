"""Feed the Field Ops helper a synthetic saved calendar and read its cache with the GUI's reader."""
import io
from pathlib import Path
import subprocess
import tempfile
from unittest.mock import patch

from x6100_field_test import load

here = Path(__file__).resolve().parent
ics = (here / "contests.ics").read_bytes().replace(b"\n", b"\r\n")
field = load()
with tempfile.TemporaryDirectory() as directory, patch.object(field.time, "time", return_value=1798707600):
    field.FIELD_DIR = directory
    cache = Path(directory) / "contests.tsv"
    with patch.object(field, "open_url", return_value=io.BytesIO(ics)) as fetch:
        assert field.cmd_contests(None) == "ok 4"
        fetch.assert_called_once_with(field.CONTEST_ICS, headers={"Accept": "text/calendar"})
    saved = cache.read_bytes()
    for bad in (b"not a calendar", ics.split(b"END:VCALENDAR")[0], b"BEGIN:VCALENDAR\nEND:VCALENDAR\n"):
        with patch.object(field, "open_url", return_value=io.BytesIO(bad)):
            try:
                field.cmd_contests(None)
            except field.Fail:
                pass
            else:
                raise AssertionError("accepted bad calendar")
        assert cache.read_bytes() == saved
    with patch.object(field, "open_url", side_effect=OSError("offline")):
        try:
            field.cmd_contests(None)
        except OSError:
            pass
        else:
            raise AssertionError("reported success while offline")
    assert cache.read_bytes() == saved
    subprocess.run([here / "contests_test", cache], check=True)
