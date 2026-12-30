#!/usr/bin/env bash
# Permanent host preview: exact C glyphs, production render callback and queue.
# Both CI workflows use this runner: TMR_UI_VISUAL_TEST is required for
# text-event assertions and production defines are required for menu geometry.
set -euo pipefail
cd "$(dirname "$0")/../.."
p=platforms/radtel-tr880g
out="${1:-build/rt880g/ui-preview}"
if [[ "${1:-}" != "--check-only" ]]; then mkdir -p "$out"; fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
read -ra defines < "$p/production-defines.txt"
flags=(-std=c11 -Os -fshort-enums -Wall -Wextra -Werror "${defines[@]}" -ffunction-sections -fdata-sections)
cc "${flags[@]}" "$p/tmr_status_test.c" -o "$tmp/status-test"
"$tmp/status-test"
# Only current production routes. Retain the exhaustive geometry checks
# but save named representative screens, not every intermediate fixture.
cc "${flags[@]}" -DBSP_PANEL_HOST_TEST -Dbsp_panel_scene=unused_bsp_panel_scene \
  -Dbsp_panel_zone=unused_bsp_panel_zone -Dbsp_panel_priority=unused_bsp_panel_priority \
  -Dbsp_panel_metrics=unused_bsp_panel_metrics \
  -c "$p/diagnostics/bsp_panel.c" -o "$tmp/font.o"
cc "${flags[@]}" -DTMR_UI_VISUAL_TEST -Wl,--gc-sections "$p"/{tmr_ui,tmr_ui_test,tmr_ais_live,ais_fast,ais_dma_stream,ais_payload_stream,ais_preamble_block,ais_preamble,ais_mlse,ais_mlse_packet,ais_smart,ais_model,ais_decode,navigation,time_sync}.c \
  "$p/diagnostics/lcd_queue.c" dcs.c "$tmp/font.o" -lm -o "$tmp/ui-test"
cc "${flags[@]}" -Wl,--gc-sections "$p"/{tmr_ui,tmr_ais_ui_live_test,tmr_ais_live,ais_fast,ais_dma_stream,ais_payload_stream,ais_preamble_block,ais_preamble,ais_mlse,ais_mlse_packet,ais_smart,ais_model,ais_decode,navigation,time_sync}.c \
  "$p/diagnostics/lcd_queue.c" dcs.c "$tmp/font.o" -lm -o "$tmp/live-ui-test"
if [[ "${1:-}" == "--check-only" ]]; then
  "$tmp/ui-test"
  "$tmp/live-ui-test"
  exit 0
fi
"$tmp/ui-test" "$tmp"
"$tmp/live-ui-test" "$tmp"
# Lossless RGB565-derived PNGs, no external drawing libraries or assets.
mkdir "$tmp/png"
python3 "$p/ui-preview-png.py" "$tmp" "$tmp/png"
# Replace only generated frame PNGs after a successful complete render;
# never mix old and new frames on a rerun in the same preview directory.
find "$out" -maxdepth 1 -type f -name 'frame-*.png' -delete
cp "$tmp/png"/frame-*.png "$out"/
printf 'Preview: %s\n' "$out"
