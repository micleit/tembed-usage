"""Flash the T-Embed, then provision a viewer-only credential over USB."""
import argparse
from pathlib import Path
import re
import sys
import time

import esptool
import serial
from serial.tools.list_ports import comports

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / ".pio/build/tembed"


def board_port():
    devices = [p.device for p in comports() if (p.vid, p.pid) == (0x303A, 0x1001)]
    if len(devices) != 1:
        raise RuntimeError("Connect only the T-Embed over a USB data cable, then try again.")
    return devices[0]


def flash(port, manual):
    app = BUILD / "firmware.bin"
    table = BUILD / "partitions.bin"
    if not app.exists() or not table.exists():
        raise RuntimeError("Build the firmware with pio run first.")
    mode = "no-reset" if manual else "default-reset"
    with esptool.detect_chip(port=port, baud=115200, connect_mode=mode) as esp:
        if esp.CHIP_NAME != "ESP32-S3":
            raise RuntimeError("This device is not an ESP32-S3.")
        esptool.attach_flash(esp)
        if esptool.detect_flash_size(esp) != "16MB":
            raise RuntimeError("Expected a 16 MB T-Embed CC1101.")
        # Match the study project's conservative ROM-loader writes and preserve NVS.
        parts = [(0x10000, str(app))]
        current = esptool.read_flash(esp, 0x8000, table.stat().st_size, no_progress=True)
        if current != table.read_bytes():
            print("Different partition layout detected. Installing a new bootloader and partition")
            print("table could make previous data inaccessible. Check the connected board.")
            if input("Type T-Embed to continue or press Return to cancel: ") != "T-Embed":
                esptool.reset_chip(esp)
                raise RuntimeError("Cancelled before writing.")
            ota = Path.home()/".platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
            parts = [(0, str(BUILD/"bootloader.bin")), (0x8000, str(table)), (0xe000, str(ota))] + parts
        esptool.write_flash(esp, parts, no_compress=True, flash_size="16MB")
        esptool.verify_flash(esp, parts, flash_size="16MB")
        esptool.reset_chip(esp)
    print("Firmware verified. Release the dial. If the display stays black, tap RESET once.")
    time.sleep(1)


def pair(key, *, timeout=50, report=print):
    start = time.monotonic()
    deadline = start + timeout
    hint = False
    found = False
    previous = None
    while time.monotonic() < deadline:
        try:
            usb = serial.Serial(baudrate=115200, timeout=.35, write_timeout=1, exclusive=True)
            usb.dtr = usb.rts = False
            usb.port = board_port()
            with usb:
                report(f"Listening on {usb.port}. Leave the dial released.")
                next_probe = next_key = 0
                while time.monotonic() < deadline:
                    now = time.monotonic()
                    if now - start >= 4 and not hint:
                        report("Tap the small RESET button once now, without holding the dial.")
                        hint = True
                    if now >= next_probe:
                        usb.write(b"\nVIEWER?\n")
                        next_probe = now + 1
                    reply = usb.readline(256).strip()
                    if reply == b"PAIRED" and found:
                        return
                    if reply == b"TEMBED-USAGE/1" and now >= next_key:
                        if not found:
                            report("Viewer is running. Saving the device key...")
                        found = True
                        # Keep each write below the USB Serial/JTAG packet limit.
                        usb.write(b"KEY " + key[:32])
                        time.sleep(.04)
                        usb.write(key[32:] + b"\n")
                        next_key = now + 2
                    elif b"DOWNLOAD" in reply or b"waiting for download" in reply:
                        report("Board is in download mode. Release the dial and tap RESET.")
                        hint = True
                    elif reply.startswith((b"ESP-ROM:", b"rst:", b"entry ")):
                        report(reply.decode("ascii", "replace"))
                    elif b"nvs_set_str fail" in reply or b"nvs_commit fail" in reply:
                        raise ValueError("The viewer could not save the key to flash.")
        except (OSError, RuntimeError, serial.SerialException) as error:
            if str(error) != previous:
                report(f"USB unavailable ({error}). Checking for reconnection...")
                previous = str(error)
            if not hint and time.monotonic() - start >= 4:
                report("Tap RESET with the dial released and check the USB data cable.")
                hint = True
            time.sleep(.4)
    if found:
        raise RuntimeError("Viewer responded but did not confirm the key. Check the display and pairing.log.")
    raise RuntimeError("No viewer response. Release the dial, tap RESET and run ./Pair.command.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manual", action="store_true", help="Board already in download mode")
    parser.add_argument("--pair-only", action="store_true")
    args = parser.parse_args()
    key = (ROOT/".private/viewer.key").read_bytes().strip()
    if not re.fullmatch(b"[0-9a-f]{64}", key):
        raise RuntimeError("Invalid local viewer key.")
    if not args.pair_only:
        print("Installing the usage viewer on the connected T-Embed CC1101.")
        flash(board_port(), args.manual)
    with (ROOT/".private/pairing.log").open("w", buffering=1) as logfile:
        def report(message):
            print(message)
            print(message, file=logfile)
        report("Connecting to the installed viewer over USB...")
        pair(key, report=report)
        report("Pairing confirmed.")
    print("Paired. Join T-Embed Setup using the password on the display.")
    print("Open http://192.168.4.1 to save a 2.4 GHz network or hotspot.")
    print("Hold the side button for 3 seconds to change networks.")


if __name__ == "__main__":
    try:
        main()
    except (esptool.FatalError, RuntimeError, ValueError, OSError) as error:
        print(error, file=sys.stderr)
        if isinstance(error, esptool.FatalError):
            print("For download mode hold the dial, tap RESET, then release the dial.")
            print("Then run ~/tembed-usage/Install.command --manual")
        sys.exit(1)
