#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
emcc -O2 -I. emulator/bridge.c triple/triple.c triple/controls.c triple/plans.c triple/ptt.c triple/ptt_input.c triple/scheduler.c triple/detector.c triple/environment.c triple/window.c triple/squelch.c triple/display.c triple/runtime.c triple/probe.c triple/tx_fsm.c -sEXPORTED_FUNCTIONS='["_sim_init","_sim_tick","_sim_frame","_sim_signal","_sim_tx"]' -sMODULARIZE=1 -sEXPORT_NAME=createRadio -o emulator/radio.js
