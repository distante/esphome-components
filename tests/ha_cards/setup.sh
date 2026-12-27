#!/usr/bin/env bash
# One-time setup for the HA card tests: Node packages, headless Chromium, Home Assistant's Jinja, the card bundles.
# Everything lands in gitignored folders next to this script. Pass --with-deps on a fresh Linux to also
# install Chromium's system libraries (needs sudo).
set -euo pipefail
cd "$(dirname "$0")"

npm ci --no-audit --no-fund
PLAYWRIGHT_BROWSERS_PATH="$PWD/.browsers" npx playwright-core install --only-shell "$@" chromium

# Home Assistant needs Python 3.13: python3.13 when there is one, else uv fetches it
if command -v python3.13 >/dev/null; then
  python3.13 -m venv .venv
  .venv/bin/pip install --quiet -r requirements.txt
else
  uv venv --quiet --python 3.13 .venv
  uv pip install --quiet --python .venv/bin/python -r requirements.txt
fi

node fetch_cards.mjs
