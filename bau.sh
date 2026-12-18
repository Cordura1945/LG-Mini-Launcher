#!/bin/sh
# Baut den Launcher fuer den LG-TV (ARM, 32 Bit) mit dem Zig-Compiler.
#   pip install ziglang    und    SDL-2.0.5-Quellen (fuer die Header) in $SDL
set -eu
cd "$(dirname "$0")"
SDL=${SDL:-../ref/SDL205}
CC="python3 -m ziglang cc -target arm-linux-gnueabi.2.23 -mcpu=cortex_a9 -mfloat-abi=softfp"
mkdir -p bau/arm
# Platzhalter: Beim Bauen reichen die Namen, auf dem TV kommt LGs eigene SDL2.
grep -hoE 'SDL_[A-Za-z0-9]+' src/main.c src/gestaltung.h src/prefs.h src/fotogalerie.h src/funk.h src/wetter.h src/companion.h | sort -u > bau/arm/namen
: > bau/arm/platzhalter.c
cat "$SDL"/include/*.h | tr '\r\n' '  ' | grep -oE 'SDLCALL +SDL_[A-Za-z0-9]+' | awk '{print $2}' | sort -u | comm -12 - bau/arm/namen | sed 's/.*/void &(void){}/' >> bau/arm/platzhalter.c
$CC -shared -fPIC -Wl,-soname,libSDL2-2.0.so.0 -o bau/arm/libSDL2.so bau/arm/platzhalter.c
$CC -O2 -std=gnu11 -Wall -Wextra -Wno-unused-function -DNDEBUG -fno-sanitize=all -ffunction-sections -fdata-sections \
    -I"$SDL/include" -isystem src -o bau/arm/minilauncher src/main.c src/qrcodegen.c -Lbau/arm -lSDL2 -ldl -lm -Wl,--gc-sections -s
