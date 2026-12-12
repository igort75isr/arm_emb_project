#!/bin/bash
# Builds the parking system, installs its systemd services for the current user,
# and starts the database and the TCP server.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
services=(parking-db.service parking-server.service)

make -C "$root" local
mkdir -p "$units"
for service in "${services[@]}"; do
    sed "s|@ROOT@|$root|g" "$root/systemd/$service" > "$units/$service"
done
systemctl --user daemon-reload
systemctl --user restart "${services[@]}"
systemctl --user --no-pager --lines=0 status "${services[@]}"
