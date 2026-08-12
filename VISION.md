# Chopper Commando — Vision & Decisions

Working document capturing the target design and the decisions behind it.
This is **not** the implementation plan; it is the input to writing one.

Status: in progress. Section 6 lists what's still open.

---

## 1. What this project is

A substantial expansion of `chopper258` (Mark Currie's 1990 DOS game, ported to C/SDL2
by loadzero) into a roguelike campaign game, while preserving the original's feel,
visual identity, and flight model.

Fork: `ericlimer/chopper258`, with `upstream` pointing at `loadzero/chopper258`.

---

## 2. Engine reality

Findings from reading the codebase. These constrain everything downstream.

| # | Fact | Consequence |
|---|------|-------------|
| 1 | **Collision is `getpixel(x,y) > 0` against the framebuffer** (`chopper2.c:586`, `:1682`) | Anything drawable is collidable — procedural terrain is nearly free *physically*. But nothing knows ground height, landability, or buildability. A derived semantic terrain model must be built from scratch. |
| 2 | **Terrain is code, not data** — 18 hardcoded `DrawGroundN()` functions of `lineto`/`floodfill` (`terrain.h`) | Converting terrain to data is step zero for the entire map/procgen bucket. |
| 3 | **A mission is spread across 4 sites**: briefing (`missiona.h`), spawn config (`MissionSet()`, `vehicles.h:2`), per-screen hooks (`Doscreen()` switch, `chopper2.c:1016`), outcome + narrative (`MissionResults()`, `missions.h:445`) | Adding one mission today means editing four switches. Data-driving missions is the highest-leverage content change. |
| 4 | **No entity system** — exactly one enemy helicopter at a time (`enemyheli` + `curreheli`), one cruise missile, one tank, one plane, 25-slot soldier array | "New enemies and behaviors" is not additive. This is the largest single engineering item in the content bucket. |
| 5 | **~80 globals; only pilots persist** (`title.h:297`, escaped text file) | The campaign layer needs a real state struct and serialization. |
| 6 | **Clean top-level seam**: `do { Start(); Main(); MissionResults(); Save(); } while(!mainquit)` (`chopper2.c:2278`) | The campaign meta-layer wraps this almost perfectly. The roguelike design does not fight the architecture. |
| 7 | **Non-linear topology already exists** — screens 0, 16, 17 are secret/warp areas (`chopper2.c:2121`); screen 17 is effectively a cave interior | Caves and warps are not new concepts to this engine. |
| 8 | **In-mission destruction already persists** — `hole` array, 200 craters with screen index + captured pixels (`chopper2.c:1912`) | Cross-mission persistent damage is a serialization problem, not a new mechanic. |
| 9 | **`Pause()` is an empty stub** (`vehicles.h:128`) | Hook already exists and is named. |
| 10 | **Screen counts baked into array sizes** — `Buildingtype[1+12]`, `eheli[1+10]`, hole screen indices | Arbitrary-length maps require these to go dynamic. |
| 11 | **`randomize()` called inside `MissionSet()`** | Campaign procgen needs a separate, seeded, reproducible RNG from gameplay RNG, or "canonical" generated maps won't be stable. |
| 12 | **Difficulty is entangled with scoring** — `level` scales final score 0.8/1.1/1.3 (`missions.h:1396`) | Replacing difficulty with munitions purchasing touches the scoring path. |
| 13 | **Home base can be destroyed mid-mission** (`chopper2.c:2114`) | Already a real event; becomes a campaign-level setback. |
| 14 | **Per-target score values already exist** (`ExtraPoints`, `missions.h:2`) | This is the natural economy basis, already written. |
| 15 | **Mission text is baked at literal pixel coordinates** | Significant new writing needs a text layout/wrapping system first, or authoring will be miserable. |
| 16 | **Sound is a single-channel PC speaker synth** | New content inherits this constraint. |
| 17 | **No tests of any kind** | See invariant I-4. |

---

## 3. Locked decisions

### Scope & posture
- **The original game is Map 1.** The original 18-screen strip becomes the campaign's
  first map, and the original 20 missions become its mission pool. They survive **as data**.
- **Converting the original missions to data is both the migration and the regression suite.**
  Data-driven mission *N* must play identically to hardcoded mission *N*.
- **Strangler refactor.** The game stays compiling and playable at every step. Systems are
  data-driven one at a time behind existing interfaces.
- **Platforms: macOS + Linux.** The emscripten web target is dropped.
- **Deterministic replay harness is built early**, before the large refactors.
- **Content authors as JSON**, parsed by a vendored single-header parser. No build-system change.
- **Code style:** new systems in modern C; translated code modernized only on contact.

### Visual & audio
- **Strict CGA: 320×200, 4 colors. No exceptions.** Existing ink convention is roughly
  1 = terrain, 2 = accents/text, 3 = structures.
- Consequence: with a real entity system, **color cannot carry identity**. Enemies must be
  distinguished by silhouette, movement signature, and sound.

### Flight model & progression
- **Pilots never affect handling.** They modify outcomes only — survivability, auto-eject
  timing, damage tolerance. (See invariant I-1.)
- **Vehicles are the only thing that may change handling.**
  - One chopper, upgradeable — the primary vehicle and progression track.
  - Rare gimmick vehicles (e.g. fly a plane and bail out) as fixed-stat one-offs for
    occasional missions. Not deeply developed.
- **Pilots are player-assigned per mission** and progress via backend stats. Permadeath.

### Campaign structure
- **Mission selection: offered set** (FTL/XCOM style) — a few options per turn with
  differing risk/reward; choosing one may forfeit others.
- **Living world:** between missions the enemy repairs buildings, reinforces, and pushes
  the front line.
- **Territory: a front-line x-boundary per map.** Behind it is friendly (rearm, build);
  ahead is hostile. It governs **income and safety**, not progression — see the note below.
- **Campaign arc: finite, then endless.** A defined set of maps can be cleared for victory;
  a post-victory escalating mode unlocks for continued play.
- **Expansion is gated on successful mission count**, not on territory.
  - *Consequence:* the front line is deliberately **not** the progression gate. Its role is
    economic and defensive — stipend scaling, rearm/build zones, and the surface the enemy
    counterattack pushes against. Expansion and territory are two separate axes.
- **Enemy between-mission turn: rebuild + counterattack.** The enemy repairs damage,
  reinforces, and can push the front line back — including on maps already left behind.
- **Writing voice: preserve the original's deadpan humor.** New mission text is AI-drafted
  and human-approved, same workflow as maps.
- **Maps stay live after expansion** and must be held; the enemy can push back on them.
- **Munitions: persistent stockpile.** Bought in bulk, drawn from per sortie, unspent
  rounds return. This replaces the easy/medium/hard difficulty selector.
- **Income: mission score + territory stipend** scaled to screens held.
- **Base defenses: fixed emplacement slots** on friendly screens. Autonomous fire,
  destructible, repairable. Reuses existing `DrawGoodGun` + `Fire()`.
- **Loss condition: all bases destroyed.** Expansion buys resilience — more footholds
  means more campaign HP.
- **Destroyed bases can be recaptured** via a dedicated recapture mission (clear the screen,
  land, pay). Base loss is a serious setback, not an unrecoverable spiral.
- **The front line advances via dedicated "push" missions** — a distinct offensive mission
  category that moves the boundary when won.
- **Save model: ironman autosave**, written after each mission. Multiple concurrent
  campaigns allowed.

### Enemies
- **Mixed by type:** static emplacements (AA, SAM) anchor screens and give each one a
  defensive character; mobile units (helicopters, jets) roam and can pursue across screens.
  Matches how the existing enemy helicopter already behaves.
- **Entity pool is fixed-size** (cap TBD, 16–32 active).

### Aborting a sortie
- **Pause opens a menu** (resume / settings / abort) and freezes the sim.
- **Aborting from the pause menu is identical to being destroyed** — chopper lost, pilot
  lost, full cost incurred.
- **The only clean exit is to fly home and abort from the landing pad.** This makes the
  return flight real gameplay and removes any save-scum escape from a bad sortie.
- Hooks that already exist: landing gear states (`landed` 0/1/2) and the "Land on landing
  pad" prompt on base screens 3 and 15.

### HUD
- In-mission HUD conveys **mission and survival essentials**: objective progress, all three
  ammo types, damage/health state, pilot condition. Deliberately excludes campaign context
  and minimaps to protect screen space at 320×200.

### Buildings, persistence & missions
- **Buildings are functional, not just targets.** Radar reveals enemy positions, factories
  spawn reinforcements, pads repair. Buildings become updating entities rather than a draw
  call plus a bool — this makes target priority a real decision and gives the enemy's
  rebuild turn something worth restoring.
- **Persistent world damage:** destroyed buildings persist until rebuilt. Craters persist as
  **compact data** (position/size/screen, re-drawn on load) — never as stored pixels.
- **Crater persistence is a policy, not an assumption.** The volume of destruction may make
  it untenable. It must be independently disableable, and the middle ground (persist only
  above a severity threshold, and/or run a smoothing/cleanup pass) must be a tuning knob.
  The save format must be valid with zero craters. See invariant I-7.
### Mission system
- **Mission verbs to support:** destroy, intercept, retrieve, rescue, push (front line
  advance), escort/protect, defend (survive an assault), recon (survey without engaging),
  supply/transport runs, search-and-destroy, asset pickup, and base recapture.
  - Defend missions pair naturally with the enemy counterattack turn and give base
    emplacements a reason to exist.
  - Supply and recon are low-combat missions — a way to earn during rebuilding periods.
- **Missions are terrain-independent templates, not authored one-offs.** A template
  parameterises over screens, targets, and text so the same verb can run anywhere on any
  map. This is what makes the mission supply scale to an offered-set campaign with
  mission-count gating across multiple maps — hand-authoring cannot supply that volume.
  - **Several of these verbs already exist but are hardcoded to specific screens.** Lifting
    them off their fixed screens *is* the mission-template work — the same de-hardcoding
    that converts the original 20 missions to data. One effort, two payoffs.
  - *Consequence:* procedural mission variation is load-bearing infrastructure, not a
    late-stage nicety. Sequence it accordingly.
- **Base recapture** is a distinct mission type restoring a destroyed base:
  clear the enemies on that screen → land there → spend resources. Gives landing mechanics
  a second job and makes base loss recoverable rather than a death spiral.

### Difficulty
- **Difficulty ratings persist, but are purely advisory.** They become a per-mission rating
  shown at selection to inform which offered mission to take — not a player-chosen global
  setting, and not a modifier on game math.
- *Consequence:* the existing `level` score multiplier (0.8/1.1/1.3, `missions.h:1396`) is
  removed from the scoring path. `level` changes meaning from a chosen setting into a
  computed or authored property of a mission.

### Campaign UI
- **Mid-scope:** a command hub plus a strategic map view, with outfitting/shop folded into
  the mission briefing rather than getting its own screen.

### Procedural generation
- **Generated once, then frozen** into the campaign save as canonical. The player learns a
  generated map the same way they learn a hand-authored one.
- Sequencing: hand-authored (incl. AI-authored, human-approved) maps first; procedural
  terrain later.

### World topology
Accepted directions for expanding beyond a linear strip:
- **Altitude-gated branching** — which strip you continue onto depends on your altitude when
  crossing a screen edge. High over the ridge → strip A; low through the canyon → strip B.
  One condition in transition logic; preserves free vertical flight.
- **Cave mouths as warp screens** — precedent exists (screens 0/16/17). Gives "down"
  without compromising "up".
- **Arbitrary strip length** — nothing requires 18 screens.
- **Weather** reusing the day/night machinery (`scene`/`bkcolor`/`setgraphmode`): fog
  limiting visibility, wind as constant `xv` bias.

**Rejected:** stacking a screen layer vertically. It breaks the "fly freely to the top of
the sky" feel, which is load-bearing for how the game reads.

---

## 4. Invariants

Rules that apply to all future work. These belong in `AGENTS.md`.

- **I-1 — Pilot attributes must never touch the flight model.** Anything that changes how
  the chopper *feels* belongs to the vehicle. This erodes silently (someone adds
  "veterans get +5% lift") and breaks muscle memory across the whole campaign.
  Flight constants live in a vehicle definition struct, isolated.
- **I-2 — Strict CGA.** 320×200, 4 colors. New art must read within the existing ink
  convention. Identity comes from silhouette and motion, not color.
- **I-3 — The game stays playable.** Every change compiles and runs. No broken windows.
- **I-4 — Refactors of ported code must be proven by replay.** A refactor that changes the
  framebuffer hash of a recorded mission is a regression until proven otherwise.
- **I-5 — Two RNG streams, always separated.** Campaign/worldgen RNG is seeded and
  reproducible; gameplay RNG is not. Never share state between them.
- **I-6 — Content is data, not code.** New maps, missions, enemies, and text are authored
  as JSON. If adding content requires editing a switch statement, the system isn't done.
- **I-7 — Terrain damage persistence is optional by construction.** The crater layer must be
  disableable without touching anything else, and the save format must be valid with zero
  craters. No system may assume craters exist or that they survive a mission.

---

## 5. Feature buckets

### A. Quality of life
- Improved menus
- Improved pilot roster menu
- Pause (stub exists at `vehicles.h:128`)
- Expanded HUD conveying more game state

### B. Content
- New buildings
- New enemies and enemy behaviors (requires the entity system)
- New maps and terrain
- New missions — both new configurations of existing elements and genuinely new content
- New writing: briefings, results, mission flavor

### C. Campaign / meta layer
- Commander framing over a roster of mortal pilots
- Economy: score + territory income; sinks are recruits, munitions, defenses,
  chopper upgrades, expansion
- Front-line territory per map
- Map expansion as the progression spine
- Persistent world state between missions
- Player-built base defenses

### D. World topology
- Altitude-gated branching, cave systems, longer strips, weather

---

## 6. Open questions

### Campaign
- How many successful missions gate an expansion, and does it scale per map?
- How far does a single "push" mission advance the front line?
- Does a higher advisory difficulty rating correlate with higher payout? (If yes, it should
  be authored into the mission's own reward, not reintroduced as a global multiplier.)
- How fast does the enemy rebuild, and how hard can a counterattack push?
- Does clearing the finite arc require holding every map, or only reaching the last one?
- Do maps eventually interconnect? (Raised as a "maybe".)
- With offered-set selection and mission-count gating, each map needs enough distinct
  missions to fill its quota — how many per map, and how much can be procedurally varied?

### Persistence
- Do enemy buildings rebuild on a timer, and can the player outpace it?
- What severity threshold makes a crater worth persisting, and what does the
  smoothing/cleanup pass actually do? (See I-7 — this must stay tunable.)
- Do destroyed vehicle wrecks persist as scenery, or vanish?

### Progression detail
- Which specific pilot backend stats exist?
- Which chopper upgrade axes exist (armor, fuel, capacity, engine)?
- Entity pool cap — 16 or 32?

### Content
- Which specific enemy types exist, and what are their silhouettes/behaviors?
- Which functional building types exist beyond radar / factory / repair pad?
- Do recon and supply missions have fail states, or are they low-stakes income?

### UI
- What specifically improves in the roster menu?
- How is the strategic map view drawn at 320×200 in 4 colors?

---

## 7. Dependency notes

Hard ordering constraints, independent of schedule:

- Replay harness **precedes** any refactor of ported code (I-4).
- Terrain-as-data **precedes** new maps, procgen, and the semantic terrain model.
- Semantic terrain model (ground height, landability, buildability) **precedes**
  free-placement construction and procedural placement.
- Entity system **precedes** new enemies, enemy behaviors, and procedural enemy placement.
- Mission-as-data **precedes** the campaign layer offering generated mission sets.
- Text layout/wrapping **precedes** significant new writing.
- Campaign state struct + serialization **precedes** all persistence features.
- Dynamic screen-count arrays **precede** maps of arbitrary length.

### Sequencing requirement for the implementation plan

The dependency chain above is long, and almost all of it is invisible to a player. Left
unmanaged, the plan would run through the replay harness, terrain-as-data, the semantic
terrain model, the entity system, and mission-as-data before anything *feels* different.

**The plan must deliberately interleave shallow, visible wins early** — pause and the
expanded HUD are the obvious candidates, since neither depends on the infrastructure chain.
This is a stated requirement of the plan, not an optional nicety.

Related: because mission templates must be terrain-independent to supply the campaign's
mission volume, procedural mission variation cannot be deferred to a late phase the way
procedural *terrain* can. The two are separable and should be sequenced separately.
