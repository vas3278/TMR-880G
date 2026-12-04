#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
for t in test.c *_test.c; do
  cc -std=c11 -Wall -Wextra -Werror -DTR_FEATURE_LEGACY=1 triple.c controls.c plans.c ptt.c ptt_input.c scheduler.c detector.c environment.c window.c squelch.c display.c runtime.c probe.c tx_fsm.c storage.c telemetry.c loop.c "$t" -o "$d/test" -lm
  "$d/test"
  echo "PASS $t"
done

# Verify the stripped platform build at host compiler warning level too.
for src in scheduler.c runtime.c controls.c display.c telemetry.c; do
  cc -std=c11 -Wall -Wextra -Werror -DTR_FEATURE_TELEMETRY=0 -c "$src" -o "$d/stripped.o"
done
echo "PASS telemetry-disabled core compile"

# Production W83-only profile: execute real scheduler and controls regressions.
for t in scheduler_test.c scheduler_evidence_test.c controls_test.c runtime_test.c window_diag_test.c v3_bench_guard_test.c; do
  cc -std=c11 -Wall -Wextra -Werror triple.c controls.c plans.c ptt.c ptt_input.c scheduler.c detector.c environment.c window.c squelch.c display.c runtime.c probe.c tx_fsm.c storage.c telemetry.c loop.c "$t" -o "$d/test" -lm
  "$d/test"
  echo "PASS W83-only $t"
done
