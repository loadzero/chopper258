# Progress & handoff

Live status for the Chopper Commando expansion. Read this first, then
[IMPLEMENTATION_PLAN.md](IMPLEMENTATION_PLAN.md) for the full phase detail and
[AGENTS.md](AGENTS.md) for the operating rules.

**Branch:** `phase-0-replay-harness` (not yet merged to `master`).
**Sanity check on resume:**

```bash
make && make test && make test-text
```

All three should be green. `make test` currently verifies one golden
(`practice.rec`). Then continue from **What to do next**.

---

## Phase checklist

- [~] **Phase 0 — Prove-it infrastructure** — harness done and proven; golden set in progress
- [~] **Phase 1 — Pause / HUD / text engine** — text engine + pause/abort (Esc) + key rebind + top-bar HUD done; **goldens need re-recording** (HUD ceiling clamps changed the sim), then briefing retrofit
- [ ] Phase 2 — Terrain as data
- [ ] Phase 3 — Semantic terrain model
- [ ] Phase 4 — Entity system
- [ ] Phase 5 — Missions as data → templates
- [ ] Phase 6 — Campaign state + serialization
- [ ] Phase 7 — Campaign layer
- [ ] Phase 8 — Living world
- [ ] Phase 9 — Expansion & content scale
- [ ] Phase 10 — Procedural terrain & endless

### Phase 0 detail

- [x] 1. Virtual clock (F-2) — `delay`/`udelay`/`gettime` route through the sim clock (`base/turbo.c`, `base/harness.c`)
- [x] 2. Input record/replay shim by call ordinal (F-3) — `keypressed`/`readkey` in `base/turbo.c`
- [x] 3. RNG split (I-5) — `world_random`/`play_random`; `randomize()` neutered; 3 sites moved to world stream
- [x] 4. Headless mode — `--headless --replay`, drives `gamecode` on the main thread
- [x] 5. Two-channel digest — sim (`game/harness_state.h`) + frame (`base/harness.c`), one per Main() tick + one after `CalcTime`
- [x] 6. Fix F-4 — crater OOB read + per-crater stub leak (`game/chopper2.c`)
- [~] 7. Record goldens — **4 of ~23 done** (`practice`, `mission1`, `mission3`, `mission8`); these cover the key paths (timed/`CalcTime`, enemy heli, capsule/`step`, results). The rest are optional-but-welcome.
- [x] 8. `make test` and `make asan` (sanitizer build without `-DNDEBUG`)

**Exit criteria status**

- [x] `make test` replays goldens on both channels, exits non-zero on divergence with the first divergent tick (verified by tampering a digest → `DIVERGENCE at tick N`, exit 1)
- [x] `make asan && make test` clean (verified on `practice.rec`, 935 ticks)
- [x] Record→replay determinism confirmed end-to-end: paced record replays bit-identically under the virtual clock (`practice.rec`)
- [ ] The literal "delete a line from `MoveHeli()` → suite fails with a tick" check has not been run as such; the comparator itself is proven via the digest-tamper test. Nice-to-have, not blocking.
- [ ] Full 23-golden set (blocked only on play time)

### Phase 1 detail

- [x] 4. Text layout engine — `base/textbox.{c,h}`, `make test-text` (15 assertions). New code, no replay risk.
- [x] 1. Key rebind (F-5) — **Esc rebound to pause** in `Input()`/`Input2()`/`ManCheck()`
  (was `Shutdown()`); the no-op `p`/`P`→`Pause()` in `Input2`/`ManCheck` was removed
  (80==`P`==down-arrow collision, and it fell through to a no-op anyway → replay-safe).
  Quitting the game is still `Esc`/`Q` at the roster (`title.h`, unchanged) — reached now
  via **Abort**. `p`=`nextpalette`/`c`=`nextbkcolor` in `Input()` are now gated behind a new
  `--debug` harness flag. **This needed NO re-baseline:** `practice.rec`'s one `p` (rk idx 8)
  is consumed by the roster/briefing, which ignore it — it never reached the gameplay palette
  toggle, so gating it is a bit-identical no-op on both channels for all 4 goldens (verified).
  Pause is bound to **Esc only**, not `p`: `P`==80==down-arrow, and a hypothetical gameplay
  `p` in a future recording should mean palette-under-debug, not pause.
- [x] 2. Pause menu — `Pause()` filled in (`game/vehicles.h`). Freezes the sim by calling **no**
  `delay()`/`udelay()` (virtual clock does not advance → mission timing unperturbed) and
  busy-waiting on `keypressed()` like `Roster()`. Overlay saved/restored via new
  `screen_save()`/`screen_restore()` (`base/turbo.c`) so Resume returns to the exact
  mid-mission frame. Options: **Resume** / **Abort Sortie**, arrow+Enter navigated, Esc=Resume.
  (Settings deferred — no settings to expose yet.)
- [x] 3. Abort semantics — Abort == destruction: `status = -7`, `Crash()` (in-cockpit) or
  `man.cond = 0` (ejected), `quit = true`, flowing out through the existing `MissionResults`
  path. Not a parallel outcome.
- [~] 5. Expanded HUD — **munitions readout added in a new reserved TOP bar.** Shows
  `MISSILES:NN   NUKES:NN` (`ammo2`/`ammo3`) at row 2 (`DrawTopHud()`, drawn every tick in
  `Main()`). Bombs/chopper/pilot stay on the (deliberately terrain-like) bottom strip, untouched.
  **Why the top, not the bottom:** collision is `getpixel()` on the framebuffer (fact 1), so the
  bottom HUD text literally *is* terrain — the chopper rests on it. Expanding the bottom strip
  perturbs the sim on any golden whose entities touch the new cells (measured: mission8 +381 via
  left cells, practice +625 via col37). The **top two rows (y0-15) are unreachable** once every
  flier is clamped to `y >= 16`, so a HUD there is collision-free by construction and imposes
  **no level-gen constraint** (the reservation is entity-side, not terrain-side). See learning 13.
  **Ceiling clamps added** (all `y >= 16` now): chopper (was 15), man, enemy heli, soldiers (all
  were 15), **plane** and **cruise** (had NO ceiling — the plane climbing into a top HUD and
  bouncing on it as terrain is what sent a test mission8 into a 359k-tick runaway; now bounded).
  Bombs fired straight up can still detonate on the bar — benign, deterministic, and color-3 so
  never crater-captured. **Requires a one-time re-record of all 4 goldens** (the clamps change the
  sim); until then `make test` is red *by design*. See "Re-recording the goldens" below.
- [ ] Retrofit `Wait()` + one briefing onto `text_box` as proof (also a frame-digest re-baseline).

---

## What to do next

**Pause + abort landed (Esc), proven non-regressive.** All 4 goldens still pass
**bit-identical on BOTH channels** — no re-baseline. That is the strongest evidence
the Esc→Pause rebind changed no recorded behavior (the goldens never press mid-mission
Esc; their only `27`/`q` is the roster quit in `title.h`, untouched).

**Caveat (honest):** because no golden presses mid-mission Esc, **the pause/abort path
itself is not exercised by replay** — it is covered by build + asan + code review only.
A **pause-covering golden is a required follow-up** and needs a real play session
(record a mission, press Esc, navigate Resume and Abort). See the recording flow below.
Until then, do not assume replay guards the pause code.

**The immediate task is re-recording the goldens** (see next section) — the top-bar HUD +
ceiling clamps changed the sim, so `make test` is red until fresh recordings exist. This is
the ONE case where the goldens legitimately change: a deliberate gameplay change (the `y>=16`
ceiling), not a refactor. Do NOT try to re-baseline the sim digests to make it green — record
new play instead.

**Then, remaining Phase 1 code work:**
1. Retrofit `Wait()` + one briefing onto `text_box` (a frame-only re-baseline this time).
2. (Optional) more top-bar HUD: damage/health, objective progress once missions are data (P5).

---

## Re-recording the goldens (required — do this next)

The top-bar HUD ships with `y>=16` ceiling clamps on every flier (chopper/man/enemy-heli/
soldiers/plane/cruise). That is a real, intended gameplay change, so the 4 existing recordings
are stale and must be re-played. Seeds still pick the same missions (clamps don't touch
`rng_world`), so the mission→(difficulty, seed) table in [tests/README.md](tests/README.md)
still applies.

For each of `practice`, `mission1`, `mission3`, `mission8` (and any new ones):

```bash
make record REC=tests/golden/NAME.rec SEED=n
# then play: pick an ALIVE pilot, Space past briefing, play to an ending,
# then Esc→Abort or fly home, and Q/Esc at the roster to finish.
```

After recording all four, `make test` should be green again. **This is also the moment to
record a pause-covering golden** (press Esc mid-mission, exercise Resume and Abort) — it closes
the pre-existing gap that the pause/abort path is unverified by replay.

Tip: `bin/chopper258` (no args) plays normally; run `--debug` to get the palette keys back.

**Optional (you, anytime):** record more goldens for deeper coverage — the rest
of the 20 missions plus the 0/16/17 warp screens, using the table in
[tests/README.md](tests/README.md). More goldens = more refactor safety later,
but it is not a prerequisite for Phase 1.

If any `make test` ever **FAILs** with a divergence tick after a change, that is a
real regression — start at the printed tick.

### Recording flow (for reference)

`make record REC=tests/golden/NAME.rec SEED=n`, then in-game: pick a pilot in the
roster (the recording uses a fixed default roster now — pick any **alive** one),
**Space** past the briefing, play to an ending, then **Q**/**Esc** at the
roster/title to finish. The mission→(difficulty keys, SEED) table is in
[tests/README.md](tests/README.md). Note there are **two** difficulty prompts for
a mission: `SelectDifficulty` (1–3) then `SELECT MISSION` (1–4).

---

## Learnings & gotchas (discovered this session)

Things that are non-obvious and already bit us once:

1. **`gettime()` now reads the virtual clock in *every* mode** (not just replay).
   Deliberate: mission duration / `CalcDif` is now sum-of-nominal-delays, not wall
   time, so it's reproducible. Minor observable change to normal play.
2. **`Shutdown()` was a bare `exit(1)`** and every recording ends with the player
   quitting (Esc/Q → `Shutdown`). It now calls `harness_finish()` first so a
   headless replay exits with its real pass/fail status. `mainquit` is dead code —
   the only way out of the top loop is `Shutdown`.
3. **`Roster()` (pilot select) busy-waits on `keypressed()` with no `delay()`.**
   Recordings show huge `kp_calls` counts (100k+) whenever the player sits on that
   screen. This is faithful original behavior, **not** a bug or a runaway.
4. **Every mission (including practice) dumps you back into `Roster` next loop.**
   `ResetVars()` sets `free_ = false`, and the second `TitleScreen()` call skips
   its menu (`firstgo == 13`) but still runs `Roster`. So recordings naturally end
   at the pilot-select screen — quit there with Esc/Q. **Quit in-game, never by
   closing the SDL window** (window close = `SDL_QUIT` → exit on the main thread →
   possibly truncated recording).
5. **Mission selection is seedable.** You choose difficulty 1–4, then `rng_world`
   picks one of that bucket's five. It's the first RNG draw, so `--seed` fully
   determines it (table in `tests/README.md`).
6. **Gameplay has no RNG.** All three `random_int` sites were campaign/selection
   (world stream). `rng_play` is seeded and ready but currently unused by ported
   code — that's expected, not an omission.
7. **RNG implementation changed** (`rand()` → xorshift64), so generated values
   differ from upstream `master`. Fine — `master` was `time()`-seeded and
   non-reproducible anyway.
8. **The sim digest must never hash a pointer.** `hole.image[]` holds per-process
   `malloc` addresses; only crater geometry is hashed (`game/harness_state.h`).
9. **macOS ASan has no leak detection** — don't pass `ASAN_OPTIONS=detect_leaks=1`
   (it aborts). `make asan` is configured correctly.
10. **`pilots.txt` was uncaptured external state** (roster save). `Roster()` only
    exits on Enter when the chosen pilot is `"alive"`, and every recording
    rewrites the file via `Save()`, so a mission recorded against one roster
    couldn't replay against a later one — `Roster` spun forever and the replay
    exhausted its input before Main (`replayed 0 ticks`). Fixed by routing the
    roster read/write through `harness_fopen_input/output`: record and replay use
    the built-in **default roster** and never persist (`/dev/null`); normal play
    is untouched. **Lesson: any file/network/env the sim reads is external state
    the harness must control — audit for more before trusting a new golden path.**
    (`pilots.txt` is now gitignored.)
11. **Pause must freeze the *virtual* clock, not just the render.** The digest is one
    tick per `Main()` loop; `Pause()` runs mid-tick and emits no ticks, so it is invisible
    to the sim trail *as long as it advances no game state*. The trap is the clock:
    `gettime()`/`CalcTime()` derive mission pass/fail from summed `delay()` time (learning 1),
    so a pause loop that calls `delay()` would silently change outcomes. `Pause()` therefore
    uses **zero** `delay()`/`udelay()` and busy-waits on `keypressed()` like `Roster()` does.
    On resume it restores the framebuffer (`screen_save`/`screen_restore`) because terrain is
    only redrawn on screen change — a paused overlay would otherwise leave a hole.
12. **`P` (ASCII 80) == the down-arrow scancode.** In `Input()` 80 is handled as `'2'/80`
    (down) before any `'P'`; in `Input2()`/`ManCheck()` there was no down case, so 80 fell
    into `case 'p':case 'P'`. That made "down while parachuting" secretly open the (no-op)
    pause. Don't bind anything meaningful to `p`/`P` in the post-eject handlers — pause is on
    **Esc**. (This is also why `p`≠pause: `practice.rec` records a legacy `p`=palette press.)
13. **HUD text IS terrain — so a HUD's home is a design decision, not a cosmetic one.**
    Because collision is `getpixel()>0` on the framebuffer (fact 1) and `write_str` stamps
    color-3 glyphs (and blanks each cell to 0 first), any HUD text is solid, collidable, and
    even bomb-erasable (but never crater-captured — `RememberHole` is gated on color **1**).
    The bottom strip works only because the goldens baked in the original readout's *exact*,
    ammo-digit-dependent footprint; widening it perturbs the sim (mission8/practice measurably).
    The fix that keeps this charm *and* removes the constraint: put expanded HUD in the **top
    two rows (y0-15)** and clamp every flier to `y>=16` so nothing can reach it. Then the HUD is
    collision-free by construction and the reservation lives on the *entities*, not the terrain,
    so no map (hand-authored or procedural, P2/P10) ever has to keep ground under the HUD. The
    plane and cruise previously had **no** ceiling — an unclamped plane bouncing on a top HUD
    (treating it as terrain) is a runaway (a test mission8 ran to 359k ticks). See item 5.

## Command reference

```bash
make                 # build bin/chopper258
make test            # replay all tests/golden/*.rec, diff both digest channels
make asan            # sanitizer build (no -DNDEBUG) + run the golden suite under it
make test-text       # unit-test the text engine against real font data (headless)
make record REC=tests/golden/NAME.rec [SEED=n]   # play + record a golden
./bin/chopper258 --headless --replay tests/golden/NAME.rec   # replay one golden
./bin/chopper258                                 # play normally (paced, no recording)
./bin/chopper258 --debug                         # play with dev toggles (p=palette, c=bkcolor)
```

In-mission keys now: **Esc** = pause (Resume / Abort Sortie); **Abort** ends the sortie as
a full loss through `MissionResults`. Quitting the whole game is still Esc/Q at the roster.

## For a fresh agent session

1. Read VISION.md, IMPLEMENTATION_PLAN.md, AGENTS.md, this file.
2. `git checkout phase-0-replay-harness` and run the sanity check above.
3. The safe next code task is **Phase 1 pause menu + HUD + key rebind**, but only
   once the mission goldens exist (they gate the "sim digest unchanged" check).
   Until then, everything is proven and green — don't refactor ported code
   without goldens covering it (I-4).
