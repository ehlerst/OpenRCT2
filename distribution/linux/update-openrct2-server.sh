#!/usr/bin/env bash
#
# update-openrct2-server.sh
#
# Update the OpenRCT2 (-et) dedicated headless server installed at /opt/openrct2
# from the newest ehlerst/OpenRCT2 GitHub Release, then restart the
# openrct2-server systemd service if it is enabled.
#
# Steps:
#   1. Ask the GitHub API for the latest non-prerelease release of the repo.
#   2. Download the portable Linux tarball (default: noble x86_64).
#   3. Verify its SHA-256 against the release's OpenRCT2-<tag>-sha256sums.txt.
#   4. Extract it over /opt/openrct2 (the runtime 'userdata/' dir is preserved).
#   5. Restart openrct2-server.service if it is enabled.
#
# Run as root (it writes to /opt and restarts a system service):
#   sudo bash distribution/linux/update-openrct2-server.sh
#
# Everything can be overridden with environment variables, e.g.:
#   OPENRCT2_DISTRO=trixie sudo bash distribution/linux/update-openrct2-server.sh

set -euo pipefail

# --- Configuration (override via environment) --------------------------------
REPO="${OPENRCT2_REPO:-ehlerst/OpenRCT2}"
DISTRO="${OPENRCT2_DISTRO:-noble}"
ARCH="${OPENRCT2_ARCH:-x86_64}"
INSTALL_DIR="${OPENRCT2_INSTALL_DIR:-/opt/openrct2}"
SERVICE="${OPENRCT2_SERVICE:-openrct2-server.service}"
SKIP_RESTART="${OPENRCT2_SKIP_RESTART:-0}"
GITHUB_API="https://api.github.com"

log() { printf '[update-openrct2-server] %s\n' "$*"; }
die() { printf '[update-openrct2-server] ERROR: %s\n' "$*" >&2; exit 1; }

require() {
    command -v "$1" >/dev/null 2>&1 || die "required command '$1' not found in PATH"
}

# --- Sanity checks ------------------------------------------------------------
[ "$(id -u)" -eq 0 ] || die "this script must be run as root (it writes to $INSTALL_DIR and restarts $SERVICE)"

require curl
require tar
require sha256sum
require sed
require grep
require awk

workdir="$(mktemp -d)"
trap 'rm -rf "$workdir"' EXIT

# --- 1. Resolve the latest release tag ----------------------------------------
log "Querying latest release of $REPO ..."
latest_json="$(curl -fsSL "${GITHUB_API}/repos/${REPO}/releases/latest")" \
    || die "failed to query $GITHUB_API/repos/${REPO}/releases/latest"

# tag_name is the first match; e.g. "v0.5.8-et.5"
TAG="$(printf '%s' "$latest_json" | sed -n 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1)"
[ -n "$TAG" ] || die "could not determine latest release tag from the GitHub API"
log "Latest release: $TAG"

# --- 2. Download the portable Linux tarball -----------------------------------
ASSET="OpenRCT2-${TAG}-Linux-${DISTRO}-${ARCH}.tar.gz"
ASSET_URL="https://github.com/${REPO}/releases/download/${TAG}/${ASSET}"
log "Downloading ${ASSET_URL} ..."
curl -fL --retry 3 -o "${workdir}/${ASSET}" "${ASSET_URL}" \
    || die "failed to download ${ASSET_URL}"

# --- 3. Verify the SHA-256 checksum -------------------------------------------
# The sums file is named OpenRCT2-<tag>-sha256sums.txt (no distro/arch suffix)
# and lists checksums for every asset in the release.
SUMS_FILE="OpenRCT2-${TAG}-sha256sums.txt"
SUMS_URL="https://github.com/${REPO}/releases/download/${TAG}/${SUMS_FILE}"
log "Verifying checksum of ${ASSET} ..."
if curl -fsSL -o "${workdir}/${SUMS_FILE}" "${SUMS_URL}"; then
    expected="$(grep -F "${ASSET}" "${workdir}/${SUMS_FILE}" | awk '{print $1}' | head -n 1)"
    [ -n "$expected" ] || die "no checksum entry for ${ASSET} in ${SUMS_FILE}"
    actual="$(sha256sum "${workdir}/${ASSET}" | awk '{print $1}')"
    [ "${expected}" = "${actual}" ] || die "SHA-256 mismatch for ${ASSET} (expected ${expected}, got ${actual})"
    log "Checksum OK (${actual})"
else
    log "WARNING: could not download ${SUMS_URL}; skipping checksum verification"
fi

# --- 4. Extract over the install dir (preserves runtime userdata/) ------------
log "Installing into ${INSTALL_DIR} ..."
mkdir -p "${INSTALL_DIR}"
# The tarball contains a single top-level 'OpenRCT2/' directory holding
# openrct2 + data/ + doc/. --strip-components=1 drops that wrapper so the
# binary lands at ${INSTALL_DIR}/openrct2. It does NOT contain userdata/, so
# any existing config.ini / users.json / saves are preserved.
tar -xzf "${workdir}/${ASSET}" -C "${INSTALL_DIR}" --strip-components=1 \
    || die "failed to extract ${ASSET}"
log "Installed ${INSTALL_DIR}/openrct2"

# --- 5. Restart the service if it is enabled ----------------------------------
if [ "${SKIP_RESTART}" = "1" ]; then
    log "OPENRCT2_SKIP_RESTART=1 set; not restarting ${SERVICE}"
elif command -v systemctl >/dev/null 2>&1 && systemctl is-enabled "${SERVICE}" >/dev/null 2>&1; then
    log "${SERVICE} is enabled; restarting it ..."
    systemctl restart "${SERVICE}"
else
    log "${SERVICE} is not enabled (or systemd is unavailable); skipping restart"
fi

log "Done."
