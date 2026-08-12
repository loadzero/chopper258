#pragma once

//
// Deterministic replay harness for chopper258 (Phase 0).
//
// Nothing here exists in the original game. It provides the four things the
// implementation plan's Phase 0 needs so that ported code can be refactored
// with proof it did not change behavior:
//
//   1. a virtual clock          -- delay()/udelay()/gettime() are driven by an
//                                  accumulated "sim" clock instead of the host
//                                  wall clock, so mission timing is a pure
//                                  function of the tick sequence.
//   2. an input record/replay   -- keypressed()/readkey() are recorded and
//      shim (by call ordinal)      replayed by call ordinal (F-3), never by
//                                  timestamp.
//   3. two seeded RNG streams   -- rng_world and rng_play (I-5), seeded from the
//                                  replay header so a recording reproduces.
//   4. a two-channel digest     -- per tick, a FNV-1a "sim" hash over gameplay
//                                  state and a "frame" hash over the framebuffer.
//
// The core (modes, files, clock, input buffers, digest I/O, termination) lives
// in base/harness.c. The gameplay-state serialization that feeds the sim digest
// lives in game/harness_state.h, because only chopper2.c can see those globals.
//

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef enum { CLK_PACED, CLK_VIRTUAL } clock_mode_t;
typedef enum { REC_OFF, REC_RECORD, REC_REPLAY } rec_mode_t;

// Parse argv for harness flags and set up modes/files/seeds. Recognized:
//   --headless            run without SDL render/sound, drive gamecode directly
//   --debug               enable developer-only key toggles (palette/bkcolor)
//   --record  <file.rec>  record input + seeds + per-tick digests to <file>
//   --replay  <file.rec>  replay input + seeds from <file>, compare digests
//   --virtual             force the virtual (instant) clock
//   --paced               force the paced (real-sleep) clock
//   --seed    <n>         seed both RNG streams from <n> (record/off only)
//   <n>                   a bare integer is the render scale (unchanged behavior)
// Unrecognized args are ignored. Headless implies the virtual clock and replay
// unless overridden.
void harness_init_from_args(int argc, char **argv);

bool         harness_is_headless(void);
bool         harness_is_debug(void);   // --debug: expose developer-only toggles
int          harness_renderscale(void);
rec_mode_t   harness_rec_mode(void);
clock_mode_t harness_clock_mode(void);

// --- virtual clock -------------------------------------------------------
// Advance the sim clock by ns. Called by delay()/udelay() every time the game
// asks to sleep, in every mode, so the sim clock counts nominal requested time.
void    harness_advance_ns(int64_t ns);
int64_t harness_sim_now_ns(void);
// True when delay()/udelay() must NOT really sleep.
bool    harness_clock_is_virtual(void);

// --- RNG seeds -----------------------------------------------------------
void harness_get_seeds(uint64_t *world, uint64_t *play);

// --- input shim (called from turbo.c) ------------------------------------
// keypressed(): in RECORD, record `real` and return it; in REPLAY, return the
// recorded result (and, headless, terminate cleanly when the stream is spent).
bool harness_keypressed(bool real);
// readkey(): in RECORD, record `real` and return it; in REPLAY, return the
// recorded value. `real` is computed by the caller only when not replaying.
char harness_readkey(char real);
// True while replaying, so turbo.c can skip the real (blocking) readkey path.
bool harness_is_replaying(void);

// --- digest --------------------------------------------------------------
// FNV-1a helpers, exposed so game/harness_state.h can hash scattered globals.
uint64_t harness_fnv_init(void);
uint64_t harness_fnv(uint64_t h, const void *data, size_t len);
// Hash the current framebuffer (pixels + palette/color/bkcolor).
uint64_t harness_hash_fb(void);
// Emit one tick's digests. In RECORD they are buffered; in REPLAY they are
// compared against the loaded golden and the first divergence is remembered.
void harness_tick(uint64_t sim_hash, uint64_t frame_hash);

// Flush record files / print replay summary, then exit(status) if headless.
void harness_finish(int status);

// --- external file isolation ---------------------------------------------
// The game's only external state is pilots.txt (the roster). Roster selection
// depends on pilot status, so a live, mutable pilots.txt makes replays
// non-reproducible. During record AND replay these route file access so a
// golden uses the fixed default roster and never persists -- goldens stay
// self-contained. Under REC_OFF (normal play) they are the real fopen calls.
FILE *harness_fopen_input(const char *path);   // NULL during record/replay
FILE *harness_fopen_output(const char *path);  // /dev/null during record/replay
