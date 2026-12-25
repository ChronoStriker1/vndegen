#!/usr/bin/env bash
# Fails if committed files contain private network details, home or NAS paths, or the maintainer's email.
# Game titles are allowed in public files.
set -euo pipefail
root=$(git rev-parse --show-toplevel)
cd "$root"
found=0
if git grep -I -n -E '\.arpa([^[:alnum:]_]|$)|/mnt/user|192\.168\.[0-9]+\.[0-9]+|/Users/chronostriker1|chronostriker1@gmail' HEAD -- . ':!scripts/check-public.sh'; then found=1; fi
names="${VNDEGEN_PRIVATE_NAMES:-$HOME/.config/vndegen/private-names}"
if [ ! -e "$names" ]; then
  echo "warning: $names not found; private names were not checked" >&2
elif [ ! -r "$names" ]; then
  echo "error: cannot read $names" >&2
  exit 1
else
  patterns=$(grep -v '^[[:space:]]*$' "$names" || true)
  if [ -n "$patterns" ] && git grep -I -n -i -w -F -f <(printf '%s\n' "$patterns") HEAD -- . ':!scripts/check-public.sh'; then found=1; fi
fi
[ "$found" = 0 ] && echo "public check passed" || { echo "public check failed: remove the lines above before publishing" >&2; exit 1; }
