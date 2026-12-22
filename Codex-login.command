#!/bin/bash
set -euo pipefail
echo "Signing in to Codex as mic on new-optiplex over Tailscale."
exec /usr/bin/ssh -t "${TEMBED_SSH_HOST:-mic@new-optiplex}" 'codex login status || codex login --device-auth'
