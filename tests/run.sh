#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 1 ]]; then
  echo "Usage: bash tests/run.sh /path/to/configured/simplesim-3.0" >&2
  exit 2
fi
test_root=$(cd -- "$(dirname -- "$0")/.." && pwd)
sim_root=$(cd -- "$1" && pwd)
test_build=$(mktemp -d)
trap 'rm -f "$test_build/cache_policy_test"; rmdir "$test_build"' EXIT
"${CC:-gcc}" -std=gnu99 -O1 -g -Wall -Wextra -ffunction-sections -fdata-sections \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$test_root/config_cache" -I"$sim_root" \
  "$test_root/tests/cache_policy_test.c" "$sim_root/misc.c" \
  -Wl,--gc-sections -lm -o "$test_build/cache_policy_test"
"$test_build/cache_policy_test"
