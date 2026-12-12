#!/bin/bash
# Builds the parking system, installs its systemd services for the current user,
# and starts the database and the TCP server.
#
# With --boot they also start at every boot of the computer, before the user logs in.
set -euo pipefail

boot=no
if [[ "${1:-}" == "--boot" ]]; then
    boot=yes
    shift
fi
if (( $# > 0 )); then
    echo "Usage: $0 [--boot]" >&2
    exit 2
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
services=(parking-db.service parking-server.service)

make -C "$root" local
mkdir -p "$units"
for service in "${services[@]}"; do
    sed "s|@ROOT@|$root|g" "$root/systemd/$service" > "$units/$service"
done
systemctl --user daemon-reload
if [[ "$boot" == yes ]]; then
    systemctl --user enable "${services[@]}"
    # Without this, services of a user start only when the user logs in.
    loginctl enable-linger
fi
systemctl --user restart "${services[@]}"
systemctl --user --no-pager --lines=0 status "${services[@]}"
