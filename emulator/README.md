# UV-K6 v0.3.0 browser emulator
Install Emscripten (emcc), run `sh emulator/build.sh` from repository root, then `python3 -m http.server 8000` and open http://localhost:8000/emulator/.
The LCD uses the actual 128x64 page-major framebuffer from triple/display.c. Buttons and three PTTs drive the real runtime, not JavaScript replicas. Signal sliders supply synthetic probe samples. TX is virtual only. This is a functional host simulation, not a CPU or RF chip emulator. EEPROM, exact hardware timing and physical RF are not modeled yet.
