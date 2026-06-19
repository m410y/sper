CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -std=c11
TARGET  := sper
SRC     := main.c

# Pull include/link flags from pkg-config when available, otherwise fall back
# to the usual -lSDL2 -lSDL2_image -lm.
PKG_CFLAGS := $(shell pkg-config --cflags sdl2 SDL2_image 2>/dev/null)
PKG_LIBS   := $(shell pkg-config --libs   sdl2 SDL2_image 2>/dev/null)
LIBS       := $(if $(PKG_LIBS),$(PKG_LIBS),-lSDL2 -lSDL2_image) -lm

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(PKG_CFLAGS) -o $@ $< $(LIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: run clean
