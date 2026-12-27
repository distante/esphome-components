"""Renders Jinja templates with Home Assistant's own template engine.

Reads one JSON request per line on stdin: {"states": {entity_id: {"state", "attributes"}}, "template": str}.
Writes one JSON line per request: {"result": str} or {"error": str}.
"""

import asyncio
import json
import os
import sys

from homeassistant.core import HomeAssistant
from homeassistant.helpers.template import Template


def render(hass, request):
    for state in list(hass.states.async_all()):
        hass.states.async_remove(state.entity_id)
    for entity_id, state in request["states"].items():
        hass.states.async_set(entity_id, state["state"], state["attributes"])
    return Template(request["template"], hass).async_render(parse_result=False)


async def main():
    hass = HomeAssistant(os.getcwd())
    for line in sys.stdin:
        try:
            reply = {"result": render(hass, json.loads(line))}
        except Exception as error:  # the error goes back to the test, which reports it
            reply = {"error": f"{type(error).__name__}: {error}"}
        print(json.dumps(reply), flush=True)


asyncio.run(main())
# HomeAssistant() leaves executor threads behind that would keep the process alive
os._exit(0)
