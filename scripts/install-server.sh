#!/usr/bin/env bash
# Sets up a headless ADS-B receiver on Raspberry Pi OS Lite: builds readsb and
# serves /data/aircraft.json over HTTP for adsb-radar clients.
# Run as a normal user with sudo rights:  ./scripts/install-server.sh
set -euo pipefail

READSB_VERSION="v3.16.15"
READSB_SHA256="7a8c3886c6c548578e9a65f7b45a993bcd49aa52f70d5bffe1e76b4cbca9998f"
PORT="${PORT:-8080}"
SERVICE_USER="${SUDO_USER:-$USER}"

if [ "$(id -u)" -eq 0 ] && [ -z "${SUDO_USER:-}" ]; then
    echo "Run as a normal user (the script calls sudo itself), not as root." >&2
    exit 1
fi

echo "==> Installing build dependencies"
sudo apt-get update
sudo apt-get install -y build-essential pkg-config curl python3 librtlsdr-dev rtl-sdr \
    libusb-1.0-0-dev zlib1g-dev libzstd-dev

echo "==> Building readsb ${READSB_VERSION}"
workdir="$(mktemp -d)"
trap 'rm -rf "$workdir"' EXIT
curl -fL "https://github.com/wiedehopf/readsb/archive/refs/tags/${READSB_VERSION}.tar.gz" \
    -o "$workdir/readsb.tar.gz"
echo "${READSB_SHA256}  $workdir/readsb.tar.gz" | sha256sum -c -
tar -xzf "$workdir/readsb.tar.gz" -C "$workdir"
GIT_CEILING_DIRECTORIES=/ make -C "$workdir"/readsb-* -j"$(nproc)" \
    DISABLE_INTERACTIVE=yes AIRCRAFT_HASH_BITS=11 RTLSDR=yes "OPTIMIZE=-O3 -march=native -Wno-error" \
    2> >(grep -v -E 'not a git repository|GIT_DISCOVERY_ACROSS_FILESYSTEM' >&2)
sudo install -m 0755 "$workdir"/readsb-*/readsb /usr/local/bin/readsb

echo "==> Applying RTL-SDR udev rules"
sudo udevadm control --reload-rules
sudo udevadm trigger

echo "==> Writing systemd units (user: ${SERVICE_USER}, port: ${PORT})"
sudo tee /etc/systemd/system/readsb.service >/dev/null <<EOF
[Unit]
Description=readsb ADS-B decoder
After=network.target

[Service]
User=${SERVICE_USER}
RuntimeDirectory=adsb
ExecStartPre=/bin/mkdir -p /run/adsb/web/data
ExecStart=/usr/local/bin/readsb --no-interactive --metric --write-json=/run/adsb/web/data --write-json-every=1 --device-type rtlsdr --ppm=0
Restart=on-failure
RestartSec=5

[Install]
WantedBy=multi-user.target
EOF

sudo tee /etc/systemd/system/adsb-web.service >/dev/null <<EOF
[Unit]
Description=Serve aircraft.json over HTTP
After=readsb.service
Requires=readsb.service

[Service]
User=${SERVICE_USER}
ExecStart=/usr/bin/python3 -m http.server ${PORT} --directory /run/adsb/web
Restart=on-failure

[Install]
WantedBy=multi-user.target
EOF

sudo systemctl daemon-reload
sudo systemctl enable --now readsb.service adsb-web.service

echo "==> Waiting for aircraft.json"
for _ in $(seq 1 20); do
    if curl -fs "http://localhost:${PORT}/data/aircraft.json" >/dev/null; then
        ip="$(hostname -I | awk '{print $1}')"
        echo "OK. Point adsb-radar at host = ${ip}, port = ${PORT}"
        exit 0
    fi
    sleep 1
done

echo "aircraft.json is not being served yet. Check:" >&2
echo "  journalctl -u readsb -u adsb-web --no-pager -n 50" >&2
exit 1
