"""Bundles the control page from a web dir (argv[1]) into argv[2]/page.html with the mock manifest; writes
protocol.json and manifest.json beside it, and prints the gzipped sizes."""
import gzip
import json
import sys
from pathlib import Path

ROOT = Path("/Users/saninn/dev/saninn/esphome-components/.claude/worktrees/176-control-page")
sys.path.insert(0, str(ROOT / "components/sec_touch_web"))
import control_page  # noqa: E402

web_dir, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)


def entry(n):
    return {
        "switch_time": n,
        "enabled": f"switch/Küche switch time {n} enabled",
        "time": f"time/Küche switch time {n} time",
        "level": f"select/Küche switch time {n} level",
    }


MANIFEST = {
    "pairs": [
        {
            "fan_number": 1,
            "name": "Küche",
            "fan": "fan/Küche",
            "mode_text": "text_sensor/Küche mode",
            "running_level": "text_sensor/Küche running level",
            "write_failed": "event/Küche write failed",
            "switch_time_in_effect": "text_sensor/Küche switch time in effect",
            "switch_times": [entry(1), entry(2), entry(3)],
        },
        {
            "fan_number": 2,
            "name": "Bad",
            "fan": "fan/Bad",
            "mode_text": "text_sensor/Bad mode",
            "write_failed": "event/Bad write failed",
        },
    ],
    "panel": {
        "global_settings_update_interval": 30000,
        "link_problem": "binary_sensor/Link problem",
        "summer_ventilation": "switch/Summer ventilation",
        "sync_clock": "button/Sync clock",
        "clock_drift": "sensor/Clock drift",
    },
}

virtual = control_page._virtual_modules(MANIFEST, "en")
page = control_page._page_bundle.bundle_page(web_dir, control_page.PAGE_FILE, virtual)
(out / "page.html").write_text(page, encoding="utf-8")
(out / "protocol.json").write_text(json.dumps(control_page.parse_protocol(), ensure_ascii=False), encoding="utf-8")
(out / "manifest.json").write_text(json.dumps(MANIFEST, ensure_ascii=False), encoding="utf-8")
print("control page gzip bytes:", len(gzip.compress(page.encode("utf-8"), mtime=0)))
