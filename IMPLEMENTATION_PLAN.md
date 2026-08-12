# Chopper Commando — Implementation Plan

Derived from [VISION.md](VISION.md). VISION states *what* and *why*; this states *in what
order*, *proven how*, and *done when*. The operating rules for doing the work live in
[AGENTS.md](AGENTS.md).
---

## 0. How to read this plan

The plan works at two zoom levels. Read the **Movements** for the story; execute the
**Phases**.

- **Five Movements** give the narrative arc — the shape a newcomer or stakeholder should
  carry in their head.
- **Eleven Phases (0–10)** are the execution units. Each is independently shippable, ends
  with `make test` green and the game playable, and carries at least one thing a player would
  notice.

The two views are the same plan. The Movements are where this project is going; the Phases
are how you get there without a broken build in between.

Every phase has five fields:

| Field | Meaning |
|---|---|
| **Goal** | The one-sentence outcome. |
| **Why here** | The dependency or sequencing argument for this slot specifically. |
| **Work** | Ordered work items. |
| **Player-visible deliverable** | What a player would notice. VISION §7 requires that this is never "nothing" for long. |
| **Exit criteria** | Objective, checkable. No phase ends on vibes. |

Two rules apply to the plan as a whole:

- **Every phase ends with `make test` green and the game playable** (I-3, I-4).
- **No phase may introduce content in a switch statement** (I-6). If a phase needs new content
  to demo itself, that content goes in `data/`.

---

## 1. The five movements

```
Movement I    — Foundation & Quick Wins        Phases 0–1
Movement II   — Engine Modernization            Phases 2–5
Movement III  — The Campaign Emerges            Phases 6–7
Movement IV   — A Living World                  Phase 8
Movement V    — Expansion & the Infinite Game   Phases 9–10
```

| Movement | Phases | What changes | Felt by the player as |
|---|---|---|---|
| **I — Foundation & Quick Wins** | 0, 1 | Replay harness + virtual clock + RNG split; then pause, HUD, text engine. | "It pauses now, and the HUD actually tells me things." |
| **II — Engine Modernization** | 2, 3, 4, 5 | Terrain → data; a semantic terrain model; a real entity system; missions → data → templates. | New screens, weather, more than one enemy at a time, new missions on the old map. |
| **III — The Campaign Emerges** | 6, 7 | Campaign state as a struct that persists; the command hub, economy, mortal-pilot roster. | "This is a campaign now, not a score attack." |
| **IV — A Living World** | 8 | The enemy takes a turn; functional buildings; player defenses; persistent damage; base loss & recapture. | "The world changed while I was gone." |
| **V — Expansion & the Infinite Game** | 9, 10 | More maps, altitude branching, caves, weather; then procedural terrain and endless mode. | "It keeps going, and it keeps surprising me." |

This structure is itself the synthesis of the two source plans: the five movements are the
right *narrative* granularity (they are essentially GPT-5's plan seen from orbit and
GEMINI's five phases almost 1:1); the eleven phases are the right *execution* granularity —
each one is small enough to land behind a green build. Where the two source plans differed on
sequencing, this plan follows the more conservative ordering and says why (see §2).

---

## 2. Findings from reading the code

Reading the code surfaced things that change the plan's shape. They are recorded here because
they alter sequencing or scope; VISION should be amended if any are contentious. F-1…F-5
were surfaced in the first planning pass; F-6…F-8 in review.

**F-1 — `level` is entangled in four places, not one.** VISION §3 notes the score multiplier
(`missions.h`). There are three more:
- the eject penalty, also level-scaled (`missions.h`);
- **enemy fire cadence** — `lvl` gates how many times `Enemyshoot()` runs per 60-tick cycle
  (`chopper2.c` ~2074–2082: one shot always, a second if `lvl > 1`, a third if `lvl == 3`).
  Difficulty currently changes how *hard the enemy shoots*, not just how the score is tallied.
  Note `lvl` is *derived from* `level` in `ResetVars2` — retiring `level` means re-homing
  `lvl`, not just deleting a multiplier;
- starting / rearm / pickup ammo counts at four sites (`chopper2.c` ~387, ~989, ~1625, ~2049).

*Consequence:* retiring difficulty is not only a scoring change. Fire cadence must become a
per-enemy / per-mission property (Phase 5), and the four ammo sites all become draws against
the stockpile (Phase 7). Budget accordingly.

**F-2 — Wall-clock time is load-bearing for mission outcomes.** `CalcTime()` (`chopper2.c`)
diffs real `gettimeofday`-class time and the result decides pass/fail for at least missions 1
and 6. Combined with `delay()` being a real `nanosleep` and `BlowUp()` calling `udelay()`
mid-explosion (`explode.h`), the simulation is coupled to the host clock through several
distinct clock sources (`epochnanos`/`gettimeofday`, `clocknanos`/`CLOCK_MONOTONIC_RAW`).

*Consequence:* the replay harness is not "just record keys." It requires a **virtual clock**
before anything else, and that clock must intercept every source the sim actually reads. This
is the largest hidden item in Phase 0, and it is the item GEMINI's plan omits — without it,
its "Deterministic Replay Harness" is not deterministic.

**F-3 — Input consumption is not frame-aligned.** `keypressed()` / `readkey()` are called at
several points per tick, and how many keys arrive depends on the main thread's real-time
key-repeat logic (`base/input.c`). Recording "key X at time T" will not replay
deterministically.

*Consequence:* record and replay at the **call-ordinal boundary** — the Nth call to
`keypressed()` returned this bool, the Nth call to `readkey()` returned this char. Exact,
trivial to implement as a shim in `base/turbo.c`, and immune to timing drift.

**F-4 — Two latent defects in the crater system, both in the path Phase 8 replaces.**
- `RememberHole` guards on `hole.size[hole.total+1]` (`chopper2.c`). At saturation
  (`hole.total == 200`) this reads one past the end of a 201-element array.
- `ResetVars` allocates a 1-byte stub per slot (`chopper2.c`); `RememberHole` overwrites the
  pointer without freeing it — a small leak per crater, per mission.

*Consequence:* fix both in Phase 0 **before** recording golden replays, so the goldens capture
correct behavior. Do not defer to Phase 8 — undefined behavior in the baseline poisons every
comparison built on it. Note that the build sets `-DNDEBUG` (see F-7), so this OOB read will
not trap on its own; it must be caught under the sanitizer pass, not assumed absent.

**F-5 — `Input()` already binds `p`, and `Esc` quits instantly.** `p` is `nextpalette()` and
`c` is `nextbkcolor()` (`chopper2.c`). `Pause()` is only reachable from `ManCheck` / `Input2`
— i.e. after ejecting. `Esc` currently calls `Shutdown()` immediately (`chopper2.c`), which is
bug-shaped for a game with ironman saves. The pause menu needs a key decision in Phase 1:
move the palette / bkcolor debug toggles behind a `--debug` flag and give `p` (and a
no-longer-instantly-fatal `Esc`) to pause.

**F-6 — Mouse input is stubbed.** `game/mouse.h` returns `false` from every button predicate
and no-ops `SetMousePos` / `HideMouse`. The game is keyboard-only in practice.

*Consequence:* the command hub, strategic map, and improved roster/menus (Phases 6–7 and the
QoL items) must be designed as **keyboard-navigated**. Do not assume a cursor.

**F-7 — The build compiles out asserts and logging.** The `Makefile` sets `-DNDEBUG`, so
`assert()` is a no-op and `logprintf` (guarded by `#ifndef NDEBUG`) is silent in the default
build.

*Consequence:* Phase 0's sanitizer pass needs a debug build variant (`make asan` without
`-DNDEBUG`), and no invariant should be enforced by a bare `assert()` in shipping code.

**F-8 — "regressor" is a false friend, and the project's internal name is "chopper3."**
`base/regressor.h` is a numerically-stable OLS linear regressor used (only by `sound.c`) to
align the CPU clock to the audio playback clock — it is **not** a regression-test harness.
There is no existing replay infrastructure; Phase 0 builds the first. And every subsystem
comment calls the project "chopper3" even though the game translation unit is `chopper2.c` —
grepping for either "chopper3" or a replay harness finds nothing real. Budget Phase 0 as
net-new, not as wiring up something that exists.

---

## 3. Dependency spine

```
Phase 0  replay harness + virtual clock + RNG split + digest
   │
   ├── Phase 1  pause · text layout · HUD        (no deps — the early visible win)
   │
   └── Phase 2  terrain as data · dynamic screen arrays
          │
          ├── Phase 3  semantic terrain (height / landable / buildable / water)
          │      │
          │      └──────────────┐
          │                     │
          ├── Phase 4  entity system
          │      │              │
          │      └──────┬───────┘
          │             │
          └── Phase 5  missions as data → mission templates
                        │
                        └── Phase 6  campaign state + serialization
                                │
                                ├── Phase 7  campaign layer (hub, economy, roster)
                                │      │
                                │      └── Phase 8  living world · persistence · defenses
                                │             │
                                │             └── Phase 9  expansion · new content · topology
                                │                    │
                                └───────────────────── Phase 10  procedural terrain · endless
```

Text layout sits in Phase 1 rather than next to the writing work: it is cheap, it depends on
nothing, and every phase from 5 onward wants it. This is the one deliberate re-ordering both
source plans agree on.

---

## 4. Phases

### Movement I — Foundation & Quick Wins

#### Phase 0 — Prove-it infrastructure

**Goal.** A recorded mission replays bit-identically, headless, in under a second, and
`make test` fails loudly when it doesn't.

**Why here.** I-4 forbids refactoring ported code without replay proof. Everything after
Phase 1 is refactoring ported code. This is the gate. Both source plans open here; the
difference is that this plan front-loads the virtual clock (F-2), the input-ordinal shim
(F-3), and the RNG split (I-5) *into* the harness, because without all three the replay is
not actually deterministic.

**Work**

1. **Virtual clock** (F-2). Introduce `sim_now_ms()` and route `delay`, `udelay`, and every
   sim-read clock source through it. Two modes: `CLOCK_REALTIME_PACED` (sleeps, current
   behavior) and `CLOCK_VIRTUAL` (advances instantly). `CalcTime()` reads virtual time in
   both.
2. **Input capture / replay shim** (F-3). Wrap `keypressed()` / `readkey()` in `base/turbo.c`;
   record `(call_ordinal, kind, value)` to a `.rec` file; replay feeds the same sequence back.
3. **RNG split** (I-5). Two streams: `rng_world` (explicitly seeded, reproducible) and
   `rng_play`. Delete `randomize()` from `MissionSet()` (`vehicles.h`); seed both from the
   replay header. Audit every `random`-class call site and assign it a stream. *This lands in
   Phase 0, not later* — a golden recorded before the split is not reproducible, so the split
   is a precondition of the goldens, not a Movement-III cleanup.
4. **Headless mode.** `chopper258 --headless --replay f.rec` skips `render_init` / `sound_init`
   (the main thread in `exe/chopper258.c`), runs the game thread to completion, exits with a
   status code. Keep the SDL path untouched.
5. **Two-channel digest.** Per tick, emit:
   - a **sim digest** — FNV-1a over the gameplay state that decides outcomes (chopper / man /
     enemy positions and velocities, `status`, `man.cond`, ammo triple, `building[]`,
     `deheli[]`, `step`, timers, score inputs);
   - a **frame digest** — FNV-1a over `fb.pixels` + palette / color / bkcolor.

   *The sim digest must never change during a refactor.* The frame digest may be deliberately
   re-baselined when a change is intentionally visual (the HUD in Phase 1, new art later) —
   re-baselining requires a one-line reason committed alongside the new hashes. **This
   two-channel split is load-bearing:** a framebuffer-only comparison (as GEMINI's plan
   implies) makes Phase 1's HUD impossible to land without discarding the whole suite.
6. **Fix F-4** (crater OOB read + stub leak) **before** recording anything.
7. **Record goldens.** One replay per original mission (1–20) plus practice, plus the two
   secret-screen paths (0/16/17). Store under `tests/golden/<name>.rec` + `.digest`.
8. **`make test` and `make asan`.** `make test` replays every golden headless, diffs both
   digest channels, prints the first divergent tick. `make asan` builds a sanitizer variant
   *without* `-DNDEBUG` (F-7) and runs the suite under ASan + UBSan.

**Player-visible deliverable.** None — this is the one phase where that is accepted, and it is
why Phase 1 follows immediately.

**Exit criteria**
- `make test` replays 23 goldens in < 10s wall, exits non-zero on any divergence.
- `make asan && make test` is clean.
- Deleting a line from `MoveHeli()` makes the suite fail with a tick number.
- The interactive game is unchanged from `master` at `60bf199` when played by hand (verified
  by recording a session before Phase 0 and replaying that *pre* recording against the *post*
  binary).

**Risks.** The pre/post check is the tricky one — Phase 0 changes the clock by construction.
Mitigation: land items 1–5 with `CLOCK_REALTIME_PACED` as default, prove the sim digest is
stable across a hand-played session, then flip.

---

#### Phase 1 — The early visible win

**Goal.** The game gains pause, a real HUD, and a text engine — none of which depend on
anything in Phases 2+.

**Why here.** VISION §7 makes this a requirement, not a nicety: the dependency chain from
Phase 2 to Phase 5 is long and entirely invisible. Text layout is bundled here because it is a
listed dependency for all future writing and costs about a day. Both source plans put QoL
here; this plan keeps the text engine in the bundle for the same "cheap, depended-on
everywhere" reason.

**Work**

1. **Key rebind** (F-5). Move `p` / `c` palette debug toggles behind a `--debug` flag. Bind
   pause to `p` and `Esc`. `Esc` no longer quits instantly.
2. **Pause menu.** Fill the `Pause()` stub (`vehicles.h`). Freezes the sim (virtual clock stops
   — Phase 0 makes this trivial and correct). Options: Resume / Settings / Abort sortie.
   Reachable from `Input()`, `Input2()`, and `ManCheck()` (today it is only reachable after
   ejecting). Keyboard-navigated (F-6).
3. **Abort semantics.** Abort-from-pause is identical to destruction: chopper lost, pilot
   lost, full cost. Implement it to flow through the existing outcome path (`status = -7;
   Crash()`-equivalent), not a parallel one. The clean exit — land at the pad and confirm —
   already exists as `Rearm()`'s "Are you returning?" prompt (`chopper2.c`).
4. **Text layout engine.** `text_box(x, y, w, h, style, const char *utf8)` with word wrap, line
   breaking, and a CGA-safe measure pass over `base/fontdata.h` (never hand-edit that file).
   Retrofit `Wait()` and one mission briefing as proof; leave the other 19 on literal
   coordinates until Phase 5 converts them wholesale.
5. **Expanded HUD.** Today: `AMMO`, `CHOPPER:`, `MAN:`. Target per VISION: objective progress,
   all three ammo types, damage / health, pilot condition. Constraints: 320×200, 4 colors, and
   it must not eat playfield. Recommend the existing two-row bottom strip plus a compact
   objective glyph row; no minimap, no campaign context.

**Player-visible deliverable.** Pause that works. A HUD that tells you how many missiles and
nukes you have without counting keypresses. A briefing that wraps.

**Exit criteria**
- Sim digest unchanged across all 23 goldens (pause and HUD must not perturb the sim).
- Frame digests re-baselined exactly once, with the HUD change named in the commit.
- Pausing and resuming mid-mission produces an identical sim-digest trail to not pausing.
- Abort-from-pause and destruction produce the same `MissionResults` inputs.

---

### Movement II — Engine Modernization

#### Phase 2 — Terrain as data

**Goal.** The 18 hardcoded `DrawGroundN()` functions become `data/maps/map1.json`, and screen
counts stop being compile-time constants.

**Why here.** VISION §7: terrain-as-data precedes new maps, procgen, and the semantic model.
It is also the smallest of the three big de-hardcodings, so it is the right place to build the
JSON loading path that Phases 3–10 all reuse.

**Work**

1. **Vendor a JSON parser.** Single header, permissive license, no build-system change
   (VISION §3). Recommend **jsmn** (MIT, zero-alloc, ~500 lines) with a thin typed accessor
   layer, or cJSON if ergonomics beat footprint. Run it through the AGENTS.md dependency-vetting
   checklist before committing.
2. **Define the terrain draw-op IR.** The ops actually used in `terrain.h` are the whole
   vocabulary: `setcolor`, `moveto`, `lineto`, `line`, `floodfill`, `setfillstyle`,
   `setlinestyle`, `circle`, `bar`, `outtextxy`, `putpic`. Nothing more is needed.
3. **Transcribe mechanically.** 18 functions, ~330 lines total. Do **not** hand-optimize the
   geometry; a byte-identical framebuffer is the proof.
4. **Interpreter.** `terrain_draw(screen_id)` executes the op list. `Doscreen()`'s terrain
   switch collapses to one call. The *mission* hooks currently mixed into that switch stay put
   — they are Phase 5's problem.
5. **Screen registry.** `map1.json` declares an ordered screen list; each screen carries its
   terrain ops, building slots, landing pads, and warp links (screens 0/16/17 encoded as
   links, not as special cases in `Main()`).
6. **Dynamic arrays — but distinguish the two caps.** Two different compile-time limits hide
   here. *Screen-indexed* arrays (the hole screen index, per-screen building tables) must scale
   with **map length** — make these map-sized now, which unblocks arbitrary strip length in
   Phase 9 and costs almost nothing. *Population* caps (`Buildingtype[1+12]` = building count,
   `eheli[1+10]` = enemy-heli count) scale with the **entity system** and can wait for Phase 4;
   flag them here so the two are never conflated (VISION fact 10 lumps them, but they move on
   different schedules for different reasons).

**Player-visible deliverable.** One new hand-authored screen shipped as a warp destination,
purely to prove content can be added without touching C. Small, but it is the first thing in
the project that says "the data path works."

**Exit criteria**
- All 23 goldens pass on **both** digest channels — terrain from JSON draws byte-identically.
- `terrain.h` is deleted.
- Adding a screen requires zero C changes.
- Building with the building cap doubled compiles and runs.

**Risks.** `floodfill` is order- and seed-point-sensitive. Transcribe seed points exactly; any
deviation shows up immediately as a frame-digest mismatch, which is the point.

---

#### Phase 3 — Semantic terrain model

**Goal.** The game can answer "how high is the ground at x?", "can I land here?", "can I build
here?", and "is this water?" — without a human having hardcoded the answer.

**Why here.** VISION §7: precedes free-placement construction and procedural placement
(Phases 8 and 10). Also retires the hardcoded splash rules, a standing example of the problem.

**Work**

1. **Derive at load.** After `terrain_draw(screen)`, scan the framebuffer to build a
   per-column ground-height array and a solidity mask. Cheap (320 columns), exact, and
   automatically correct for any terrain the interpreter can draw — including procedural
   terrain in Phase 10.
2. **Landability.** Flat run length + slope tolerance + clearance above. Derived, with authored
   overrides in the map file for the two real landing pads.
3. **Buildability.** Enumerate emplacement slots per screen (flat, wide enough, not on a pad,
   on the friendly side of the front line at query time). Consumed by Phase 8.
4. **Water mask.** Replace the hardcoded splash rules (`chopper2.c` — four screen-specific
   rectangles) with a `water` polygon list in the map data.
5. **Query API.** `terrain_height(screen, x)`, `terrain_landable(screen, x, w)`,
   `terrain_buildable(screen, x)`, `terrain_is_water(screen, x, y)`. These *supplement*
   framebuffer collision, they do not replace it — `getpixel` collision stays (VISION fact 1),
   because craters and destroyed buildings must keep affecting it.

**Player-visible deliverable.** Fog: the first weather effect, using the derived height map to
fade distant terrain within the 4-color constraint. Ships behind a flag if it does not read
well at 320×200.

**Exit criteria**
- Sim digests unchanged; splash still triggers on exactly the same ticks in the goldens.
- Landability query agrees with the two hand-authored pads and rejects every slope on
  screens 1–2.
- Emplacement slots enumerable for all 18 screens with plausible counts.

---

#### Phase 4 — Entity system

**Goal.** More than one of anything can exist at once.

**Why here.** VISION fact 4 calls this the largest single engineering item, and it gates all
new enemies. It sits after terrain-as-data because entity AI wants the height / solidity
queries from Phase 3, and before missions-as-data because a data-driven mission must be able to
say "spawn three of these" and mean it.

**Work**

1. **Pool.** Fixed-size, **32 slots** (VISION §6 asks 16 or 32 — recommend 32) with a soft
   per-screen active budget of ~12. The hard limit is not memory; it is that 320×200 in 4
   colors and a single sound channel cannot communicate more than that. Make the per-screen
   budget a tuning constant.
2. **Flat entity struct.** `kind`, `x/y/xv/yv`, `screen`, `hp`, `flags`, `ai`, `draw`,
   `on_death`. No inheritance, no allocation, no ECS framework — this is a 1990 game.
3. **Migrate in risk order**, one per commit, goldens green after each: soldiers (`sold[]`,
   already an array) → cruise missile → tank → plane → **enemy helicopter last**. The heli is
   special-cased in `MoveEnemyHeli`, `Enemyshoot`, `Crash`, `BlowUp`, `Doscreen`, and the
   mission-results switch; enumerate all six sites before touching it.
4. **Compatibility adapter.** Keep `eheli[]` / `deheli[]` / `curreheli` semantics alive behind
   a shim so `MissionResults()` (still a switch until Phase 5) keeps working. Delete the shim
   in Phase 5.
5. **Sound arbiter.** One PC-speaker channel (VISION fact 16) and now N sources. Add a priority
   arbiter: player damage > player weapon > nearest enemy > ambient. Without this, more
   entities makes the game sound worse, not better.
6. **Identity rules** (I-2). Every new entity kind must be distinguishable by silhouette,
   movement signature, and sound alone. Add these as *required fields* in the entity definition
   schema so they cannot be skipped.

**Player-visible deliverable.** One genuinely new enemy — recommend a static AA emplacement:
cheapest new behavior (no pathing), it anchors screens with defensive character per VISION §3,
and it exercises the entity path end to end. Authored in `data/entities/`, placed via map data.

**Exit criteria**
- Sim digests unchanged across all 23 goldens after every migration commit.
- Two enemy helicopters can be alive simultaneously without special-casing.
- Adding an enemy kind requires zero C changes beyond registering an AI function.
- Sound remains legible with 8 active entities (subjective, but reviewed).

---

#### Phase 5 — Missions as data, then as templates

**Goal.** Missions stop being spread across four switch statements, and mission *verbs* stop
being welded to specific screens.

**Why here.** The highest-leverage content change (VISION fact 3) and the gate for the campaign
layer. VISION §7 is explicit that template-ization cannot be deferred the way procedural
*terrain* can — the offered-set campaign needs mission volume from day one. (This is the one
place GEMINI's plan splits the work across two phases; this plan keeps data-extraction and
template-ization in one phase but ships them as two merges — see Risks.)

**Work — part A: the 20 originals become data**

1. **Mission schema.** One JSON object per mission: `id`, `verb`, `briefing` (text blocks,
   wrapped by the Phase 1 engine), `spawns`, `triggers`, `outcomes`, `advisory_difficulty`,
   `reward`.
2. **Trigger / condition mini-language** instead of the `Doscreen()` per-screen hooks. The
   capsule pickup becomes:
   ```json
   { "when": { "screen": 11, "step": 0, "man_in_rect": [49,170,54,200] },
     "then": [ { "set_step": 1 }, { "message": "Capsule Retrieved." } ] }
   ```
   Deliberately small: a handful of predicates (`screen`, `step`, `entity_dead`,
   `building_dead`, `man_in_rect`, `heli_in_rect`, `elapsed_lt`) and a handful of effects
   (`set_step`, `message`, `spawn`, `destroy`, `set_scene`). Resist growing it into a language;
   anything that needs more is a C-side verb.
3. **Outcome rules** replace the `MissionResults()` switch: an ordered list of
   `{ condition, text, score, hate }`, first match wins. `ExtraPoints` survives as-is — it is
   already the per-target value table the economy wants (VISION fact 14).
4. **Port all 20.** *This is the regression suite* (VISION §3, locked). Data-driven mission *N*
   must produce an identical sim digest to hardcoded mission *N* on the golden replay.
5. **Retire `level`** (F-1, all four sites). Score multiplier and eject penalty leave the
   scoring path. Fire cadence becomes a per-enemy / per-mission property. Ammo counts become
   mission-supplied loadouts (a stopgap until Phase 7's stockpile). `advisory_difficulty`
   becomes an authored or computed display value only.

**Work — part B: verbs lift off their screens**

6. **Template-ize.** A mission template parameterises a verb over screens, targets, and text.
   Verbs to support (VISION §3): destroy, intercept, retrieve, rescue, push, escort, defend,
   recon, supply, search-and-destroy, asset pickup, base recapture. Several already exist
   hardcoded; de-hardcoding them *is* the work, and part A did most of it.
7. **Instantiation.** `mission_instantiate(template, map, rng_world, params)` produces a
   concrete mission object identical in shape to a hand-authored one. Same loader, same trigger
   evaluator, same outcome rules.

**Player-visible deliverable.** New missions on the original map — real, playable variations
authored entirely in `data/`, with generated text slotted into authored templates.

**Exit criteria**
- `MissionSet()`, the mission hooks in `Doscreen()`, and the `MissionResults()` switch are all
  deleted.
- All 23 goldens pass on both digest channels.
- Adding a mission is one JSON file and no rebuild of game logic.
- Instantiating the same template twice with the same `rng_world` seed yields identical
  missions; with different seeds, meaningfully different ones.
- `grep -c 'case ' game/*.h` is dramatically lower and no remaining case dispatches on mission
  id.

**Risks.** The biggest phase in the plan. Split part A and part B into separate merges; part A
alone is a complete, shippable improvement.

---

### Movement III — The Campaign Emerges

#### Phase 6 — Campaign state and serialization

**Goal.** A campaign exists as a struct and survives quitting.

**Why here.** VISION §7: precedes all persistence features. Deliberately its own phase, ahead
of the campaign *layer*, so the save format is designed once rather than accreted.

**Work**

1. **`Campaign` struct.** Seed(s), map list, per-map front line, base states, per-building
   damage state, crater list, munitions stockpile, pilot roster, mission counters, current
   offered set, both RNG states.
2. **Versioned save format from commit one.** `{"version": N, ...}` plus a migration hook.
   Retrofitting versioning after the first player has a save is a tax nobody wants to pay.
3. **Valid with zero craters** (I-7). A test loads a save with an empty crater list and one with
   the cap, and asserts both play.
4. **Wrap the top-level loop.** The `do { Start(); Main(); MissionResults(); Save(); }` seam
   (`chopper2.c`) is where the campaign turn goes. VISION fact 6 is right that this fits almost
   perfectly — resist restructuring it.
5. **Ironman autosave** after each mission. Multiple concurrent campaigns; the existing 6-slot
   `pilots.txt` roster (`title.h`) folds into the campaign save.
6. **Save / load round-trip test** in `make test`: serialize → deserialize → serialize, assert
   byte-identical, for a randomized campaign state.

**Player-visible deliverable.** Thin by design — the roster-menu improvement from VISION §5A
lands here, since it now has real persistent data to show. Keyboard-navigated (F-6).

**Exit criteria**
- Quit mid-campaign, relaunch, resume with identical state.
- Round-trip test passes for 1000 randomized campaign states.
- A `version: N-1` save loads through the migration hook.
- Zero-crater and max-crater saves both load and play.

---

#### Phase 7 — Campaign layer

**Goal.** The commander game exists: offer missions, spend money, assign mortal pilots, come
home or don't.

**Work**

1. **Command hub + strategic map** at 320×200 in 4 colors, keyboard-navigated (VISION §6 open
   question — recommend a horizontal strip view, one glyph column per screen, front line as a
   vertical rule; it matches the world's actual topology and needs no new art vocabulary).
2. **Offered set.** N missions per turn (recommend 3), differing risk / reward, choosing one may
   forfeit others. Generated from Phase 5 templates against current world state.
3. **Munitions stockpile** replaces the difficulty selector. Bought in bulk, drawn per sortie,
   unspent rounds return. This is where F-1's four ammo sites finally converge.
4. **Economy.** Income = mission score + territory stipend scaled to screens held. Sinks:
   recruits, munitions, defenses, chopper upgrades, expansion.
5. **Pilots.** Player-assigned per mission, permadeath, backend stats that modify outcomes only
   — **never handling** (I-1). Flight constants move into a vehicle-definition struct in this
   phase precisely so the invariant has a structural home.
6. **Chopper upgrades.** Recommend four axes: armor (damage tolerance), fuel / endurance,
   capacity (ammo carried), engine (lift / top speed). Engine is the only one that touches
   handling, and it is a vehicle property — exactly I-1's carve-out.
7. **Outfitting folded into the briefing screen**, not a separate screen (VISION §3).

**Player-visible deliverable.** The game becomes the game described in VISION.

**Exit criteria**
- A full campaign over map 1 alone is playable start to finish.
- No pilot stat appears anywhere in the flight integration path (assert by inspection *and* by
  a test that plays a golden replay with a maxed pilot and a rookie and asserts identical sim
  digests).
- Difficulty selection is gone from the UI; advisory ratings appear at mission selection.

---

### Movement IV — A Living World

#### Phase 8 — Living world

**Goal.** The enemy takes a turn.

**Work**

1. **Enemy between-mission turn:** repair buildings, reinforce, push the front line — including
   on maps already left behind (VISION §3).
2. **Functional buildings as entities.** Radar reveals, factories spawn reinforcements, pads
   repair. Buildings become updating entities rather than a draw call plus a bool.
3. **Player base defenses.** Fixed emplacement slots on friendly screens (from Phase 3's
   buildability), autonomous fire, destructible, repairable. Reuses `DrawGoodGun`
   (`building.h`) and `Fire()` (`explode.h`).
4. **Persistent world damage.** Destroyed buildings persist until rebuilt. Craters persist as
   **compact data** — position, size, screen — re-drawn on load. This *deletes* the current
   pixel-capture `hole` system (`chopper2.c`) entirely, retiring F-4 permanently.
5. **Crater policy knobs** (I-7): global disable, severity threshold, smoothing / cleanup pass.
   All tunable, all defaulting to something conservative until playtested.
6. **Base loss and recapture.** Loss condition is all bases destroyed. Recapture is a distinct
   mission verb: clear the screen, land, pay.
7. **Defend missions** pair with the counterattack turn and give emplacements their purpose.

**Player-visible deliverable.** A world that changes while you are not looking at it.

**Exit criteria**
- Craters can be disabled with one config value and nothing else breaks.
- A save written with craters enabled loads with them disabled, and vice versa.
- The enemy can take and the player can retake a base across a multi-mission sequence.
- 50 simulated campaign turns with no player input produce a stable, non-degenerate world (a
  headless soak test).

---

### Movement V — Expansion & the Infinite Game

#### Phase 9 — Expansion and content scale

**Goal.** More than one map; the finite arc is clearable.

**Work**

- Maps 2+ as data; arbitrary strip length (unblocked by Phase 2's dynamic arrays).
- **Altitude-gated branching** at `CheckScreen()` / `CheckScreen2()` (`chopper2.c`) — one
  condition in transition logic, per VISION §3.
- **Cave systems** as warp screens, generalizing the 0/16/17 precedent.
- **Weather** reusing `scene` / `bkcolor` / `setgraphmode` plus a constant `xv` bias for wind.
- New enemy types and functional buildings, each meeting the I-2 identity requirement.
- **The writing pass.** All new briefings, results, and flavor — AI-drafted, human-approved, in
  the original's deadpan register (see §5). Unblocked since Phase 1.
- Expansion gated on successful mission count, not territory (VISION §3).

**Exit criteria**
- The finite arc can be completed.
- Every map is authored purely in `data/`.
- A content author who has never opened a `.c` file can add a map, a mission, and an enemy.

---

#### Phase 10 — Procedural terrain and endless mode

**Goal.** Maps generate themselves; the game continues past victory.

**Work**

- Procgen emits the Phase 2 terrain IR, so it inherits the interpreter, the semantic model, and
  the collision behavior for free.
- **Generated once, then frozen** into the campaign save as canonical (VISION §3). The generator
  runs off `rng_world` and is reproducible from the seed.
- Post-victory escalating endless mode.

**Exit criteria**
- The same seed produces the same map on macOS and Linux.
- A generated map is indistinguishable from a hand-authored one to the loader.
- Generated terrain satisfies playability constraints (reachable, landable somewhere, buildable
  slots present) — asserted by a generator test over 1000 seeds.

---

## 5. The AI authoring pipeline

VISION calls for maps, missions, and text to be **AI-drafted and human-approved**. Neither
source plan operationalized this; GEMINI named an "AI Pipeline" but left it abstract. Here is
the concrete workflow, and it is deliberately a *pipeline*, not a magic step:

1. **The schema is the contract.** AI drafts only into the JSON schemas the engine already
   loads (map, mission, entity, text). If a draft does not validate, it does not enter the
   tree. There is no "AI edits the C" path — that would violate I-6.
2. **Two validation gates before human review:**
   - **Schema + static checks** — required fields present (including the I-2 identity triple
     for entities), coordinates in-bounds for 320×200, text within the Phase 1 layout bounds,
     trigger vocabulary limited to the fixed predicate / effect set (Phase 5).
   - **Replay smoke test** — an instantiated mission runs headless to completion under the
     Phase 0 harness against a scripted input, proving it is winnable and does not crash or
     diverge. Generated maps additionally run the Phase 10 playability assertions.
3. **Human approval is the last gate, and it is on content, not code.** A reviewer reads the
   briefing / results text for the deadpan register (§ below), sanity-checks difficulty, and
   approves. Approval is a human checking a diff of `data/`, never of `game/`.
4. **Determinism is preserved.** Generation that feeds gameplay canon (frozen procedural maps,
   an offered mission set) draws from `rng_world` so the same seed reproduces the same content
   (I-5). Draft-time creativity that never reaches the seeded canon may use anything.

The point of the pipeline is that AI scales *content volume* — which the offered-set,
mission-count-gated campaign genuinely needs — without ever touching the engine, the
invariants, or the replay guarantees.

---

## 6. Writing voice

New mission text preserves the original's **deadpan humor** — the register of the default
roster ("The Rookie", "Use arrow keys", "F1 = Make new") and the existing briefings. It is
AI-drafted and human-approved. Read `missiona.h` and `missions.h` before writing any; the
register is specific and easy to miss. Fuller guidance is in AGENTS.md §Writing voice.

---

## 7. Recommendations against VISION's open questions

These are the answers the plan assumes so it can proceed. They are **recommendations, not
decisions** — overriding any of them changes only the phase noted.

| VISION §6 question | Recommendation | Affects |
|---|---|---|
| Entity pool cap, 16 or 32 | **32**, with a soft per-screen budget of ~12 | Phase 4 |
| Chopper upgrade axes | Armor, fuel, capacity, engine (engine is the only handling axis, and it is a vehicle property) | Phase 7 |
| Strategic map at 320×200 | Horizontal strip, one glyph column per screen, front line as a vertical rule, keyboard-navigated | Phase 7 |
| Missions offered per turn | 3 | Phase 7 |
| Does difficulty rating correlate with payout | Yes, but authored into the mission's own reward — never a global multiplier | Phase 5 |
| Recon / supply fail states | Low-stakes income, no hard fail; you can still lose the chopper | Phase 5 |
| Wreck persistence | No — wrecks vanish. Craters are already the persistence budget | Phase 8 |

Still genuinely open and **needed before Phase 7 is specified in detail**: expansion-gating
threshold, front-line advance per push mission, enemy rebuild rate, whether the finite arc
requires holding every map, and the missions-per-map quota.

---

## 8. Standing risks

| Risk | Phase | Mitigation |
|---|---|---|
| Replay harness proves flaky; I-4 becomes advisory | 0 | Two-channel digest; the sim channel is the one that must hold. Fail the build, never skip. |
| The virtual clock misses a sim-read clock source | 0 | Enumerate every clock call site before flipping to `CLOCK_VIRTUAL`; the pre/post hand-play check catches a missed one. |
| Enemy-helicopter migration breaks subtle behavior | 4 | Migrate last, one commit, goldens green before merge; enumerate the six call sites first. |
| Trigger mini-language grows into a bad scripting language | 5 | Fixed predicate / effect vocabulary. Anything more becomes a C verb. Review any addition against that rule. |
| Crater persistence proves untenable at campaign scale | 8 | I-7 makes it disableable by construction; the soak test is the early warning. |
| CGA legibility collapses as entity count rises | 4, 9 | Per-screen entity budget; silhouette / motion / sound as required schema fields. |
| Plan outruns the open questions | 7 | Phases 6–10 are re-specified after Phase 5 lands. |

---

## 9. Working agreements

Recorded in [AGENTS.md](AGENTS.md) and binding on every phase:

- Every merge compiles, runs, and passes `make test`.
- Any refactor of ported code is proven by replay before review, not after.
- Re-baselining a frame digest requires a stated reason in the commit.
- New content goes in `data/`. If it needs a switch statement, the system isn't done.
- Two RNG streams, never shared.
- Pilots never touch the flight model.
- Strict CGA: 320×200, 4 colors, no exceptions.
