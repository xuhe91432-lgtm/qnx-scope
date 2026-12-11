#!/usr/bin/env bash
set -euo pipefail

# Boot QNX 8.0 Quick Start Target Image in QEMU with:
#   - SSH forwarded:       host 127.0.0.1:2222 -> guest :22
#   - QNX-Scope telemetry: host 127.0.0.1:9800 -> guest :9800

IMG_PATH="${1:-$HOME/qnx/qnx800/images/qnx800-x86_64.raw}"

if [ ! -f "$IMG_PATH" ]; then
  echo "Usage: $0 <path-to-qnx8-qemu-image.raw|qcow2|vmdk>"
  echo "Default image not found at: $IMG_PATH"
  exit 1
fi

KVM_FLAGS=""
if [ -e /dev/kvm ] && [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
  KVM_FLAGS="-enable-kvm -cpu host"
else
  KVM_FLAGS="-cpu max"
fi

echo "[QNX-Scope] Booting QNX 8.0 QEMU target: $IMG_PATH"
echo "[QNX-Scope] Port forwards: SSH 127.0.0.1:2222 -> :22 | Telemetry 127.0.0.1:9800 -> :9800"

exec qemu-system-x86_64 \
  -M pc \
  $KVM_FLAGS \
  -m 1G \
  -smp 2 \
  -drive "file=$IMG_PATH,format=raw,if=ide" \
  -netdev "user,id=net0,hostfwd=tcp::2222-:22,hostfwd=tcp::9800-:9800" \
  -device "e1000,netdev=net0" \
  -nographic
