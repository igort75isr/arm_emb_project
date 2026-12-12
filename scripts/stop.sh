#!/bin/bash
# Stops the TCP server and the database. With --remove it also removes the services, so
# they do not start at boot anymore.
set -euo pipefail

units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
services=(parking-server.service parking-db.service)

systemctl --user stop "${services[@]}"
if [[ "${1:-}" == "--remove" ]]; then
    systemctl --user disable "${services[@]}"
    for service in "${services[@]}"; do
        rm -f "$units/$service"
    done
    systemctl --user daemon-reload
fi
