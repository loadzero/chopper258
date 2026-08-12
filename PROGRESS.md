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
- [~] **Phase 1 — Pause / HUD / text engine** — text engine done; pause + HUD pending goldens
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
- [~] 7. Record goldens — **1 of ~23 done** (`practice.rec`); missions in progress by the user
- [x] 8. `make test` and `make asan` (sanitizer build without `-DNDEBUG`)

**Exit criteria status**

- [x] `make test` replays goldens on both channels, exits non-zero on divergence with the first divergent tick (verified by tampering a digest → `DIVERGENCE at tick N`, exit 1)
- [x] `make asan && make test` clean (verified on `practice.rec`, 935 ticks)
- [x] Record→replay determinism confirmed end-to-end: paced record replays bit-identically under the virtual clock (`practice.rec`)
- [ ] The literal "delete a line from `MoveHeli()` → suite fails with a tick" check has not been run as such; the comparator itself is proven via the digest-tamper test. Nice-to-have, not blocking.
- [ ] Full 23-golden set (blocked only on play time)

### Phase 1 detail

- [x] 4. Text layout engine — `base/textbox.{c,h}`, `make test-text` (15 assertions). New code, no replay risk.
- [ ] 1. Key rebind (F-5) — move `p`/`c` palette debug toggles behind `--debug`, give `p` and (no-longer-fatal) `Esc` to pause. **Touches ported `Input()` — do with mission goldens present.**
- [ ] 2. Pause menu — fill the `Pause()` stub (`game/vehicles.h`), freeze sim (virtual clock stop), Resume/Settings/Abort, keyboard-navigated.
- [ ] 3. Abort semantics — abort-from-pause == destruction, through the existing outcome path.
- [ ] 5. Expanded HUD — objective progress, all three ammo types, damage/health, pilot condition. **Deliberate frame-digest change → re-baseline once with a stated reason.**
- [ ] Retrofit `Wait()` + one briefing onto `text_box` as proof (also a frame-digest re-baseline).

---

## What to do next (you)

Record three **mission** goldens so the pause/HUD work has real coverage (the
practice golden doesn't exercise the mission / results / enemy-heli paths). Pick
difficulty and seed from the table in [tests/README.md](tests/README.md); these
three cover the important paths:

```bash
make record REC=tests/golden/mission1.rec SEED=2
```
Press **2** (difficulty), **Space** past the briefing, fly, land or crash to end. Timed mission — exercises `CalcTime`.

```bash
make record REC=tests/golden/mission3.rec SEED=2
```
Press **1** (difficulty). Has the **enemy helicopter**.

```bash
make record REC=tests/golden/mission8.rec SEED=9
```
Press **3** (difficulty). Has the **capsule / step** logic.

For each: after the mission ends and the results show, you land back on the
roster/title screen — press **Q** or **Esc** there to finish and save. Then:

```bash
make test
```

Expect all four goldens `PASS`. If any **FAIL** with a divergence tick, that means
a nondeterminism source slipped through — stop and hand the tick to the next
session rather than recording more.

(Optional, anytime: fill in the rest of the 20 + the 0/16/17 warp screens using
the same table. More goldens = more refactor safety later.)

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

## Command reference

```bash
make                 # build bin/chopper258
make test            # replay all tests/golden/*.rec, diff both digest channels
make asan            # sanitizer build (no -DNDEBUG) + run the golden suite under it
make test-text       # unit-test the text engine against real font data (headless)
make record REC=tests/golden/NAME.rec [SEED=n]   # play + record a golden
./bin/chopper258 --headless --replay tests/golden/NAME.rec   # replay one golden
./bin/chopper258                                 # play normally (paced, no recording)
```

## For a fresh agent session

1. Read VISION.md, IMPLEMENTATION_PLAN.md, AGENTS.md, this file.
2. `git checkout phase-0-replay-harness` and run the sanity check above.
3. The safe next code task is **Phase 1 pause menu + HUD + key rebind**, but only
   once the mission goldens exist (they gate the "sim digest unchanged" check).
   Until then, everything is proven and green — don't refactor ported code
   without goldens covering it (I-4).
