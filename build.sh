#!/bin/sh
# Cross-compile BloodNet Enhanced for Windows (x86-64) with mingw-w64, SDL3,
# Munt (libmt32emu), libxmp and the Nuked-SC55 core.
set -e
CC=${CC:-x86_64-w64-mingw32-gcc}
CXX=${CXX:-x86_64-w64-mingw32-g++}
RC=${RC:-x86_64-w64-mingw32-windres}
SDL=${SDL:-/opt/sdl3-win}
MT32=${MT32:-/opt/mt32emu-win}
XMP=${XMP:-/opt/xmp-win}
mkdir -p build/win/sc55
$RC -I src src/bne.rc -O coff -o build/win/bne_res.o
for f in third_party/nuked-sc55/*.cpp; do
  $CXX -O2 -std=c++17 -w -Ithird_party/nuked-sc55 -c $f -o build/win/sc55/$(basename $f .cpp).o
done
$CC -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-parentheses -Wno-format-truncation \
  -I$SDL/include -I$MT32/include -I$XMP/include -DLIBXMP_STATIC -c src/main_sdl.c src/crt_gl.c src/machine.c src/hle.c src/ems.c src/iso9660.c \
  src/music.c src/subtitles.c src/cpu.c third_party/opl3.c
mv *.o build/win/
$CXX -o build/win/BloodNet-Enhanced.exe build/win/main_sdl.o build/win/crt_gl.o build/win/machine.o build/win/hle.o \
  build/win/ems.o build/win/iso9660.o build/win/music.o build/win/subtitles.o build/win/cpu.o build/win/opl3.o build/win/sc55/*.o build/win/bne_res.o \
  $SDL/lib/libSDL3.a $MT32/lib/libmt32emu.a $XMP/lib/libxmp.a -lm -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
  -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8 -mwindows -static -static-libgcc -static-libstdc++
x86_64-w64-mingw32-strip build/win/BloodNet-Enhanced.exe
echo "built build/win/BloodNet-Enhanced.exe"
