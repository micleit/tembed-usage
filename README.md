# T-Embed Usage

Monitor your Codex and Antigravity subscription limits on a LilyGO T-Embed CC1101. Each gauge shows the remaining percentage reported by the provider and the time until reset.

![Sample frames from the firmware renderer](preview.png)

## Setup

The board needs a 2.4 GHz network and a reachable HTTPS helper. The Mac installer uses PlatformIO at `~/.platformio/penv` with esptool 5 and pyserial. The firmware targets a 16 MB T-Embed CC1101 with octal PSRAM.

A fresh clone excludes the pairing key. For an existing deployment, restore the 64-character lowercase hexadecimal key to `.private/viewer.key` and restrict it to your account with `chmod 600`. For a new deployment, follow [Server](#server) first.

## First use

1. Run `~/tembed-usage/Codex-login.command` on the Mac with Tailscale connected. Follow the sign-in instructions for your ChatGPT subscription. The login script defaults to `mic@new-optiplex`. Set `TEMBED_SSH_HOST` to override it. Sign in to `agy` on the server as the same system user. The helper checks both accounts every two minutes.
2. Connect only the T-Embed CC1101 to the Mac with a USB data cable. Run `~/tembed-usage/Install.command`. It uses the existing PlatformIO environment, checks for a 16 MB ESP32-S3, writes and verifies the application, then pairs the device. When the Study partition table matches, it leaves the bootloader and partition table in place.
3. Join **T-Embed Setup** on your phone or computer with the password on the screen. Stay connected even though this network has no internet. Open **http://192.168.4.1** and save your 2.4 GHz network or hotspot credentials. The board restarts and connects directly over HTTPS.

After setup, only the board needs Wi-Fi. No Mac, VPN or Tailscale client is needed near the display. Networks that require a browser sign-in are unsupported. For an iPhone hotspot enable Maximize Compatibility. The board remembers the most recently saved network.

## Controls

- Turn left for Codex or right for Antigravity. The filled label shows the current selection. The time beneath each percentage counts down to the five-hour reset. Antigravity shows Gemini first when available.
- Press the dial to open the selected provider. Turn to switch between the five-hour and weekly breakdown, a five-hour history chart and any additional Antigravity groups. Each bar is the last remaining percentage seen in a ten-minute interval. Missing intervals stay blank. The history lives in server memory and starts over when the service restarts.
- Codex page 3 shows the current credit balance, observed spending today, the average for complete days and seven daily bars with today on the right. The server records decreases between consecutive samples up to six minutes apart. Top-ups are ignored. Simultaneous top-ups and spending or gaps can hide usage. Days use Detroit time. The first day is partial and the average reads **Learning** until a full day is available. Credit history persists in `/var/lib/tembed-usage/credits.json` across restarts.
- Press the dial again or tap the side button to go home. Hold the side button for three seconds to configure another network. Press the dial to exit setup without changing it.
- The board checks for updates every 30 seconds. Readings older than five minutes show **Stale**. When a reset passes, the gauge waits for a fresh report. **Online** indicates a successful request to the helper. Each provider can be unavailable independently.

## Troubleshooting

**Blank display after a verified write** — Release the dial completely, then tap the small RESET button once. Leave the installer running while it reconnects. Holding the dial during RESET selects download mode, which leaves the display blank.

**Pair this viewer** — The firmware has started. Close other installers or serial monitors and run `~/tembed-usage/Pair.command` once. It pairs the installed app without writing firmware and records connection progress in `.private/pairing.log`. When **Wi-Fi setup** appears, follow step 3 above.

**No response after RESET** — Stop the installer with Ctrl+C. Run `~/tembed-usage/Diagnose.command`, release the dial, tap RESET and wait 25 seconds. A `TEMBED-USAGE/1` line in `.private/boot.log` confirms the viewer is answering. Use Pair.command after the diagnostic finishes. Only use `~/tembed-usage/Install.command --manual` if the firmware still needs flashing. For that mode, hold the dial, tap RESET and release the dial before launching the installer.

For **No data**, check the matching CLI on new-optiplex as mic. To use a browser login instead of device authentication, run `ssh -L 1455:localhost:1455 -t mic@new-optiplex 'codex login'` and open the login URL on your Mac. For **No Wi-Fi** or a persistent **Syncing time**, try a hotspot with internet and NTP access. **Check key** means the HTTPS request was denied. **Retrying** indicates a network, certificate, or response error.

## Server

The [NixOS module](https://github.com/micleit/nixos-dotfiles/tree/f256938b3500ce1107d0fadc65d41fad2f487b67/modules/systems/server/tembed-usage) is enabled in `hosts/new-optiplex/modules.nix`. The helper runs as mic, reads Codex's app-server rate limits and [Antigravity CLI usage](https://antigravity.google/docs/cli/commands/usage/), and listens on loopback port 8798. nginx exposes just the exact path `https://micleit.me/v1/tembed-usage` through the existing Cloudflare Tunnel. Authorized requests return quota windows, timestamps, group names and history. Requests cannot trigger CLI calls or update the server.

For a new deployment, install the Codex and Antigravity CLIs and sign in to each. Check that `python3 bridge.py --check` returns quota windows. Create a fresh key once using the following commands in the viewer checkout.

```sh
mkdir -p -m 700 .private
(umask 077 && set -C && openssl rand -hex 32 > .private/viewer.key)
```

Install a copy as `/var/secrets/tembed-usage.key` on the server with root ownership and mode 0600. The Nix module passes the key through systemd. For another host, adjust the service user, home directories, nginx virtual host, and the HTTPS endpoint in `src/main.cpp`. Check that `src/roots.h` includes the CA for your server before flashing.

The viewer key is in `.private/viewer.key` on this Mac, `/var/secrets/tembed-usage.key` on the server and the board's NVS after pairing. Keep these files private. The key grants read access to the viewer. It cannot sign in to either provider. If the board is lost, replace the two key files with the same new 64-character lowercase hexadecimal key and restart the service. Re-pair replacement hardware over USB. The key and Wi-Fi password are stored in ordinary ESP32 flash. A physical reset does not erase them.

Run these commands on new-optiplex to check the service.

```sh
systemctl status tembed-usage
sudo journalctl -u tembed-usage -n 20
codex login status
agy usage --json
```

## Development

The display driver, encoder and DejaVu font generator come from `~/tembed-study`. This project uses the installed pioarduino core with USB CDC and octal PSRAM. The original Study project remains independent. The bundled `bridge.py` matches the deployed helper. If you change it, copy it into `modules/systems/server/tembed-usage/` in the dotfiles repo before deploying.

```sh
cd ~/tembed-usage
~/.platformio/penv/bin/pio run
~/.platformio/penv/bin/python -m unittest discover -s tests
./tools/preview.sh
```

The preview tool uses clang++, Python 3 and ImageMagick. It renders synthetic examples through the same canvas and UI code as the board. The [DejaVu license](DEJAVU-LICENSE.txt) covers the font assets.
