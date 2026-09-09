//
// Deterministic replay harness core (Phase 0). See base/harness.h for the why.
//
// This file owns the modes, the .rec / .digest files, the virtual clock
// accumulator, the input record/replay buffers, and the two-channel digest
// comparison. It knows nothing about the game's globals -- the sim-state hash
// is built in game/harness_state.h and handed to harness_tick().
//

#include "harness.h"
#include "shared.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <stdint.h>

// ---------------------------------------------------------------- modes ----
static bool         s_headless    = false;
static bool         s_debug       = false;
static int          s_renderscale = 3;
static rec_mode_t   s_rec         = REC_OFF;
static clock_mode_t s_clock       = CLK_PACED;

static char s_rec_path[1024];
static char s_digest_path[1024];

// ---------------------------------------------------------------- seeds ----
static uint64_t s_seed_world = 0x243F6A8885A308D3ULL;
static uint64_t s_seed_play  = 0x13198A2E03707344ULL;

// ------------------------------------------------------------ sim clock ----
static int64_t s_sim_ns = 0;

// -------------------------------------------------------- input buffers ----
// keypressed(): we record the total number of calls (the tick bound) and the
// ordinals at which the result was true (compact -- keys are sparse).
static uint32_t  s_kp_calls    = 0;   // record: running total; replay: bound
static uint32_t *s_kp_true     = NULL;
static size_t    s_kp_true_n   = 0, s_kp_true_cap = 0;

// readkey(): one recorded value per call, in call order.
static int      *s_rk          = NULL;
static size_t    s_rk_n        = 0, s_rk_cap = 0;

// replay cursors
static uint32_t  s_kp_idx        = 0;   // next keypressed ordinal
static size_t    s_kp_true_cur   = 0;
static size_t    s_rk_idx        = 0;   // next readkey ordinal

// ------------------------------------------------------------- digests ----
typedef struct { uint64_t sim, frame; } digest_t;
static digest_t *s_dig        = NULL;   // record: buffered; replay: expected
static size_t    s_dig_n      = 0, s_dig_cap = 0;
static size_t    s_tick       = 0;      // ticks emitted so far
// The two channels are tracked independently so the report can distinguish a
// deliberate frame-only change (re-baseline candidate) from a sim divergence
// (a real regression, or a gameplay change that needs a re-record). See §4.
static long      s_first_sim_div   = -1;
static long      s_first_frame_div = -1;
static bool      s_have_expected = false;
static bool      s_failed     = false;

// ------------------------------------------------------------- helpers ----
static void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n);
    if (!q) { fprintf(stderr, "harness: out of memory\n"); exit(3); }
    return q;
}

static void push_kp_true(uint32_t ord)
{
    if (s_kp_true_n == s_kp_true_cap) {
        s_kp_true_cap = s_kp_true_cap ? s_kp_true_cap * 2 : 256;
        s_kp_true = xrealloc(s_kp_true, s_kp_true_cap * sizeof *s_kp_true);
    }
    s_kp_true[s_kp_true_n++] = ord;
}

static void push_rk(int v)
{
    if (s_rk_n == s_rk_cap) {
        s_rk_cap = s_rk_cap ? s_rk_cap * 2 : 256;
        s_rk = xrealloc(s_rk, s_rk_cap * sizeof *s_rk);
    }
    s_rk[s_rk_n++] = v;
}

static void push_dig(uint64_t sim, uint64_t frame)
{
    if (s_dig_n == s_dig_cap) {
        s_dig_cap = s_dig_cap ? s_dig_cap * 2 : 4096;
        s_dig = xrealloc(s_dig, s_dig_cap * sizeof *s_dig);
    }
    s_dig[s_dig_n].sim = sim;
    s_dig[s_dig_n].frame = frame;
    s_dig_n++;
}

static void set_paths(const char *rec)
{
    snprintf(s_rec_path, sizeof s_rec_path, "%s", rec);
    snprintf(s_digest_path, sizeof s_digest_path, "%s", rec);
    size_t L = strlen(s_digest_path);
    if (L >= 4 && strcmp(s_digest_path + L - 4, ".rec") == 0)
        strcpy(s_digest_path + L - 4, ".digest");
    else
        snprintf(s_digest_path + L, sizeof s_digest_path - L, ".digest");
}

// ----------------------------------------------------------- file load ----
static void load_expected_digest(void)
{
    FILE *f = fopen(s_digest_path, "rb");
    if (!f) return;                 // no golden yet -> replay will bootstrap one
    unsigned long tick;
    unsigned long long sim, frame;
    while (fscanf(f, "%lu %llx %llx", &tick, &sim, &frame) == 3)
        push_dig(sim, frame);
    fclose(f);
    s_have_expected = (s_dig_n > 0);
    // The buffered digests now hold the EXPECTED golden; reset the write count
    // so record-vs-replay bookkeeping stays separate (replay never re-writes it
    // when expected values are present).
}

static void load_rec(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "harness: cannot open replay file %s\n", path); exit(2); }

    char line[65536];
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "world ", 6) == 0) {
            s_seed_world = strtoull(line + 6, NULL, 0);
        } else if (strncmp(line, "play ", 5) == 0) {
            s_seed_play = strtoull(line + 5, NULL, 0);
        } else if (strncmp(line, "kp_calls ", 9) == 0) {
            s_kp_calls = (uint32_t) strtoul(line + 9, NULL, 0);
        } else if (strncmp(line, "kp_true", 7) == 0) {
            char *p = line + 7;
            while (*p) {
                while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
                if (!*p) break;
                char *end;
                unsigned long v = strtoul(p, &end, 0);
                if (end == p) break;
                push_kp_true((uint32_t) v);
                p = end;
            }
        } else if (strncmp(line, "rk ", 3) == 0) {
            // "rk <ord> <val>" -- ord is implicit (order) but recorded for clarity
            unsigned long ord; long val;
            if (sscanf(line + 3, "%lu %ld", &ord, &val) == 2)
                push_rk((int) val);
        }
    }
    fclose(f);
    load_expected_digest();
}

// ----------------------------------------------------------- file save ----
static void write_rec(void)
{
    FILE *f = fopen(s_rec_path, "wb");
    if (!f) { fprintf(stderr, "harness: cannot write %s\n", s_rec_path); return; }
    fprintf(f, "CHOPPER258-REC 1\n");
    fprintf(f, "world %llu\n", (unsigned long long) s_seed_world);
    fprintf(f, "play %llu\n",  (unsigned long long) s_seed_play);
    fprintf(f, "kp_calls %u\n", s_kp_calls);
    for (size_t i = 0; i < s_kp_true_n; ) {
        fprintf(f, "kp_true");
        for (size_t j = 0; j < 32 && i < s_kp_true_n; j++, i++)
            fprintf(f, " %u", s_kp_true[i]);
        fprintf(f, "\n");
    }
    for (size_t i = 0; i < s_rk_n; i++)
        fprintf(f, "rk %zu %d\n", i, s_rk[i]);
    fclose(f);
}

static void write_digest(void)
{
    FILE *f = fopen(s_digest_path, "wb");
    if (!f) { fprintf(stderr, "harness: cannot write %s\n", s_digest_path); return; }
    for (size_t t = 0; t < s_dig_n; t++)
        fprintf(f, "%zu %016llx %016llx\n", t,
                (unsigned long long) s_dig[t].sim,
                (unsigned long long) s_dig[t].frame);
    fclose(f);
}

static void harness_atexit(void) { harness_finish(0); }

// ---------------------------------------------------------------- init ----
void harness_init_from_args(int argc, char **argv)
{
    const char *rec = NULL, *rep = NULL;
    bool force_virtual = false, force_paced = false, seed_explicit = false;
    uint64_t seed_val = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if      (strcmp(a, "--headless") == 0) s_headless = true;
        else if (strcmp(a, "--debug")    == 0) s_debug = true;
        else if (strcmp(a, "--virtual")  == 0) force_virtual = true;
        else if (strcmp(a, "--paced")    == 0) force_paced = true;
        else if (strcmp(a, "--record") == 0 && i + 1 < argc) rec = argv[++i];
        else if (strcmp(a, "--replay") == 0 && i + 1 < argc) rep = argv[++i];
        else if (strcmp(a, "--seed")   == 0 && i + 1 < argc) {
            seed_explicit = true; seed_val = strtoull(argv[++i], NULL, 0);
        } else {
            int n = atoi(a);
            if (n > 0) s_renderscale = n;   // preserve original render-scale arg
        }
    }

    if (rec && rep) {
        fprintf(stderr, "harness: --record and --replay are mutually exclusive\n");
        exit(2);
    }
    if (rec) { s_rec = REC_RECORD; set_paths(rec); }
    else if (rep) { s_rec = REC_REPLAY; set_paths(rep); }

    if (force_virtual)                         s_clock = CLK_VIRTUAL;
    else if (force_paced)                      s_clock = CLK_PACED;
    else if (s_headless || s_rec == REC_REPLAY) s_clock = CLK_VIRTUAL;
    else                                       s_clock = CLK_PACED;

    if (s_rec == REC_REPLAY) {
        load_rec(rep);              // seeds + input come from the recording
    } else {
        uint64_t base;
        if (seed_explicit) {
            base = seed_val;
        } else {
            base = (uint64_t) time(NULL) * 2654435761ULL
                 ^ ((uint64_t) getpid() << 21)
                 ^ (uint64_t) (uintptr_t) &base;
        }
        s_seed_world = base ^ 0x9E3779B97F4A7C15ULL;
        s_seed_play  = base ^ 0xC2B2AE3D27D4EB4FULL;
        if (s_seed_world == 0) s_seed_world = 0x243F6A8885A308D3ULL;
        if (s_seed_play  == 0) s_seed_play  = 0x13198A2E03707344ULL;
    }

    if (s_rec == REC_RECORD)
        atexit(harness_atexit);
}

bool         harness_is_headless(void) { return s_headless; }
bool         harness_is_debug(void)    { return s_debug; }
int          harness_renderscale(void) { return s_renderscale; }
rec_mode_t   harness_rec_mode(void)    { return s_rec; }
clock_mode_t harness_clock_mode(void)  { return s_clock; }
bool         harness_is_replaying(void){ return s_rec == REC_REPLAY; }

// --------------------------------------------------------------- clock ----
void    harness_advance_ns(int64_t ns) { if (ns > 0) s_sim_ns += ns; }
int64_t harness_sim_now_ns(void)       { return s_sim_ns; }
bool    harness_clock_is_virtual(void) { return s_clock == CLK_VIRTUAL; }

// --------------------------------------------------------------- seeds ----
void harness_get_seeds(uint64_t *world, uint64_t *play)
{
    if (world) *world = s_seed_world;
    if (play)  *play  = s_seed_play;
}

// --------------------------------------------------------------- input ----
bool harness_keypressed(bool real)
{
    switch (s_rec) {
    case REC_OFF:
        return real;
    case REC_RECORD: {
        uint32_t ord = s_kp_calls++;
        if (real) push_kp_true(ord);
        return real;
    }
    case REC_REPLAY:
        if (s_kp_idx >= s_kp_calls) {   // recording is spent
            harness_finish(s_failed ? 1 : 0);
            return false;               // (reached only when not headless)
        }
        {
            uint32_t ord = s_kp_idx++;
            if (s_kp_true_cur < s_kp_true_n && s_kp_true[s_kp_true_cur] == ord) {
                s_kp_true_cur++;
                return true;
            }
            return false;
        }
    }
    return real;
}

char harness_readkey(char real)
{
    switch (s_rec) {
    case REC_OFF:
        return real;
    case REC_RECORD:
        push_rk((int) real);
        return real;
    case REC_REPLAY:
        if (s_rk_idx >= s_rk_n) {
            harness_finish(s_failed ? 1 : 0);
            return 0;
        }
        return (char) s_rk[s_rk_idx++];
    }
    return real;
}

// -------------------------------------------------------------- digest ----
uint64_t harness_fnv_init(void) { return 1469598103934665603ULL; }

uint64_t harness_fnv(uint64_t h, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *) data;
    for (size_t i = 0; i < len; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

uint64_t harness_hash_fb(void)
{
    uint64_t h = harness_fnv_init();
    h = harness_fnv(h, fb.pixels, sizeof fb.pixels);
    h = harness_fnv(h, &fb.palette, sizeof fb.palette);
    h = harness_fnv(h, &fb.color,   sizeof fb.color);
    h = harness_fnv(h, &fb.bkcolor, sizeof fb.bkcolor);
    return h;
}

void harness_tick(uint64_t sim_hash, uint64_t frame_hash)
{
    if (s_rec == REC_OFF) return;

    if (s_rec == REC_RECORD) {
        push_dig(sim_hash, frame_hash);
        s_tick++;
        return;
    }

    // REPLAY
    if (s_have_expected) {
        if (s_tick < s_dig_n) {
            digest_t e = s_dig[s_tick];
            if (e.sim != sim_hash && s_first_sim_div < 0) {
                s_first_sim_div = (long) s_tick;
                s_failed = true;
                fprintf(stderr, "SIM DIVERGENCE at tick %zu: expected %016llx got %016llx\n",
                        s_tick, (unsigned long long) e.sim, (unsigned long long) sim_hash);
            }
            if (e.frame != frame_hash && s_first_frame_div < 0) {
                s_first_frame_div = (long) s_tick;
                s_failed = true;
                fprintf(stderr, "FRAME divergence at tick %zu: expected %016llx got %016llx\n",
                        s_tick, (unsigned long long) e.frame, (unsigned long long) frame_hash);
            }
        }
    } else {
        push_dig(sim_hash, frame_hash);   // bootstrap a golden from a bare .rec
    }
    s_tick++;
}

// --------------------------------------------------------------- finish ----
void harness_finish(int status)
{
    static bool done = false;
    if (done) { if (s_headless) exit(status); return; }
    done = true;

    if (s_rec == REC_RECORD) {
        write_rec();
        write_digest();
        fprintf(stderr, "harness: recorded %u ticks to %s (+ %s)\n",
                s_kp_calls, s_rec_path, s_digest_path);
    } else if (s_rec == REC_REPLAY) {
        if (!s_have_expected) {
            write_digest();
            fprintf(stderr, "harness: bootstrapped golden %s (%zu ticks)\n",
                    s_digest_path, s_dig_n);
        } else if (s_failed) {
            if (s_first_sim_div >= 0) {
                // Sim moved: a real regression, or a deliberate gameplay change
                // that requires a re-record (never a plain frame re-baseline).
                fprintf(stderr, "REPLAY FAIL: SIM diverged at tick %ld (of %zu); "
                        "frame %s. The sim channel is the invariant -- investigate, "
                        "or re-record if the gameplay change was intended.\n",
                        s_first_sim_div, s_dig_n,
                        s_first_frame_div >= 0 ? "also moved" : "clean");
            } else {
                // Frame-only: sim held across the whole trail. If the visual change
                // was intended (HUD/art), re-baseline the frame digest; otherwise
                // it is a rendering regression.
                fprintf(stderr, "REPLAY FAIL: FRAME-only divergence, first at tick %ld "
                        "(of %zu); SIM clean across all %zu ticks. If the visual change "
                        "was intended, re-baseline the frame digest; else it is a "
                        "rendering regression.\n",
                        s_first_frame_div, s_dig_n, s_dig_n);
            }
            status = 1;
        } else if (s_tick != s_dig_n) {
            // Replay ended (usually a recorded Esc/Q) before reproducing every
            // golden tick, or ran past them -- a control-flow divergence.
            fprintf(stderr, "REPLAY FAIL: replayed %zu ticks, golden has %zu "
                    "[kp %u/%u, rk %zu/%zu]\n",
                    s_tick, s_dig_n, s_kp_idx, s_kp_calls, s_rk_idx, s_rk_n);
            status = 1;
        } else {
            fprintf(stderr, "REPLAY OK: %zu ticks matched\n", s_tick);
            status = 0;
        }
    }

    if (s_headless) exit(status);
}

// --- external file isolation ---------------------------------------------
FILE *harness_fopen_input(const char *path)
{
    // Record and replay must not depend on ambient files (pilots.txt), so the
    // roster falls back to its built-in defaults. Normal play reads the file.
    if (s_rec != REC_OFF) return NULL;
    return fopen(path, "rb");
}

FILE *harness_fopen_output(const char *path)
{
    // Record and replay must not persist to the real save; discard the write.
    if (s_rec != REC_OFF) return fopen("/dev/null", "wb");
    return fopen(path, "wb");
}
