# Running chopper258 on macOS

These are the steps to build and run `chopper258` on a Mac (Apple Silicon or Intel).
The project links against **SDL2**, which you install with Homebrew.

## 1. Prerequisites

### Xcode command line tools (compiler + `make`)

```sh
xcode-select --install
```

(If they're already installed this is a no-op.)

### Homebrew

If you don't have it, install from <https://brew.sh>:

```sh
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
```

### SDL2

```sh
brew install sdl2
```

This installs SDL2 and, importantly, the `sdl2-config` helper that the
Makefile uses to find SDL2's headers and libraries:

- **Apple Silicon:** `/opt/homebrew/...`
- **Intel:** `/usr/local/...`

You can confirm it's installed with:

```sh
sdl2-config --version    # prints e.g. 2.32.10
```

## 2. Build

From the project root:

```sh
make
```

The build is configured (see the `Darwin` branch of the `Makefile`) to call
`sdl2-config` for the correct include/lib paths, so it works regardless of
where Homebrew put SDL2.

> **Note:** `make` needs `sdl2-config` to be on your `PATH`. A normal Terminal
> with Homebrew set up will have it. If you ever see
> `sdl2-config: command not found`, your Homebrew `bin` directory isn't on the
> `PATH`; fix it with (Apple Silicon):
>
> ```sh
> export PATH=/opt/homebrew/bin:$PATH
> ```
>
> (Use `/usr/local/bin` on Intel.) Add that line to your `~/.zshrc` to make it
> permanent.

The binary is produced at `bin/chopper258`.

To rebuild from scratch:

```sh
make clean && make
```

## 3. Run

```sh
./bin/chopper258
```

The default window scale is 3x. To pick a different scale (e.g. 2x):

```sh
./bin/chopper258 2
```

## 4. Playing

From the title screen:

- **S** — Start (choose a pilot and difficulty)
- **I** — Instructions
- **O** — Other info / credits
- **P** — Practice mission
- **Q** — Quit

In-game controls are listed under **I)nstructions**. A few notes specific to
playing on a Mac keyboard:

- **Capital letters** when naming a pilot: hold **Shift** (Caps Lock also works).
- **Esc** returns to the main menu (use **Q** on the menu to quit the game).
- **Throwing grenades after ejecting:** the numpad `7` and `9` keys throw
  grenades left/right (and `8`/`4`/`6` move the pilot). On a laptop with no
  numpad, the **number-row `7` and `9`** do the same thing. (Home / Page Up
  still work too, if your keyboard has them.)

## 5. Save data

Pilots are saved to a plain-text `pilots.txt` file in the directory you run the
game from. It's created on first save; delete it to reset the roster.

## Troubleshooting

| Symptom | Fix |
|---|---|
| `sdl2-config: command not found` during `make` | Add Homebrew's bin to `PATH` (see the note in step 2), then `make clean && make`. |
| `make` can't find `SDL.h` / link errors for SDL | Make sure `brew install sdl2` succeeded: `sdl2-config --cflags --libs`. |
| Linker error mentioning `SDL2.framework` | You have an old build cached; run `make clean` then `make`. The Makefile no longer uses the `.framework`. |
| No window appears | Run from a normal Terminal session (not over plain SSH without a display). |
