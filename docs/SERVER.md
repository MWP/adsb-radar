# Headless ADS-B server for adsb-radar

Run the antenna and decoder on one Raspberry Pi, placed wherever reception is best, and let one or more adsb-radar displays elsewhere in the house pull the data over your network.

```
[antenna + RTL-SDR] -> [server Pi: readsb + HTTP :8080] --LAN--> [display Pi: adsb-radar]
```

The server needs no display and no SDL. Any Pi that runs Raspberry Pi OS Lite will do (Pi Zero 2 W, 3, 4, 5, CM4/CM5).

> The script and unit files below have not been tested on every Pi model. Check the verification step before trusting the setup.

## 1. Flash the server

1. Open Raspberry Pi Imager and pick **Raspberry Pi OS Lite (64-bit)**.
2. In customisation set:
   - **Hostname:** `adsb-server` (use something different from the display Pi)
   - **User:** `adsb`, with your own password
   - **Wi-Fi or Ethernet:** Ethernet is better if the antenna spot has a socket
   - **SSH:** enabled
3. Write the card, boot the Pi with the RTL-SDR and antenna connected, and wait a few minutes.
4. Give it a fixed address: add a DHCP reservation for it in your router. The display Pi will be configured with this IP.

## 2. Install

```bash
ssh adsb@adsb-server.local
sudo apt-get update && sudo apt-get install -y git
git clone <repo-url> adsb-radar
cd adsb-radar
./scripts/install-server.sh
```

`<repo-url>` is the URL of the repository that contains `scripts/install-server.sh`.

The script:
- installs build dependencies and the RTL-SDR tools
- builds readsb v3.16.15 (the same pinned, checksum-verified version the main build uses)
- installs two systemd services: `readsb` (decoder, writes JSON) and `adsb-web` (serves it on port 8080)
- starts both and waits until `/data/aircraft.json` responds

To use another port: `PORT=8081 ./scripts/install-server.sh`

## 3. Verify

On the server:

```bash
curl -s http://localhost:8080/data/aircraft.json | head -c 300
systemctl status readsb adsb-web
```

You should see JSON starting with `{ "now" : ...`. `"aircraft"` stays empty until a plane is in range. If it stays empty for a long time, the cause is the antenna or its placement, not the software.

From any other machine on your network (replace the IP):

```bash
curl -s http://192.168.1.50:8080/data/aircraft.json | head -c 300
```

If the server answers locally but not from another machine, check your router for client or AP isolation, which is common on guest Wi-Fi.

## 4. Point the display at the server

On the display Pi, in `adsb-radar.ini`:

```ini
[network]
host             = 192.168.1.50
port             = 8080
poll_interval_ms = 500
# local_json = /tmp/aircraft.json
```

`local_json` must be commented out. While it is set, the radar reads the local file and ignores `host` and `port`.

The display Pi no longer needs `readsb`, the RTL-SDR or the antenna. If you followed the original build guide, run:

```bash
sudo systemctl disable --now readsb.service
```

and remove the `Wants=readsb.service` line from `/etc/systemd/system/adsb-radar.service`, then `sudo systemctl daemon-reload`.

## Troubleshooting

| Symptom | Check |
|---|---|
| `readsb` service keeps restarting | `journalctl -u readsb -n 50`. Look for "no supported devices" (dongle or USB power) or "usb_claim_interface" (another program holds the dongle). |
| Dongle not found after install | Unplug and replug it, or reboot once so the udev rules apply. |
| Server works, display shows nothing | `local_json` still set, wrong `host`, or the IP changed. |
| Display freezes in a very busy area | The client reads at most 256 KB per response. A larger `aircraft.json` is truncated and fails to parse. |
| Planes show only hex codes | Unrelated to the server; the display uses `assets/aircraft.db` for types and registrations. |

## Security

The web service has no authentication and serves its directory over plain HTTP. Keep it on your home network and do not forward port 8080 on your router. For anything exposed beyond a home LAN, put nginx or lighttpd with proper access control in front instead of `python3 -m http.server`.

## Updating and removing

Update readsb: change `READSB_VERSION` and `READSB_SHA256` in `scripts/install-server.sh` and rerun it. The script is safe to run again.

Remove:

```bash
sudo systemctl disable --now adsb-web.service readsb.service
sudo rm /etc/systemd/system/readsb.service /etc/systemd/system/adsb-web.service /usr/local/bin/readsb
sudo systemctl daemon-reload
```
