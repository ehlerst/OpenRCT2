# OpenRCT2 (-et) Headless Server on Linux

Run a dedicated OpenRCT2 multiplayer server on a headless Linux box (e.g. an
Ubuntu 24.04 "noble" droplet) as a `systemd` service that auto-starts on boot
and updates itself from [`ehlerst/OpenRCT2`](https://github.com/ehlerst/OpenRCT2)
releases.

This directory contains:

| File | Purpose |
| --- | --- |
| `openrct2-server.service` | `systemd` unit that runs the headless server. |
| `openrct2-server.env.example` | Template for `/etc/default/openrct2` configuration. |
| `update-openrct2-server.sh` | Downloads the latest release tarball, verifies it, installs to `/opt/openrct2`, and restarts the service. |
| `README.server.md` | These instructions. |

## 1. Install the server once

```sh
# Dedicated, non-root account + working directories
sudo useradd --system --home-dir /opt/openrct2/userdata --shell /usr/sbin/nologin openrct2
sudo mkdir -p /opt/openrct2/userdata /srv/openrct2
sudo chown -R openrct2:openrct2 /opt/openrct2 /srv/openrct2

# Download & verify the latest release into /opt/openrct2 (as root)
sudo bash distribution/linux/update-openrct2-server.sh
```

After this step `/opt/openrct2/openrct2` is the server binary and
`/opt/openrct2/data/` holds the base game data.

## 2. Configure

```sh
sudo cp distribution/linux/openrct2-server.env.example /etc/default/openrct2
sudo nano /etc/default/openrct2     # set OPENRCT2_PORT, OPENRCT2_PARK, ...
```

Key settings in `/etc/default/openrct2`:

- `OPENRCT2_PORT` — TCP port the server listens on (default `11753`).
- `OPENRCT2_PARK` — path/URL of the `.sv6`/`.sc6` park to host (default `/srv/openrct2/park.park`). Put your park file here and `chown openrct2:openrct2` it.
- `OPENRCT2_PASSWORD` — optional join password. Leave empty for an open server.
- `OTLP_ENDPOINT` — optional OTLP HTTP endpoint for metrics/logs (e.g. `http://localhost:4318`). Leave empty to disable.
- `OPENRCT2_USER_DATA_PATH` — optional; defaults to `/opt/openrct2/userdata`.

## 3. Enable and start

```sh
sudo cp distribution/linux/openrct2-server.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now openrct2-server
sudo systemctl status openrct2-server        # is it up?
sudo journalctl -u openrct2-server -f         # live log
```

Clients can then connect with:
`openrct2 join <your-server-ip> --port 11753` (plus `--password` if set).

## 4. Update

```sh
sudo bash distribution/linux/update-openrct2-server.sh
```

The script picks the newest `ehlerst/OpenRCT2` release, downloads the
`OpenRCT2-<tag>-Linux-noble-x86_64.tar.gz` asset, verifies its SHA-256 against
the release's `-sha256sums.txt`, extracts it over `/opt/openrct2` (your
`userdata/` — config, `users.json`, saves — is preserved), and restarts
`openrct2-server.service` if it is enabled.

To target a different distribution/architecture or skip the restart:

```sh
OPENRCT2_DISTRO=trixie OPENRCT2_ARCH=x86_64 sudo bash distribution/linux/update-openrct2-server.sh
OPENRCT2_SKIP_RESTART=1    sudo bash distribution/linux/update-openrct2-server.sh   # update without restarting
```

## Notes

- The `systemd` unit runs the server as the `openrct2` user and enables basic
  hardening. If you host the park or user data outside `/opt/openrct2` and
  `/srv/openrct2`, extend the unit's `ReadWritePaths=` accordingly.
- The unit always passes `--password` and `--otlp-endpoint`; the OpenRCT2 CLI
  treats an empty value as "unset", so leaving the variables empty disables them.
