#!/usr/bin/env bash
# Install and enable the KMS/DRM display service for the current checkout.
# Run as the logged-in user (with sudo rights), after ./build.sh.
set -euo pipefail

APP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SERVICE_USER="${SUDO_USER:-${USER:-}}"
UNIT_FILE="/etc/systemd/system/adsb-radar.service"
SUDO=""

if [ "$(id -u)" -ne 0 ]; then
    SUDO="sudo"
fi

if [ -z "$SERVICE_USER" ] || [ "$SERVICE_USER" = root ] || ! getent passwd "$SERVICE_USER" >/dev/null; then
    echo "Run this script as your normal login user with sudo rights, not as root." >&2
    exit 1
fi

if [ ! -x "$APP_DIR/build/adsb-radar" ]; then
    echo "Missing $APP_DIR/build/adsb-radar. Run ./build.sh first." >&2
    exit 1
fi

if ! command -v systemctl >/dev/null; then
    echo "systemd is required for the display service." >&2
    exit 1
fi

echo "==> Granting $SERVICE_USER access to available devices"
for group in video render input plugdev; do
    if getent group "$group" >/dev/null; then
        $SUDO usermod -aG "$group" "$SERVICE_USER"
    fi
done

echo "==> Installing $UNIT_FILE"
$SUDO tee "$UNIT_FILE" >/dev/null <<EOF
[Unit]
Description=ADS-B radar display
Wants=network-online.target
After=network-online.target systemd-user-sessions.service getty@tty1.service
Conflicts=getty@tty1.service

[Service]
Type=simple
User=$SERVICE_USER
WorkingDirectory="$APP_DIR"
ExecStart="$APP_DIR/build/adsb-radar"
Restart=on-failure
RestartSec=3
TTYPath=/dev/tty1
StandardInput=tty
StandardOutput=journal
StandardError=journal
TTYReset=yes
TTYVHangup=yes
TTYVTDisallocate=yes

[Install]
WantedBy=multi-user.target
EOF

$SUDO systemctl daemon-reload
$SUDO systemctl enable --now adsb-radar.service

echo "Enabled adsb-radar.service for $SERVICE_USER. Check it with: sudo systemctl status adsb-radar"
