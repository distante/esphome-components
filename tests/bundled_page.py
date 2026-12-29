"""Read what a page bundle baked in: tests/python and tests/config both use it."""

import json
import re


def bundled_const(page: str, name: str):
    """The JSON value of the bundled page's one `const <name> = ...;` line."""
    found = re.findall(rf"^const {name} = (.*);$", page, re.M)
    assert len(found) == 1, f"one const {name} expected, found {len(found)}"
    return json.loads(found[0])
