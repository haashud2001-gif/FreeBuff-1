#!/bin/sh
# Doomsday Wiki launcher for Linux. Usage: ./run.sh [--lan] [--port 9000]
cd "$(dirname "$0")" || exit 1

BIN=""
for cand in ./doomsday-wiki ./doomsday-wiki-linux ./*/doomsday-wiki ./*/doomsday-wiki-linux; do
  if [ -x "$cand" ] && [ ! -d "$cand" ]; then
    BIN="$cand"
    break
  fi
done

if [ -z "$BIN" ]; then
  echo "doomsday-wiki was not found near this file."
  echo "Unzip the whole download first. Then keep these in one folder:"
  echo "  run.sh, doomsday-wiki, content, data, web"
  exit 1
fi

DIR=$(dirname "$BIN")
MISSING=""
for d in content data web; do
  [ -d "$DIR/$d" ] || MISSING="$MISSING $d"
done
if [ -n "$MISSING" ]; then
  echo "These folders are missing next to the program:$MISSING"
  echo "Put them in the same folder as the program, then run this file again."
  exit 1
fi

exec "$BIN" "$@"
