# GLITCH-POP — RG 40XXV (aarch64 Linux) et bureau (macOS / Linux)
CC      ?= cc
CFLAGS  ?= -O3 -fno-math-errno
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable $(shell sdl2-config --cflags)
LIBS     = $(shell sdl2-config --libs) -lm -lpthread $(EXTRA_LIBS)
SRC      = src/main.c src/engine.c src/synth.c src/gfx.c src/midi.c
OUT      = build/stutter
all: $(OUT)
$(OUT): $(SRC) src/st.h src/font.h src/midi.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LIBS)
test: $(OUT)
	$(OUT) --render build/test.wav --secs 24
shot: $(OUT)
	$(OUT) --shot build/shot.bmp && sips -s format png build/shot.bmp --out build/shot.png >/dev/null
arm64:
	@mkdir -p build-arm64
	tar c src Makefile | docker run -i --rm --platform linux/arm64 debian:bookworm-slim sh -c "mkdir /w && cd /w && tar x && apt-get update -qq && apt-get install -y -qq build-essential libsdl2-dev libasound2-dev >/dev/null && CFLAGS='-O3 -fno-math-errno -DHAVE_ALSA' make EXTRA_LIBS=-lasound OUT=build/stutter >&2 && tar c -C build stutter" | tar x -C build-arm64
clean:
	rm -rf build build-arm64
