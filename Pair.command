#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
exec "$HOME/.platformio/penv/bin/python" -u tools/install.py --pair-only
