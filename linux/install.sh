#!/bin/bash
# Builds Lineal Time on a Raspberry Pi (Raspberry Pi OS Lite) and starts it at boot.
#
#   ./install.sh                  build, install and start
#   ./install.sh --setup-display  also add the 8.8" panel to config.txt (then reboot)
#   ROTATE=270 ./install.sh       if the clock shows upside down for how it's mounted
set -euo pipefail
cd "$(dirname "$0")"

ROTATE=${ROTATE:-90}
case "$ROTATE" in
    0|90|270) ;;
    *) echo "ROTATE must be 0, 90 or 270, not \"$ROTATE\"." >&2; exit 1 ;;
esac
CONFIG=/boot/firmware/config.txt
[ -f "$CONFIG" ] || CONFIG=/boot/config.txt
PANEL_LINE="dtoverlay=vc4-kms-dsi-waveshare-panel-v2,8_8_inch_a"

if [ "${1:-}" = "--setup-display" ]; then
    if grep -q "^$PANEL_LINE" "$CONFIG"; then
        echo "The panel is already set up in $CONFIG."
    else
        sudo cp "$CONFIG" "$CONFIG.before-linealtime"
        grep -q "^dtoverlay=vc4-kms-v3d" "$CONFIG" || echo "dtoverlay=vc4-kms-v3d" | sudo tee -a "$CONFIG" >/dev/null
        echo "$PANEL_LINE" | sudo tee -a "$CONFIG" >/dev/null
        echo "Added the 8.8\" panel to $CONFIG (backup: $CONFIG.before-linealtime)."
        NEED_REBOOT=1
    fi
fi

echo "== Installing build tools"
sudo apt-get update -qq
sudo apt-get install -y -qq build-essential cmake git

echo "== Building (about 10-15 minutes on a Pi 3B+)"
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"

echo "== Installing"
# This project was called Clockline: retire its service and keep its saved data.
if [ -f /etc/systemd/system/clockline.service ]; then
    sudo systemctl disable --now clockline 2>/dev/null || true
    sudo rm -f /etc/systemd/system/clockline.service /usr/local/bin/clockline
fi
if [ -d /var/lib/clockline ] && [ ! -e /var/lib/linealtime ]; then
    sudo mv /var/lib/clockline /var/lib/linealtime
fi
sudo install -m 755 build/linealtime /usr/local/bin/linealtime
sed "s/--rotate 90/--rotate $ROTATE/" linealtime.service | sudo tee /etc/systemd/system/linealtime.service >/dev/null
sudo systemctl daemon-reload
sudo systemctl enable linealtime

if ! grep -q "^$PANEL_LINE" "$CONFIG"; then
    echo
    echo "Note: $CONFIG doesn't set up the 8.8\" panel yet. Run ./install.sh --setup-display, then reboot."
fi
echo
echo "Time zone: $(timedatectl show -p Timezone --value)  (change with: sudo timedatectl set-timezone America/Chicago)"

if [ "${NEED_REBOOT:-0}" = 1 ]; then
    echo "Reboot to turn the panel on: sudo reboot"
else
    sudo systemctl restart linealtime
    echo "Lineal Time is running. Logs: journalctl -u linealtime -f"
fi
