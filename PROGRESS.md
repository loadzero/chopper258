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
- [~] **Phase 1 — Pause / HUD / text engine** — text engine + pause/abort (Esc) + key rebind done; HUD + briefing retrofit pending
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
- [ ] 5. Expanded HUD — objective progress, all three ammo types, damage/health, pilot condition. **Deliberate frame-digest change → re-baseline once with a stated reason.**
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

**Remaining Phase 1 code work, in suggested order:**
1. **Expanded HUD** (item 5). Today: `AMMO`, `CHOPPER:`, `MAN:`. Target: objective
   progress, all three ammo types (`ammo`/`ammo2`/`ammo3`), damage/health, pilot condition.
   Deliberate frame-digest change → re-baseline all 4 frame digests once, with the HUD named
   in the commit, and **verify the sim column is byte-identical** before/after (the sim is the
   invariant; only frame moves). 320×200, 4 colors, don't eat the playfield.
2. Retrofit `Wait()` + one briefing onto `text_box` (also a frame re-baseline).

**How to re-baseline a frame digest (for the HUD work):** with the new code built,
`rm tests/golden/NAME.digest` then `./bin/chopper258 --headless --replay
tests/golden/NAME.rec` (replay bootstraps a fresh `.digest` when none exists). Before
trusting it, diff old vs new and confirm **column 2 (sim) is unchanged** — only column 3
(frame) may differ. Never regenerate to paper over a *sim* divergence.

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
