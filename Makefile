# Two builds of everything: 020 (tuned for the 68030, also runs on 020/040) and 060.
TC      := $(CURDIR)/toolchain/m68k-amigaos-gcc-16.2
CC      := $(TC)/bin/m68k-amigaos-gcc
CXX     := $(TC)/bin/m68k-amigaos-g++
AR      := $(TC)/bin/m68k-amigaos-ar
OBJDUMP := $(TC)/bin/m68k-amigaos-objdump
VASM    := $(TC)/bin/vasmm68k_mot
NDKINC  := $(TC)/m68k-amigaos/ndk-include

CPU_020 := -m68020 -mtune=68030
CPU_060 := -m68060
CFLAGS  := -mcrt=nix20 -O2 -g -Wall
# Keeps GCC's assembly next to the object files, for check060.
ASM     := -save-temps=obj
CXXFLAGS := $(CFLAGS) -fno-exceptions -fno-rtti

SMOKE := main.c.o body.cpp.o fix.s.o

# The libraries: everything in src except the physics (EDMS), which is C++, the game
# itself and what only exists on the Amiga.
NOLIB   := -not -path 'src/fixpp*' -not -path 'src/edms*' -not -path 'src/game*' -not -path 'src/amiga*' -not -path 'src/host*' -not -path 'src/makemusic*'
LIBSRC  := $(shell find src -name '*.c' $(NOLIB) | sort)
LIBINC  := $(addprefix -I,$(shell find src -type d $(NOLIB) | sort))
LIBHDR  := $(shell find src tests/libs -name '*.h' -not -path 'src/game*')
TESTSRC := $(wildcard tests/libs/*.c)
# The game.
GAMESRC := $(filter-out src/gamelib/ui/realfont.c,$(wildcard src/game/*.c src/game/port/*.c src/gamelib/*/*.c))
GAMEHDR := $(shell find src/game src/gamelib src/edms src/fixpp -name '*.h')
USEGAME := $(GAMESRC) src/amigagame/platform.c src/amigagame/sound.c src/amigagame/music.c src/host/platform.c
# Its physics, in C++.
PHYSRC  := $(shell find src/edms -name '*.cpp' | sort)
PHYFLAGS := -std=gnu++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics
AMIGASRC := $(wildcard src/amiga/*.c)
# The code counts on signed chars, wrapping sums and pointer casts.
LIBFLAGS := -DPORTABLE_C=1 -include src/port/port.h -std=gnu99 -fsigned-char -fwrapv \
            -fno-strict-aliasing $(LIBINC) -Itests/libs -Isrc/amiga
# In front of the libraries' headers.
GAMEFLAGS := -include src/game/port/gameport.h -Isrc/game/port -Isrc/game/h \
             $(addprefix -I,$(wildcard src/gamelib/*)) -Isrc/edms -Isrc/edms/models -Isrc/fixpp
# What makes the music, for MakeMusic and the game.
MAKEMUSIC := src/makemusic/makeall.c src/makemusic/convert.c src/makemusic/fm.c src/makemusic/loops.c
MAKEHDR := $(wildcard src/makemusic/*.h) src/music/musfile.h Makefile
HOSTCC  := clang
HOSTFLAGS := -O2 -g -w $(HOSTEXTRA) -fsanitize=address -fno-omit-frame-pointer

GAMES := build/020/typer.exe build/060/typer.exe build/020/shock.exe build/060/shock.exe build/host/shock
PROGRAMS := build/020/smoke.exe build/060/smoke.exe build/020/libtest.exe build/060/libtest.exe \
            $(GAMES)

all: $(PROGRAMS) build/bench/bench020.exe build/bench/makemusic.exe build/host/makemusic build/host/libtest check060

define RULES
build/$(1)/smoke/%.c.o: tests/smoke/%.c Makefile
	@mkdir -p $$(@D)
	$(CC) $(CPU_$(1)) $(CFLAGS) -DBUILD_CPU='"$(1)"' $(ASM) -c -o $$@ $$<
build/$(1)/smoke/%.cpp.o: tests/smoke/%.cpp Makefile
	@mkdir -p $$(@D)
	$(CXX) $(CPU_$(1)) $(CXXFLAGS) $(ASM) -c -o $$@ $$<
build/$(1)/smoke/%.s.o: tests/smoke/%.s Makefile
	@mkdir -p $$(@D)
	$(VASM) -quiet -Fhunk -m68$(1) -DCPU$(1)=1 -I$(NDKINC) -o $$@ $$<
build/$(1)/smoke.exe: $$(addprefix build/$(1)/smoke/,$(SMOKE))
	$(CXX) $(CPU_$(1)) $(CXXFLAGS) -Wl,-Map,$$@.map -o $$@ $$^

# This rule has to come before the next one.
build/$(1)/libs/src/amiga/%.o: src/amiga/%.c $(wildcard src/amiga/*.h) Makefile
	@mkdir -p $$(@D)
	$(CC) $(CPU_$(1)) $(CFLAGS) -std=gnu99 -include stdbool.h $(ASM) -c -o $$@ $$<
build/$(1)/libs/%.o: %.c $(LIBHDR) Makefile
	@mkdir -p $$(@D)
	$(CC) $(CPU_$(1)) -mcrt=nix20 -O2 -g -w $$(LIBFLAGS) $(ASM) -c -o $$@ $$<
$(USEGAME:%.c=build/$(1)/libs/%.o): $(GAMEHDR)
$(USEGAME:%.c=build/$(1)/libs/%.o): LIBFLAGS := -include src/port/port.h $(GAMEFLAGS) $(LIBFLAGS)
build/$(1)/libcore.a: $(LIBSRC:%.c=build/$(1)/libs/%.o)
	@rm -f $$@
	$(AR) rcs $$@ $$^
build/$(1)/libs/%.cpp.o: %.cpp $(GAMEHDR) $(LIBHDR) Makefile
	@mkdir -p $$(@D)
	$(CXX) $(CPU_$(1)) -mcrt=nix20 -O2 -g -w $$(PHYFLAGS) $$(filter-out -std=gnu99,$(LIBFLAGS)) -Isrc/edms -Isrc/edms/models -Isrc/fixpp $(ASM) -c -o $$@ $$<
build/$(1)/shock.exe: $(GAMESRC:%.c=build/$(1)/libs/%.o) $(PHYSRC:%=build/$(1)/libs/%.o) build/$(1)/libs/src/amigagame/platform.o build/$(1)/libs/src/amigagame/sound.o build/$(1)/libs/src/amigagame/music.o $(MAKEMUSIC:%.c=build/$(1)/libs/%.o) build/$(1)/libs/src/makemusic/loops.s.o $(AMIGASRC:%.c=build/$(1)/libs/%.o) build/$(1)/libcore.a
	$(CXX) $(CPU_$(1)) $(CFLAGS) -Wl,-Map,$$@.map -o $$@ $$^
build/$(1)/libs/src/makemusic/loops.s.o: src/makemusic/loops.s Makefile
	@mkdir -p $$(@D)
	$(VASM) -quiet -Fhunk -m68020 -o $$@ $$<
build/$(1)/typer.exe: tests/typer/main.c Makefile
	$(CC) $(CPU_$(1)) $(CFLAGS) -std=gnu99 -mcrt=nix20 -o $$@ $$<
build/$(1)/libtest.exe: $(TESTSRC:%.c=build/$(1)/libs/%.o) build/$(1)/libcore.a
	$(CC) $(CPU_$(1)) $(CFLAGS) -Wl,-Map,$$@.map -o $$@ $$^
endef
$(foreach b,020 060 host,$(MAKEMUSIC:%.c=build/$(b)/libs/%.o)): $(MAKEHDR)
$(eval $(call RULES,020))
$(eval $(call RULES,060))

# Converts the game's music on the player's machine: one program for all processors.
build/bench/loops.o: src/makemusic/loops.s Makefile
	@mkdir -p $(@D)
	$(VASM) -quiet -Fhunk -m68020 -o $@ $<
build/bench/makemusic.exe: src/makemusic/main.c $(MAKEMUSIC) build/bench/loops.o $(MAKEHDR)
	@mkdir -p $(@D)
	$(CC) -m68020-60 -mcrt=nix20 -O2 -std=gnu99 -Isrc/music -o $@ $(filter %.c %.o,$^)
build/host/makemusic: src/makemusic/main.c $(MAKEMUSIC) $(MAKEHDR)
	@mkdir -p $(@D)
	$(HOSTCC) -O2 -Wall -Isrc/music -o $@ $(filter %.c,$^)

# The speed test's: one program for all processors.
build/bench/bench020.exe: tests/bench/main.c tests/bench/c2p_old.c tests/bench/c2p_old.h src/amiga/c2p.c src/amiga/c2p.h build/bench/kalms_c3b1.o Makefile
	@mkdir -p $(@D)
	$(CC) -m68020-60 -mcrt=nix20 -O2 -std=gnu99 -w -o $@ $(filter %.c %.o,$^)
build/bench/kalms_c3b1.o: tests/bench/kalms_c3b1.s Makefile
	@mkdir -p $(@D)
	$(VASM) -quiet -Fhunk -m68030 -I$(NDKINC) -o $@ $<

# The same libraries for the Mac, 64-bit and little-endian, for fast tests.
build/host/libs/%.o: %.c $(LIBHDR) Makefile
	@mkdir -p $(@D)
	$(HOSTCC) $(HOSTFLAGS) $(LIBFLAGS) -c -o $@ $<
$(USEGAME:%.c=build/host/libs/%.o): $(GAMEHDR)
$(USEGAME:%.c=build/host/libs/%.o): LIBFLAGS := -include src/port/port.h $(GAMEFLAGS) $(LIBFLAGS)
build/host/libcore.a: $(LIBSRC:%.c=build/host/libs/%.o)
	@rm -f $@
	ar rcs $@ $^ 2>/dev/null
build/host/libtest: $(TESTSRC:%.c=build/host/libs/%.o) build/host/libcore.a
	$(HOSTCC) $(HOSTFLAGS) -o $@ $^

build/host/libs/%.cpp.o: %.cpp $(GAMEHDR) $(LIBHDR) Makefile
	@mkdir -p $(@D)
	$(HOSTCC)++ $(HOSTFLAGS) $(PHYFLAGS) $(filter-out -std=gnu99,$(LIBFLAGS)) -Isrc/edms -Isrc/edms/models -Isrc/fixpp -c -o $@ $<
build/host/shock: $(GAMESRC:%.c=build/host/libs/%.o) $(PHYSRC:%=build/host/libs/%.o) build/host/libs/src/host/platform.o $(MAKEMUSIC:%.c=build/host/libs/%.o) build/host/libcore.a
	$(HOSTCC)++ $(HOSTFLAGS) -o $@ $^

check060: build/060/smoke.exe build/060/libtest.exe build/060/shock.exe
	python3 tools/check060.py $(OBJDUMP) build/060/smoke.exe
	python3 tools/check060.py $(OBJDUMP) build/060/libtest.exe
	python3 tools/check060.py $(OBJDUMP) build/060/shock.exe
	python3 tools/check_signmask.py build/020 build/060

# Boots an emulated Amiga once for each configuration.
test: all
	python3 tools/smoke_test.py
	python3 tools/libs_test.py
	python3 tools/play_all.py

# Only on the Mac, takes seconds.
hosttest: build/host/libtest build/host/shock
	python3 tools/libs_test.py --host
	python3 tools/monkey.py --first 1 --count 40 --frames 1000

.PHONY: all check060 test hosttest
