#!/bin/sh
# Checks that need no ESP32: zone arithmetic, web page logic, board layout.
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
c++ -std=c++11 -Wall -Wextra -Iinclude tests/host/test_zone_logic.cpp -o "$out/t" && "$out/t"
if command -v node >/dev/null; then node tests/host/test_page.mjs; else echo "node not found: page test skipped"; fi
python3 hardware/perfboard.py --check
