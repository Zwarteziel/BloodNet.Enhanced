#!/bin/sh
# Cross-compile BloodNet Enhanced for Windows (x86-64) with mingw-w64, a static
# SDL3, Munt (libmt32emu) and libxmp, on ZWZ.DOS.Enhanced.Core; then the test
# runner without a window (Linux): build/headless <gamedir> <ms> <script> [loglevel] [args]
set -e
CC=${CC:-x86_64-w64-mingw32-gcc}
CXX=${CXX:-x86_64-w64-mingw32-g++}
RC=${RC:-x86_64-w64-mingw32-windres}
SDL=${SDL:-/opt/sdl3-win}
C=${C:-core}
CORE_CPU=386; CORE_SOUND="mt32 sc55 mod mp3"
MT32=${MT32:-/opt/mt32emu-win}; XMP=${XMP:-/opt/xmp-win}
. $C/core.sh   # CORE_INC, CORE_SRC, CORE_HEADLESS_SRC, CORE_LIBS
GAME_SRC="src/game.c src/music.c src/subtitles.c"
CFLAGS="-O2 -std=gnu11 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-parentheses -Wno-format-truncation"
mkdir -p build/win build/obj-win
$RC -I src src/bne.rc -O coff -o build/win/bne_res.o
core_cxx_objs $CXX build/obj-win/cxx
objs=""
for f in $CORE_SRC $GAME_SRC; do
  o=build/obj-win/$(echo $f | tr '/' '_' | sed 's/\.c$/.o/')
  $CC $CFLAGS -I$SDL/include $CORE_INC -Isrc -c $f -o $o
  objs="$objs $o"
done
$CXX -o build/win/BloodNet-Enhanced.exe $objs $CORE_CXX_OBJ build/win/bne_res.o \
  $SDL/lib/libSDL3.a $CORE_LIBS -lm -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
  -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8 -mwindows -static -static-libgcc -static-libstdc++
x86_64-w64-mingw32-strip build/win/BloodNet-Enhanced.exe
echo "built build/win/BloodNet-Enhanced.exe"
MT32=${MT32_LIN:-/opt/mt32emu-lin}; XMP=${XMP_LIN:-/opt/xmp-lin}
. $C/core.sh
mkdir -p build/obj-lin
core_cxx_objs g++ build/obj-lin/cxx
objs=""
for f in $CORE_HEADLESS_SRC $GAME_SRC; do
  o=build/obj-lin/$(echo $f | tr '/' '_' | sed 's/\.c$/.o/')
  cc -O2 -std=gnu11 -w $CORE_INC -Isrc -c $f -o $o
  objs="$objs $o"
done
g++ -o build/headless $objs $CORE_CXX_OBJ $CORE_LIBS -lm && echo "built build/headless"
