#!/bin/bash
# Builds Clockline on a Raspberry Pi (Raspberry Pi OS Lite) and starts it at boot.
#
#   ./install.sh                  build, install and start
#   ./install.sh --setup-display  also add the 8.8" panel to config.txt (then reboot)
#   ROTATE=270 ./install.sh       if the clock shows upside down for how it's mounted
set -euo pipefail
cd "$(dirname "$0")"

ROTATE=${ROTATE:-90}
CONFIG=/boot/firmware/config.txt
[ -f "$CONFIG" ] || CONFIG=/boot/config.txt
PANEL_LINE="dtoverlay=vc4-kms-dsi-waveshare-panel-v2,8_8_inch_a"

if [ "${1:-}" = "--setup-display" ]; then
    if grep -q "^$PANEL_LINE" "$CONFIG"; then
        echo "The panel is already set up in $CONFIG."
    else
        sudo cp "$CONFIG" "$CONFIG.before-clockline"
        grep -q "^dtoverlay=vc4-kms-v3d" "$CONFIG" || echo "dtoverlay=vc4-kms-v3d" | sudo tee -a "$CONFIG" >/dev/null
        echo "$PANEL_LINE" | sudo tee -a "$CONFIG" >/dev/null
        echo "Added the 8.8\" panel to $CONFIG (backup: $CONFIG.before-clockline)."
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
sudo install -m 755 build/clockline /usr/local/bin/clockline
sed "s/--rotate 90/--rotate $ROTATE/" clockline.service | sudo tee /etc/systemd/system/clockline.service >/dev/null
sudo systemctl daemon-reload
sudo systemctl enable clockline

if ! grep -q "^$PANEL_LINE" "$CONFIG"; then
    echo
    echo "Note: $CONFIG doesn't set up the 8.8\" panel yet. Run ./install.sh --setup-display, then reboot."
fi
echo
echo "Time zone: $(timedatectl show -p Timezone --value)  (change with: sudo timedatectl set-timezone America/Chicago)"

if [ "${NEED_REBOOT:-0}" = 1 ]; then
    echo "Reboot to turn the panel on: sudo reboot"
else
    sudo systemctl restart clockline
    echo "Clockline is running. Logs: journalctl -u clockline -f"
fi
