#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Build research t2-sep-lab CLI. Does not alter stock install.sh.
set -euo pipefail
script_dir="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$script_dir/../.." && pwd)"
out="${1:-$root/t2-sep-lab}"
dest_dir="$(dirname "$out")"
mkdir -p "$dest_dir"
cc -O2 -Wall -I "$root/src" -o "$out" "$script_dir/t2-sep-lab.c"
echo "built $out"
# Optional research install path used on MBA91:
#   experiments/mba91/build-t2-sep-lab.sh "$T2_PRIVATE_DIR/t2-touchid/t2-sep-lab"
