#!/bin/sh
# Sets up the hosted web app on a fresh Ubuntu 24.04 server (a Hong Kong VPS, say): everything it needs,
# the code, the service and Caddy. See README.md next to this file first: the domain must already point here.
#
#   sudo sh setup.sh <domain> <login name> [branch]
#   sudo sh setup.sh pedal.example.com team
#
# Run it again to update: it pulls the code, rebuilds and restarts. It asks for the login's password the first
# time only (it keeps the Caddyfile once made).
set -eu

DOMAIN=${1:?usage: sudo sh setup.sh <domain> <login name> [branch]}
LOGIN=${2:?usage: sudo sh setup.sh <domain> <login name> [branch]}
BRANCH=${3:-main}
REPO_URL=${REPO_URL:-https://github.com/buccasam/GuitarPedalSTM32.git}
TOOLCHAIN_URL=https://developer.arm.com/-/media/Files/downloads/gnu/13.2.rel1/binrel/arm-gnu-toolchain-13.2.rel1-x86_64-arm-none-eabi.tar.xz
TOOLCHAIN_DIR=/opt/arm-gnu-toolchain-13.2.Rel1-x86_64-arm-none-eabi  # Where the firmware Makefile looks
HOME_DIR=/srv/pedal
CODE=$HOME_DIR/GuitarPedalSTM32
HERE=$(cd "$(dirname "$0")" && pwd)

[ "$(id -u)" = 0 ] || { echo "run it with sudo" >&2; exit 1; }

echo "== Packages"
apt-get update -q
apt-get install -y -q git make g++ python3 nodejs caddy curl xz-utils ufw

echo "== ARM toolchain (13.2.Rel1, the one the firmware is built with)"
if [ ! -x "$TOOLCHAIN_DIR/bin/arm-none-eabi-gcc" ]; then
    curl -fL "$TOOLCHAIN_URL" | tar -xJ -C /opt
fi

echo "== User and folders"
id pedal >/dev/null 2>&1 || useradd --system --home-dir "$HOME_DIR" --create-home --shell /usr/sbin/nologin pedal
install -d -o pedal -g pedal "$HOME_DIR/workspaces" "$HOME_DIR/samples"

echo "== Code ($BRANCH)"
if [ ! -d "$CODE/.git" ]; then
    sudo -u pedal git clone --branch "$BRANCH" "$REPO_URL" "$CODE"
else
    sudo -u pedal git -C "$CODE" fetch -q origin
    sudo -u pedal git -C "$CODE" checkout -q "$BRANCH"
    sudo -u pedal git -C "$CODE" reset -q --hard "origin/$BRANCH"
fi
sudo -u pedal git -C "$CODE" submodule update --init --depth 1
# The folders the service may write (pedal-web.service, ReadWritePaths): they must exist before it starts
sudo -u pedal mkdir -p "$CODE/software/stm32h7b0vbt6_guitar_pedal/build" "$CODE/software/tools/render/build" \
    "$CODE/software/tools/web/cache"

echo "== First build (the code every user's builds share)"
sudo -u pedal make -s -j"$(nproc)" -C "$CODE/software/stm32h7b0vbt6_guitar_pedal" CHAIN=flinch
sudo -u pedal make -s -j"$(nproc)" -C "$CODE/software/tools/render" CHAIN=flinch

echo "== Service"
install -m 644 "$HERE/pedal-web.service" /etc/systemd/system/pedal-web.service
systemctl daemon-reload
systemctl enable pedal-web
systemctl restart pedal-web

echo "== Caddy (HTTPS and the login)"
# One file per site in /etc/caddy/sites/, so other sites on this server (a homepage) are left alone
install -d /etc/caddy/sites
if ! grep -q "^import sites/\*.caddy" /etc/caddy/Caddyfile 2>/dev/null; then
    [ ! -f /etc/caddy/Caddyfile ] || cp /etc/caddy/Caddyfile /etc/caddy/Caddyfile.orig
    printf '# Each site is a file of its own in /etc/caddy/sites/\nimport sites/*.caddy\n' > /etc/caddy/Caddyfile
fi
if [ ! -f /etc/caddy/sites/pedal.caddy ]; then
    echo "Password for '$LOGIN' on https://$DOMAIN:"
    HASH=$(caddy hash-password)
    sed -e "s|^DOMAIN {|$DOMAIN {|" -e "s|LOGIN_NAME PASSWORD_HASH|$LOGIN $HASH|" "$HERE/Caddyfile" \
        > /etc/caddy/sites/pedal.caddy
fi
caddy validate --config /etc/caddy/Caddyfile --adapter caddyfile >/dev/null
systemctl reload caddy || systemctl restart caddy

echo "== Firewall: SSH, HTTP (for the certificate), HTTPS"
ufw allow OpenSSH >/dev/null
ufw allow 80/tcp >/dev/null
ufw allow 443/tcp >/dev/null
ufw --force enable >/dev/null

echo
echo "Done: https://$DOMAIN (log in as $LOGIN). Logs: journalctl -u pedal-web -f / journalctl -u caddy -f"
echo "Samples everyone can render: copy WAV/MP3/FLAC files into $HOME_DIR/samples (chown pedal), then"
echo "sudo systemctl restart pedal-web"
