#!/bin/sh
# Doomsday Wiki launcher for Linux. Usage: ./run.sh [--lan] [--port 9000]
cd "$(dirname "$0")" || exit 1

BIN="./doomsday-wiki"
if [ ! -x "$BIN" ]; then
  if [ -x "./doomsday-wiki-linux" ]; then
    BIN="./doomsday-wiki-linux"
  else
    echo "doomsday-wiki was not found in this folder."
    echo "Put the program, the content, data and web folders together."
    exit 1
  fi
fi

exec "$BIN" "$@"
