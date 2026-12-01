#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
for t in test.c *_test.c; do
  cc -std=c11 -Wall -Wextra -Werror triple.c controls.c plans.c ptt.c ptt_input.c scheduler.c detector.c environment.c window.c squelch.c display.c runtime.c probe.c tx_fsm.c storage.c telemetry.c loop.c "$t" -o "$d/test" -lm
  "$d/test"
  echo "PASS $t"
done
