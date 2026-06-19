# SPer

A small **minesweeper** written in C with [SDL2](https://www.libsdl.org/).
The whole game lives in a single `main.c`; tiles are drawn from `sprites.png`
(a 4×4 sprite sheet of 32×32 tiles).

```
\   ^__^
 \  (oo)\_______
    (__)\       )\/\
        ||----w |
        ||     ||
```

## Build

Requires `SDL2` and `SDL2_image` development packages.

```sh
# Debian/Ubuntu:  sudo apt install libsdl2-dev libsdl2-image-dev
# Fedora:         sudo dnf install SDL2-devel SDL2_image-devel
# Arch:           sudo pacman -S sdl2 sdl2_image
# macOS (brew):   brew install sdl2 sdl2_image

make
./sper
```

Run the binary from the directory that contains `sprites.png`.

## Command-line options

```
-w, --width=NUM     minefield width        (default 8)
-h, --height=NUM    minefield height       (default 8)
-m, --mines=NUM     number of mines        (default 10)
-s, --safe=DIST     safe radius around the first click (default 2)
-l, --level=NAME    preset: beginner | intermediate | expert
```

Examples:

```sh
./sper --level expert
./sper -w 16 -h 16 -m 40 -s 1.5
```

## How to play

- **Left click** — open a tile. The very first click is always safe: mines are
  generated only after it, leaving a clear circle of radius `--safe` around it.
- **Right click** — cycle a covered tile through *flag → question mark → covered*.
  Right-clicking an already-opened number performs a **chord**: if you have placed
  exactly the right number of flags around it, the remaining neighbours open; if
  the covered neighbours exactly equal the number, they all get flagged.
- You **win** by either flagging every mine **or** uncovering every safe tile.
- You **lose** by opening a mine.

### Keyboard

| Key | Action |
|-----|--------|
| `R` | restart |
| `C` | change settings in the terminal, then restart |
| `P` | print game stats (size, mine density, elapsed time) |
| `M` | print remaining mine flags |
| `H` | print the key list |
| `Esc` | quit |

The window title shows the live mine counter and timer.

## How it works

Each cell is a single byte that encodes **content** and **state** at once:

- `value % 10` → content: `0–8` = adjacent mine count, `9` = mine
- `value / 10` → state: `0` open, `1` covered, `2` flag, `3` question

Flood-fill (`openTile`) opens connected empty regions, and a hidden border
("supField") avoids bounds checks while counting neighbouring mines.
