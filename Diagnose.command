#!/bin/bash
set -eu
cd "$(dirname "$0")"
exec "$HOME/.platformio/penv/bin/python" -u - <<'PY'
import time, serial, pathlib
from serial.tools.list_ports import comports
out = pathlib.Path('.private/boot.log')
out.parent.mkdir(mode=0o700, exist_ok=True)
print("Tap the small RESET button once now with the dial released. This records 25 seconds of boot output.")
end = time.monotonic()+25
with out.open('w',buffering=1) as f:
    def log(s):
        print(s)
        print(s,file=f)
    while time.monotonic() < end:
        ports = [p.device for p in comports() if (p.vid,p.pid)==(0x303A,0x1001)]
        if len(ports)!=1:
            time.sleep(.25)
            continue
        try:
            s=serial.Serial(baudrate=115200,timeout=.3,exclusive=True)
            s.dtr=s.rts=False
            s.port=ports[0]
            with s:
                log("Listening on "+s.port)
                probe=0
                while time.monotonic()<end:
                    line=s.readline(512)
                    if line:
                        log(line.decode('utf8','replace').strip())
                    if time.monotonic()>probe:
                        s.write(b"\nVIEWER?\n")
                        probe=time.monotonic()+2
        except OSError as exc:
            log(str(exc))
            time.sleep(.3)
print("Saved .private/boot.log")
PY
