"""Setup every Python test folder shares."""

from pathlib import Path

REPO = Path(__file__).resolve().parents[1]

try:
    from esphome import loader
except ImportError:
    # The CI job that lists the compile tests collects them with pytest alone, without ESPHome.
    loader = None

if loader is not None:
    # Makes esphome.components.sec_touch resolve to this repo, like external_components does.
    loader.install_meta_finder(REPO / "components")
