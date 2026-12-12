#!/bin/bash
# Downloads the SQLite source that the BeagleBone build needs.
set -euo pipefail

version=3450100
year=2024
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

curl --fail --location --output "$work/sqlite.zip" \
    "https://sqlite.org/$year/sqlite-amalgamation-$version.zip"
unzip -q "$work/sqlite.zip" -d "$work"
mkdir -p "$root/third_party/sqlite"
cp "$work/sqlite-amalgamation-$version"/sqlite3.{c,h} "$root/third_party/sqlite/"
echo "SQLite source is in third_party/sqlite"
