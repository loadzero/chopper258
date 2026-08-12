# AGENTS.md

Instructions for anyone — human or agent — working in this repository.

Read [VISION.md](VISION.md) for *what we're building and why*, and
[IMPLEMENTATION_PLAN.md](IMPLEMENTATION_PLAN.md) for *what order*. This file is the operating
manual: how to build it, what not to break, and where the mines are buried.

---

## 1. What this is

`chopper258` is loadzero's C/SDL2 port of **Chopper Commando**, Mark Currie's 1990 DOS game,
originally Turbo Pascal 5. This fork expands it into a roguelike campaign game while preserving
the original's feel, visual identity, and flight model.

- `origin` → `ericlimer/chopper258` (this fork)
- `upstream` → `loadzero/chopper258`

Most of `game/` is **translated Pascal**. It is strange on purpose. Treat it as a specimen, not
as code you inherited from a colleague.

---

## 2. Quickstart for agents

Before you touch anything, in order:

1. **Understand engine reality.** Collision is `getpixel(x,y) > 0` against the framebuffer
   (§6, fact 1). Until the semantic terrain model exists (Phase 3), nothing natively knows
   ground height, landability, or buildability. Read §6 in full — every row has bitten someone.
2. **Find out which phase you are in.** Most of "how to add things" (§8) is a *target* that
   becomes true at a specific phase. Before that phase, content still means editing switch
   statements — don't add to the pile if you can wait.
3. **Protect the replay harness.** If you are asked to refactor `game/` or `base/turbo.c` and
   the harness doesn't exist yet, build it *first* (IMPLEMENTATION_PLAN Phase 0). Once it
   exists, run it before you start and before review (§4).
4. **Author content as data, in the original's voice.** New maps / missions / entities / text
   are JSON in `data/` (I-6). Narrative text keeps the deadpan register (§7) and fits the
   320×200 layout bounds.
5. **Report honestly.** If you didn't run it, say so. If the suite is red, paste the tick (§10).

---

## 3. Build, run, test

```bash
make
```

Binary lands at `bin/chopper258`. Requires SDL2 (Homebrew on macOS, `libsdl2-dev` on Linux).

```bash
./bin/chopper258
```

Optional first argument is the render scale factor (default 3).

**Platforms are macOS and Linux only.** The emscripten web target is dropped — do not
reintroduce it or add build steps that assume it.

**Do not change the build system.** One `Makefile`, `gcc`, no CMake, no Meson, no package
manager. Third-party code is vendored as single-header libraries, license-checked before it
lands. Note the build sets `-DNDEBUG` and `-flto`: `assert()` is compiled out and `logprintf`
is silent in the default build, so never rely on a bare `assert` to enforce an invariant at
runtime.

### Testing

`make test` (replay suite) arrives in Phase 0 of the implementation plan, together with
`make asan` (a sanitizer build *without* `-DNDEBUG`). Until they exist, **there are no tests**
— verify by playing, and say so plainly in your summary rather than implying a change was
verified when it was not.

Once they exist, they are not optional. See §4.

---

## 4. The replay discipline

Once Phase 0 lands, this is the core workflow rule.

The suite compares two independent digests per tick:

- **Sim digest** — gameplay state that decides outcomes. **This must never change during a
  refactor.** If it changes, you changed behavior, whether you meant to or not.
- **Frame digest** — the framebuffer. This *may* be re-baselined when a change is deliberately
  visual (new HUD, new art). Re-baselining requires a stated reason in the commit message.
  Never re-baseline to make a red build green.

The two channels exist for a reason: a framebuffer-only comparison would make the Phase 1 HUD
work impossible to land without discarding the whole suite. The sim channel is the invariant;
the frame channel is the deliberately-movable one.

Rules:

1. Run the suite **before** you start, so you know it was green when you got here.
2. Any change to code under `game/` or `base/turbo.c` runs the suite before review.
3. A sim-digest divergence is a bug report, not an inconvenience. The suite prints the first
   divergent tick — start there.
4. New systems ship with a new golden replay covering them.

---

## 5. Invariants

These override convenience, preference, and cleverness. They come from VISION §4.

**I-1 — Pilot attributes must never touch the flight model.** Anything that changes how the
chopper *feels* belongs to the vehicle. This erodes silently ("veterans get +5% lift") and
breaks muscle memory across the whole campaign. Flight constants live in a vehicle-definition
struct, isolated.

**I-2 — Strict CGA. 320×200, 4 colors. No exceptions.** Ink convention is roughly `1` =
terrain, `2` = accents/text, `3` = structures. **Color cannot carry identity** — with many
entities on screen, enemies are distinguished by silhouette, movement signature, and sound. Any
new entity kind must specify all three.

**I-3 — The game stays playable.** Every commit compiles and runs. No broken windows, no "I'll
fix it in the next commit."

**I-4 — Refactors of ported code must be proven by replay.** A refactor that changes the **sim
digest** of a recorded mission is a regression until proven otherwise. (The frame digest is the
movable channel — see §4. Do not conflate the two: "framebuffer hashes match" is *not* the
invariant, sim-digest stability is.)

**I-5 — Two RNG streams, always separated.** `rng_world` (campaign/worldgen) is seeded and
reproducible. `rng_play` (gameplay) is not. Never share state between them, never call one from
the other's code path.

**I-6 — Content is data, not code.** Maps, missions, enemies, and text are authored as JSON in
`data/`. **If adding content requires editing a switch statement, the system isn't done.**

**I-7 — Terrain damage persistence is optional by construction.** The crater layer must be
disableable without touching anything else, and the save format must be valid with zero
craters. No system may assume craters exist or survive a mission.

---

## 6. Repository map

```
exe/chopper258.c    entry point, main thread: SDL init, then input()/render() forever
base/               the "Turbo Pascal runtime" — the seam between game and host
  turbo.c/.h        graphics primitives, timing, RNG, string/number helpers (~1000 lines)
  render.c          reads the framebuffer, blits via SDL
  input.c           SDL keyboard → BIOS-style 16-slot circular queue with key repeat
  sound.c           single-channel PC speaker synth
  font.c/fontdata.h CGA font (fontdata.h is 29k lines of generated data — never hand-edit)
  regressor.h       OLS regressor for AUDIO CLOCK SYNC. NOT a test harness — a false friend.
  shared.h          FrameBuffer struct + cross-thread entry points
game/               the translated game (headers are #included into chopper2.c, not linked)
  chopper2.c        ~80 globals, main loop, input, collision, screens  (2306 lines)
  terrain.h         18 hardcoded DrawGroundN() functions            → Phase 2 deletes this
  missiona.h        20 mission briefings at literal pixel coords    → Phase 5
  missions.h        MissionResults(), ExtraPoints(), ranks, stats   → Phase 5
  vehicles.h        MissionSet(), Pause() stub, sprite construction → Phase 5
  title.h           title screen, roster, pilots.txt load/save (6 fixed pilot slots)
  mouse.h           mouse input — almost entirely STUBBED (see fact 18); the game is keyboard-only
  bombs.h building.h explode.h people.h
include/base/       generated-looking prototype headers
data/               (Phase 2+) JSON content: maps, missions, entities, text
tests/golden/       (Phase 0+) recorded replays + expected digests
```

> Naming hazard: `base/regressor.h` is a linear regressor for audio-clock alignment (used only
> by `sound.c`), not a regression-test harness. And the project's *internal* name is
> **chopper3** — the comments in `exe/chopper258.c`, `sound.c`, `input.c`, and `render.c` all
> say so — even though the game translation unit is `chopper2.c`. Grepping for "chopper3" or
> for an existing replay harness finds nothing real; Phase 0 builds the first one.

### Threading model

Two threads, and the data race is **deliberate**:

- **Main thread** (`exe/chopper258.c`): SDL, reads `fb` once per frame, pushes keys into the
  input queue.
- **Game thread** (`gamecode()` in `chopper2.c`): the entire game. Writes `fb` unsynchronized.

The original had no vsync, so tearing is accurate. **Do not add a lock around `fb`, and do not
move game logic onto the main thread.** Headless mode (Phase 0) drives `gamecode()` directly
and skips `render_init` / `sound_init`.

---

## 7. Engine facts that will trip you up

Each of these has bitten someone. File references are to current `master`; treat line numbers
as approximate and confirm before you cut.

| # | Fact | Where |
|---|---|---|
| 1 | **Collision is `getpixel(x,y) > 0` against the framebuffer.** Anything drawn is solid. Nothing knows ground height, landability, or buildability. | `chopper2.c` (~586, ~1682) |
| 2 | **Arrays are 1-based** and sized `[1+N]`, a Pascal artifact. Index 0 is usually unused and often uninitialized. | throughout |
| 3 | **`man` tracks the chopper when not ejected**, so screen transitions test `man.x`, not `x`. | `chopper2.c` (~2070, ~833) |
| 4 | **A mission lives in four places**: briefing (`missiona.h`), spawn config (`MissionSet()`), per-screen hooks (`Doscreen()` switch), outcome (`MissionResults()`). Adding one today means editing four switches. | `vehicles.h`, `chopper2.c` (~1016), `missions.h` (~445) |
| 5 | **Only one enemy heli, one cruise missile, one tank, one plane** exist at a time. 25-slot soldier array. Not additive — see Phase 4. | `chopper2.c` (~137–208) |
| 6 | **Wall-clock time decides mission outcomes.** `CalcTime()` diffs real `gettimeofday`-class time; mission 1 gates on `timedif <= 60` (`missions.h` ~482), mission 6 on `CalcDif < 120` (`chopper2.c` ~1665, *not* missions.h). Phase 0 needs a virtual clock. | `chopper2.c` (~1605, ~1665), `missions.h` (~482) |
| 7 | **`delay()` is a real `nanosleep`**, and `BlowUp()` calls `udelay()` *inside* the explosion loop. Sim and presentation are coupled. | `turbo.c` (~155), `explode.h` (~15) |
| 8 | **Input is consumed at arbitrary points per tick** and how much arrives depends on real-time key repeat. Record/replay at the `keypressed()`/`readkey()` call ordinal, never at a timestamp. | `base/input.c`, `turbo.c` (~186) |
| 9 | **Craters store captured pixels**, 200 slots, with a one-past-the-end read at saturation and a small leak per crater. Phase 0 fixes both; Phase 8 deletes the system. | `chopper2.c` (~1898, ~1905, ~340) |
| 10 | **`level` is entangled in four ways**, not just scoring: score multiplier, eject penalty, **enemy fire cadence**, and ammo counts at four sites. | `missions.h` (~1395–1399), `chopper2.c` (~385, ~989, ~1625, ~2049, ~2075) |
| 11 | **`p` is already bound** to `nextpalette()` and `c` to `nextbkcolor()`; `Esc` calls `Shutdown()` immediately. `Pause()` is only reachable after ejecting. | `chopper2.c` (~626, ~680), `vehicles.h` (~128) |
| 12 | **Compile-time caps are baked into array sizes**, and they are two *different* limits: entity population (`Buildingtype[1+12]` = building count, `eheli[1+10]` = enemy-heli count) and screen count / map length (the hole screen index and per-screen tables). Don't conflate them — populations go dynamic with the entity system (Phase 4), screen counts with arbitrary map length (Phase 9). | `chopper2.c` (`Buildingtype` ~61, `eheli` ~137) |
| 13 | **Screens 0, 16, 17 are secret/warp areas** already. Non-linear topology is not a new concept here. | `chopper2.c` (~1013, ~2121) |
| 14 | **`getpic`/`putpic` are XOR-ish sprite blits** on packed 2bpp buffers sized by `imagesize()`. Sprite buffers are `int16_t` arrays sized by eyeball (`heli[40+1]`). | `turbo.c`, `chopper2.c` (~197–214) |
| 15 | **One sound channel.** More entities means sound arbitration, or it gets worse, not better. | `base/sound.c` |
| 16 | **Mission text is at literal pixel coordinates.** Writing anything substantial needs the text layout engine first. | `missiona.h` |
| 17 | **The top-level loop is a clean seam**: `do { Start(); Main(); MissionResults(); Save(); } while(!mainquit)`. The campaign layer wraps it. Don't restructure it. | `chopper2.c` (~2278) |
| 18 | **Mouse input is stubbed** — every button predicate returns `false`, `SetMousePos`/`HideMouse` are no-ops. All UI, including the future campaign hub, must be keyboard-navigated. | `game/mouse.h` |
| 19 | **Only 6 pilots persist**, in a percent-encoded `pilots.txt`. This is the only existing serialization; the campaign save (Phase 6) folds it in. | `title.h` (~153–314) |

---

## 8. Code style

- **New systems: modern C** (C99, as the Makefile already sets: `-std=gnu99`). Named structs, no
  globals, clear ownership, `static` by default.
- **Translated code: modernize only on contact.** Do not do drive-by cleanups of Pascal-isms in
  code you aren't otherwise changing. Every touch is replay risk for zero player value.
- **Match the surrounding code** when editing translated files — including its comment density
  and its bracing. A modern-C island inside `chopper2.c` is harder to read than consistent
  oddness.
- **Keep the original's comments**, including Mark Currie's. They are documentation and they are
  funny.
- No new dependencies without vetting: permissive license, single header, no build change.

### Writing voice

New mission text preserves the original's **deadpan humor**. It is AI-drafted and
human-approved. The register is the one in the default roster ("The Rookie", "Use arrow keys",
"F1 = Make new") and the existing briefings — matter-of-fact about absurd stakes. Read
`missiona.h` and `missions.h` before writing any; the register is specific and easy to miss.
See IMPLEMENTATION_PLAN §5 for the AI-draft → validate → human-approve pipeline.

---

## 9. How to add things

Targets, not current reality — most of these become true at the phase noted.

**A screen** (Phase 2+): add an entry to `data/maps/<map>.json` with its terrain op list,
building slots, landing pads, and links. Zero C changes.

**A mission** (Phase 5+): one JSON file — `verb`, `briefing`, `spawns`, `triggers`, `outcomes`,
`advisory_difficulty`, `reward`. Zero C changes.

**A mission verb** (Phase 5+): this *is* a C change — a new template kind. Everything that
parameterises over screens/targets/text stays data. Adding a predicate or effect to the trigger
language needs review; the vocabulary is deliberately small and the answer is usually "make it a
verb instead."

**An enemy** (Phase 4+): a definition in `data/entities/` plus an AI function registered by
name. The definition must state silhouette, movement signature, and sound identity (I-2).

**A building** (Phase 8+): a definition with its function (reveal / spawn / repair / …), draw op
list, damage states, and rebuild cost.

**Before Phase 2, none of this is true** and content means editing switch statements. That is
the problem the plan exists to fix — don't add to the pile if you can wait for the phase.

---

## 10. Don't

- Add a fifth color, change the resolution, or use color to distinguish entities. (I-2)
- Let a pilot stat reach the flight integration path. (I-1)
- Share RNG state between campaign and gameplay. (I-5)
- Add content to a switch statement once the data path exists. (I-6)
- Assume craters exist, or that they survive a mission. (I-7)
- Re-baseline a frame digest to turn a build green, or treat "framebuffer match" as I-4.
- Add a lock around the framebuffer, or move game logic to the main thread.
- Assume a mouse cursor — the game is keyboard-only (fact 18).
- Change the build system, add a package manager, or restore the emscripten target.
- Hand-edit `base/fontdata.h`.
- Restructure the `Start()/Main()/MissionResults()/Save()` loop.
- Refactor translated code you aren't otherwise touching.
- Stack screens vertically. Explicitly rejected — it breaks the "fly freely to the top of the
  sky" feel, which is load-bearing.

---

## 11. Reporting your work

- If you didn't run it, say you didn't run it.
- If the suite is red, paste the failing tick and the digest diff.
- If you skipped part of a task, say which part and why — scaling work down is the maintainer's
  call.
- If you changed behavior deliberately, say so in the commit and name the digest you
  re-baselined.
