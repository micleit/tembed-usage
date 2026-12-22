#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .pio
clang++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/preview.cpp -o .pio/preview
python3 - <<'PY' > .pio/demo
from bridge import Feed, Group, Window, time
feed = Feed()
now = int(time.time())
for i in range(30):
    feed.record(0, [Group("Codex",Window(95-2*i,now+8040),Window(83,now+246000))],now-(29-i)*600)
    feed.record(1, [Group("Gemini",Window(100-i,now+14280),Window(91,now+164000))],now-(29-i)*600)
print(feed.packet().decode(),end="")
PY
.pio/preview < .pio/demo > .pio/home.ppm
.pio/preview 0 0 < .pio/demo > .pio/limits.ppm
.pio/preview 1 1 < .pio/demo > .pio/history.ppm
.pio/preview 1 < .pio/demo > .pio/other.ppm
magick montage .pio/{home,other,limits,history}.ppm -tile 2x2 -geometry +5+5 -background '#384956' -filter point -resize 200% preview.png
