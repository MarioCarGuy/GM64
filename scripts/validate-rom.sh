#!/usr/bin/env bash
set -euo pipefail
rom="${1:-gm64.z64}"
test -s "$rom"
size="$(stat -c%s "$rom")"
(( size <= 73400320 ))
magic="$(od -An -tx1 -N4 "$rom" | tr -d ' \n')"
[[ "$magic" == "80371240" ]]
echo "ROM container checks passed: $rom ($size bytes)"
