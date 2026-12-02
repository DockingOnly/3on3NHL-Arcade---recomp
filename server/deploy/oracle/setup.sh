#!/usr/bin/env bash
# Installs (or updates) the NHL 3 on 3 dedicated server as a systemd service on
# an Oracle Cloud instance (Ubuntu or Oracle Linux; ARM or x86).
#
#   sudo ./setup.sh <public IPv4 address>
#
# Run it from the copied server folder (server/deploy/oracle/setup.sh). It is
# safe to run again after updating the files: it reinstalls them and restarts
# the service. A restart lets running team play matches finish first, which can
# take up to 4 minutes.
#
# This opens the ports in the instance's own firewall only. The VCN's security
# list (or network security group) must allow them too; see server/README.md.
set -euo pipefail

TCP_PORTS=(10901 30380 42127)
UDP_PORTS=(3670)
INSTALL_DIR=/opt/nhl3on3-server
ENV_FILE=/etc/nhl3on3-server.env
UNIT=nhl3on3-server.service
SERVER_FILES=(nhl3on3_server.py lobby.py tunnel.py selftest.py)

die() { echo "error: $*" >&2; exit 1; }

[[ $EUID -eq 0 ]] || die "run as root: sudo $0 <public IPv4 address>"
[[ $# -eq 1 ]] || die "usage: sudo $0 <public IPv4 address>"
PUBLIC_IP=$1
[[ $PUBLIC_IP =~ ^([0-9]{1,3}\.){3}[0-9]{1,3}$ ]] || die "'$PUBLIC_IP' is not an IPv4 address"

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SRC=$(cd "$HERE/../.." && pwd)
for f in "${SERVER_FILES[@]}"; do
  [[ -f $SRC/$f ]] || die "$SRC/$f is missing; copy the whole server folder"
done

# --- Python 3.9+ ------------------------------------------------------------
if ! command -v python3 >/dev/null; then
  echo "Installing python3..."
  if command -v apt-get >/dev/null; then
    apt-get update -q && apt-get install -y -q python3
  elif command -v dnf >/dev/null; then
    dnf install -y -q python3
  else
    die "install Python 3.9 or newer, then run this again"
  fi
fi
python3 -c 'import sys; sys.exit(sys.version_info < (3, 9))' ||
  die "the server needs Python 3.9 or newer; this image has $(python3 --version 2>&1). Use Ubuntu 22.04/24.04 or Oracle Linux 9"
[[ -x /usr/bin/python3 ]] || die "/usr/bin/python3 not found (the service runs it from there)"

# --- Files ------------------------------------------------------------------
echo "Installing the server to $INSTALL_DIR"
install -d -m 755 "$INSTALL_DIR"
for f in "${SERVER_FILES[@]}"; do
  install -m 644 "$SRC/$f" "$INSTALL_DIR/$f"
done

LOG_LEVEL=INFO
if [[ -f $ENV_FILE ]]; then
  LOG_LEVEL=$(sed -n 's/^LOG_LEVEL=//p' "$ENV_FILE" | tail -n 1)
  LOG_LEVEL=${LOG_LEVEL:-INFO}
fi
printf 'PUBLIC_IP=%s\nLOG_LEVEL=%s\n' "$PUBLIC_IP" "$LOG_LEVEL" > "$ENV_FILE"
chmod 644 "$ENV_FILE"

# --- Instance firewall ------------------------------------------------------
# Oracle's Ubuntu images block everything but SSH with iptables rules saved by
# netfilter-persistent; Oracle Linux images use firewalld.
if command -v firewall-cmd >/dev/null && firewall-cmd --state >/dev/null 2>&1; then
  echo "Opening ports in firewalld"
  for p in "${TCP_PORTS[@]}"; do firewall-cmd -q --permanent --add-port="$p/tcp"; done
  for p in "${UDP_PORTS[@]}"; do firewall-cmd -q --permanent --add-port="$p/udp"; done
  firewall-cmd -q --reload
elif command -v ufw >/dev/null && ufw status 2>/dev/null | grep -q '^Status: active'; then
  echo "Opening ports in ufw"
  for p in "${TCP_PORTS[@]}"; do ufw allow "$p/tcp" >/dev/null; done
  for p in "${UDP_PORTS[@]}"; do ufw allow "$p/udp" >/dev/null; done
elif command -v iptables >/dev/null; then
  echo "Opening ports in iptables"
  open_port() {  # proto port
    local rule=(INPUT -p "$1" -m state --state NEW -m "$1" --dport "$2" -j ACCEPT)
    iptables -C "${rule[@]}" 2>/dev/null || iptables -I "${rule[@]}"
  }
  for p in "${TCP_PORTS[@]}"; do open_port tcp "$p"; done
  for p in "${UDP_PORTS[@]}"; do open_port udp "$p"; done
  if command -v netfilter-persistent >/dev/null; then
    netfilter-persistent save >/dev/null 2>&1
  elif [[ -d /etc/iptables ]]; then
    iptables-save > /etc/iptables/rules.v4
  else
    echo "warning: could not save the iptables rules; they are lost on reboot" >&2
  fi
else
  echo "No firewall tool found; leaving the instance firewall alone"
fi

# --- Service ----------------------------------------------------------------
install -m 644 "$HERE/$UNIT" "/etc/systemd/system/$UNIT"
systemctl daemon-reload
systemctl enable -q "$UNIT"
echo "Starting the server (waits for running matches to finish if it was already up)"
systemctl restart "$UNIT"
sleep 2
systemctl --no-pager --lines=5 status "$UNIT" || die "the service did not start; see: journalctl -u $UNIT"

cat <<EOF

The server is running with public address $PUBLIC_IP.
  Logs:     journalctl -u nhl3on3-server -f
  Restart:  sudo systemctl restart nhl3on3-server
  Stop:     sudo systemctl disable --now nhl3on3-server

Make sure the VCN security list allows TCP ${TCP_PORTS[*]} and UDP ${UDP_PORTS[*]}
from 0.0.0.0/0, then from your PC run:  python server/selftest.py $PUBLIC_IP
EOF
