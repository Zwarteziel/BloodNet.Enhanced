CC ?= gcc
CXX ?= g++
MT32 ?= /opt/mt32emu-lin
XMP ?= /opt/xmp-lin
CFLAGS ?= -O2 -g -std=gnu11 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-parentheses -Wno-format-truncation -I$(MT32)/include -I$(XMP)/include -DLIBXMP_STATIC
CXXFLAGS ?= -O2 -std=c++17 -w -Ithird_party/nuked-sc55
SRC = src/cpu.c src/machine.c src/hle.c src/ems.c src/iso9660.c src/music.c src/subtitles.c third_party/opl3.c
SC55 = $(patsubst %.cpp,build/sc55/%.o,$(notdir $(wildcard third_party/nuked-sc55/*.cpp)))
build/sc55/%.o: third_party/nuked-sc55/%.cpp third_party/nuked-sc55/*.h third_party/nuked-sc55/sc55_api.inc
	@mkdir -p build/sc55
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/headless: $(SRC) tools/headless.c src/*.h $(SC55)
	$(CC) $(CFLAGS) -c tools/headless.c -o build/headless.o
	$(CC) $(CFLAGS) $(foreach f,$(SRC),-c $(f)) ; mv *.o build/ 2>/dev/null || true
	$(CXX) -o $@ build/headless.o $(addprefix build/,$(notdir $(SRC:.c=.o))) $(SC55) $(MT32)/lib/libmt32emu.a $(XMP)/lib/libxmp.a -lm
