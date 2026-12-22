#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
export PATH="$HOME/.platformio/penv/bin:/opt/homebrew/bin:/usr/local/bin:$PATH"
firmware=.pio/build/tembed/firmware.bin
if [[ " $* " != *" --pair-only "* && " $* " != *" --help "* ]]; then
    for source in platformio.ini src/*.cpp src/*.h; do
        if [[ ! -f "$firmware" || "$source" -nt "$firmware" ]]; then
            pio run
            break
        fi
    done
fi
exec "$HOME/.platformio/penv/bin/python" -u tools/install.py "$@"
