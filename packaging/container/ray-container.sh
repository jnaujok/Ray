#!/bin/sh
# Starts a program in Ray's container. The farm key is a file RAY_FARM_KEY names (mounted from a
# Kubernetes Secret, say), or one at /run/secrets/ray_farm_key, where Docker puts a secret; or its
# text is in RAY_FARM_KEY_TEXT, for services that hand over secrets as variables (Amazon ECS). The
# last two go into a file only this user can read (Docker's every user can, which Ray refuses), and
# the text out of the environment.
set -eu
if [ -z "${RAY_FARM_KEY:-}${RAY_FARM_KEY_TEXT:-}" ] && [ -e /run/secrets/ray_farm_key ]; then
    RAY_FARM_KEY_TEXT=$(head -n 1 /run/secrets/ray_farm_key)
fi
if [ -n "${RAY_FARM_KEY_TEXT:-}" ]; then
    RAY_FARM_KEY=$(mktemp "${TMPDIR:-/tmp}/farm.key.XXXXXX")
    printf '%s\n' "$RAY_FARM_KEY_TEXT" > "$RAY_FARM_KEY"      # mktemp made it 0600
    export RAY_FARM_KEY
fi
unset RAY_FARM_KEY_TEXT
# In its place, so that the engine is what a stop signal reaches.
exec "$@"
