$(shell mkdir -p bin/game bin/base bin/exe)

all: bin/chopper258
	
clean:
	rm -rf bin

UNAME := $(shell uname -s)

ifeq ($(UNAME),Darwin)
	IFLAGS := -I . $(shell sdl2-config --cflags)
	CFLAGS := -Wno-format -fsanitize=float-divide-by-zero -g -flto -DNDEBUG -fno-strict-aliasing -std=gnu99 $(IFLAGS)
	LDFLAGS := $(shell sdl2-config --libs)
else
	IFLAGS := -I . -I /usr/include/SDL2
	CFLAGS := -rdynamic -g -flto -DNDEBUG -fno-strict-aliasing -O1 -std=gnu99 $(IFLAGS)
	LDFLAGS := -lSDL2 -lpthread -lm
endif
	
bin/%.c.o: %.c Makefile
	gcc $(CFLAGS) -c $< -o $@

bin/base/font.c.o: base/font.c base/font.h base/fontdata.h
bin/base/render.c.o: base/render.c include/base/render_proto.h base/render.h base/shared.h base/sdl.h 
bin/base/sound.c.o: base/sound.c include/base/sound_proto.h base/sound.h base/sdl.h
bin/base/input.c.o: base/input.c include/base/input_proto.h base/input.h base/sdl.h
bin/base/turbo.c.o: base/turbo.c include/base/turbo_proto.h base/shared.h base/turbo.h base/font.h base/harness.h
bin/base/harness.c.o: base/harness.c base/harness.h base/shared.h
bin/base/textbox.c.o: base/textbox.c base/textbox.h base/turbo.h base/font.h
bin/game/chopper2.c.o: game/chopper2.c base/turbo.h game/mouse.h game/vehicles.h \
	 game/people.h game/bombs.h game/building.h game/explode.h \
	 game/missiona.h game/title.h game/terrain.h game/missions.h \
	 game/harness_state.h base/harness.h
bin/exe/chopper258.c.o: exe/chopper258.c base/shared.h base/sdl.h base/harness.h base/turbo.h

bin/chopper258: bin/exe/chopper258.c.o \
	            bin/base/input.c.o \
	            bin/base/sound.c.o \
	            bin/base/render.c.o \
		        bin/game/chopper2.c.o \
			    bin/base/turbo.c.o \
			    bin/base/harness.c.o \
			    bin/base/textbox.c.o \
				bin/base/font.c.o
	gcc $(CFLAGS) $^ -o $@ $(LDFLAGS)

# ---------------------------------------------------------------------------
# Phase 0 replay harness targets.
#
#   make test   -- build, then replay every tests/golden/*.rec headless and
#                  diff both digest channels. Non-zero on any divergence.
#   make asan   -- build a sanitizer variant WITHOUT -DNDEBUG (F-7) and run the
#                  same golden suite under AddressSanitizer + UBSan.
# ---------------------------------------------------------------------------
.PHONY: all clean test asan record test-text

SRCS := exe/chopper258.c base/input.c base/sound.c base/render.c \
        game/chopper2.c base/turbo.c base/harness.c base/textbox.c base/font.c

ASAN_BIN   := bin/chopper258-asan
ASAN_FLAGS := -Wno-format -g -O1 -fno-strict-aliasing -std=gnu99 \
              -fno-omit-frame-pointer -fsanitize=address,undefined

test: all
	@BIN=./bin/chopper258 bash tests/run.sh

$(ASAN_BIN): $(SRCS) Makefile
	gcc $(ASAN_FLAGS) $(IFLAGS) $(SRCS) -o $(ASAN_BIN) $(LDFLAGS)

asan: $(ASAN_BIN)
	@BIN=$(ASAN_BIN) bash tests/run.sh

# Record a golden by playing the game. Usage:
#   make record REC=tests/golden/mission1.rec
# Play the mission to its end, then quit with Q/Esc; the .rec and .digest are
# written on exit. See tests/README.md.
record: all
	@test -n "$(REC)" || { echo "usage: make record REC=tests/golden/<name>.rec [SEED=n]"; exit 2; }
	@./bin/chopper258 --record "$(REC)" $(if $(SEED),--seed $(SEED),) || true

# Unit-test the text layout engine against the real font data, headless (no SDL).
test-text:
	gcc -DNDEBUG -Wno-format -std=gnu99 -I . base/textbox.c base/font.c tests/text_selftest.c -o bin/text_selftest
	./bin/text_selftest
