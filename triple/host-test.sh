#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
core='triple controls plans ptt ptt_input scheduler detector environment window squelch display runtime probe tx_fsm storage telemetry loop'

# Compile once per configuration, not once per test. Each profile still
# builds ALL the same translation units with its original flags.
build_core() {
  profile=$1; shift
  mkdir "$d/$profile"
  for src in $core; do
    cc -std=c11 -Wall -Wextra -Werror "$@" -c "$src.c" -o "$d/$profile/$src.o"
  done
}
run_test() {
  profile=$1; test=$2; shift 2
  cc -std=c11 -Wall -Wextra -Werror "$@" "$test" "$d/$profile/"*.o -o "$d/test" -lm
  "$d/test"
}

if [ "${TR_LEGACY_LCD_AUDIT_ONLY:-0}" != 1 ]; then
build_core legacy -DTR_FEATURE_LEGACY=1
for t in test.c *_test.c; do
  [ "$t" = display_audit_test.c ] && continue
  run_test legacy "$t" -DTR_FEATURE_LEGACY=1
  echo "PASS $t"
done

# Verify the stripped platform build at host compiler warning level too.
for src in scheduler.c runtime.c controls.c display.c telemetry.c; do
  cc -std=c11 -Wall -Wextra -Werror -DTR_FEATURE_TELEMETRY=0 -c "$src" -o "$d/stripped.o"
done
echo "PASS telemetry-disabled core compile"

# Production W83-only profile: execute real scheduler and controls regressions.
build_core w83
for t in scheduler_test.c scheduler_evidence_test.c controls_test.c runtime_test.c window_diag_test.c v3_bench_guard_test.c; do
  run_test w83 "$t"
  echo "PASS W83-only $t"
done
fi

[ "${TR_SKIP_LEGACY_LCD_AUDIT:-0}" = 1 ] && exit 0
# LCD audit, production profiles; known defects are reported as XFAIL.
for telemetry in 1 0; do
  # Each audit profile runs once, so a separate object build offers no saving.
  cc -std=c11 -Wall -Wextra -Werror -DTR_DISPLAY_AUDIT=1 -DTR_FEATURE_LEGACY=0 -DTR_FEATURE_TELEMETRY="$telemetry" triple.c controls.c plans.c ptt.c ptt_input.c scheduler.c detector.c environment.c window.c squelch.c display.c runtime.c probe.c tx_fsm.c storage.c telemetry.c loop.c display_audit_test.c -o "$d/display-audit" -lm
  "$d/display-audit" ${TR_DISPLAY_AUDIT_STRICT:+--strict}
done
