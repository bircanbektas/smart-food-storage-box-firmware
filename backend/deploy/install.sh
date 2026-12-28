#!/usr/bin/env bash
# Runs on the server (Ubuntu). Usage: install.sh <site name>. Safe to repeat for updates.
set -euo pipefail
export P11_SITE="$1"
cd "$(dirname "$0")"

# The app must never be on the internet without a password.
grep -q "^P11_ACCESS_PASSWORD='..*'$" ../../settings.env || { echo "settings.env has no P11_ACCESS_PASSWORD"; exit 1; }

docker="docker"
if ! command -v docker >/dev/null; then
  sudo apt-get update -q
  sudo DEBIAN_FRONTEND=noninteractive apt-get install -yq docker.io docker-compose-v2
  sudo systemctl enable --now docker
fi
docker info >/dev/null 2>&1 || docker="sudo --preserve-env=P11_SITE,P11_HTTP_PORT,P11_HTTPS_PORT docker"

$docker compose build --pull app

# First installation only: continue with the readings that were collected before.
if [[ -f ../../first.sqlite3 ]]; then
  $docker compose run --rm -T --no-deps app python -c '
import os, sys
path = os.environ["P11_DB_PATH"]
if os.path.exists(path):
    print("Existing database kept")
else:
    with open(path + ".part", "wb") as f:
        f.write(sys.stdin.buffer.read())
    os.replace(path + ".part", path)
    print("Earlier readings copied")
' < ../../first.sqlite3
  rm ../../first.sqlite3
fi

$docker compose up -d --wait --wait-timeout 120
$docker image prune -f >/dev/null
$docker compose ps --format '{{.Service}}: {{.Status}}'
