#!/bin/sh
# Sends a new version to the clock over Wi-Fi. Open Settings -> Software on the
# clock first: it shows the address and accepts a file only while it's open.
#   tools/send_update.sh 192.168.1.50            # sends build/linealtime.bin
#   tools/send_update.sh 192.168.1.50 other.bin
set -e
host=${1:?usage: $0 <clock address> [firmware.bin]}
host=${host#http://}
file=${2:-"$(dirname "$0")/../build/linealtime.bin"}
[ -f "$file" ] || { echo "No firmware file at $file. Run idf.py build first." >&2; exit 1; }
echo "Sending $(basename "$file") ($(($(wc -c < "$file") / 1024)) KB) to $host"
curl --fail-with-body --show-error --silent --max-time 300 \
     -H 'Content-Type: application/octet-stream' --data-binary @"$file" "http://$host/update"
echo
