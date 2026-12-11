#!/usr/bin/env bash
set -euo pipefail

# ==============================================================================
# QNX-Scope WSL2 Ubuntu Bootstrapper (QEMU + QNX SDP 8.0 + Cross-Compile)
# Usage:
#   export QNX_USER="your-myqnx-email"
#   export QNX_PASSWORD="your-myqnx-password"
#   export LICENSE_KEY="your-free-qnx-everywhere-license-key"
#   bash /mnt/e/比赛/qnx-scope/scripts/setup-wsl-qnx.sh
# ==============================================================================

echo "[1/4] Installing QEMU & build utilities in WSL2 Ubuntu..."
sudo apt-get update -y
sudo apt-get install -y qemu-system-x86 make openssh-client curl ca-certificates

QNX_DIR="$HOME/qnx"
SDP_DIR="$QNX_DIR/qnx800"

if [ ! -f "$SDP_DIR/qnxsdp-env.sh" ]; then
  echo "[2/4] Locating qnx-setup-*-linux.run in Windows Downloads..."
  WIN_USER=$(cmd.exe /c "echo %USERNAME%" 2>/dev/null | tr -d '\r')
  INSTALLER=$(ls /mnt/c/Users/"$WIN_USER"/Downloads/qnx-setup-*-linux.run 2>/dev/null | head -n 1 || true)

  if [ -z "$INSTALLER" ]; then
    echo "ERROR: Could not find qnx-setup-*-linux.run in C:\\Users\\$WIN_USER\\Downloads"
    echo "Please download QNX Software Center (Linux Host) from https://www.qnx.com/products/everywhere/"
    exit 1
  fi

  mkdir -p "$QNX_DIR"
  cp "$INSTALLER" "$QNX_DIR/qnx-setup.run"
  chmod +x "$QNX_DIR/qnx-setup.run"
  "$QNX_DIR/qnx-setup.run" --tar xvf -C "$QNX_DIR"

  if [ -z "${QNX_USER:-}" ] || [ -z "${QNX_PASSWORD:-}" ] || [ -z "${LICENSE_KEY:-}" ]; then
    echo "ERROR: Export QNX_USER, QNX_PASSWORD, and LICENSE_KEY before running."
    exit 1
  fi

  CLT="$QNX_DIR/qnxsoftwarecenter/qnxsoftwarecenter_clt"
  echo "[3/4] Activating license and installing QNX SDP 8.0 + QEMU Quick Start Image..."
  "$CLT" -addLicenseKey "$LICENSE_KEY"
  "$CLT" -myqnx.user "$QNX_USER" -myqnx.password "$QNX_PASSWORD" -installBaseline com.qnx.qnx800 -destination "$SDP_DIR" -cleanInstall
else
  echo "[2/4] Found existing QNX SDP 8.0 at $SDP_DIR"
fi

if ! grep -q "qnxsdp-env.sh" "$HOME/.bashrc"; then
  echo "source $SDP_DIR/qnxsdp-env.sh" >> "$HOME/.bashrc"
fi

echo "[4/4] Cross-compiling QNX-Scope Target Agent for QNX 8.0 x86_64..."
# shellcheck disable=SC1090
source "$SDP_DIR/qnxsdp-env.sh"
cd /mnt/e/比赛/qnx-scope/target
make clean
make x86_64

echo "================================================================="
echo " SUCCESS! QNX-Scope binary built:"
echo "   /mnt/e/比赛/qnx-scope/target/build/qnx-scope-agent-x86_64"
echo "================================================================="
