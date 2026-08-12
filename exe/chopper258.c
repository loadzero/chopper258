//
// The entrypoint and main loop of the chopper3 project.
// note: This is the main thread.
//
// The main thread handles interfacing with SDL, and currently communicates with the game thread
// by reading the framebuffer, and writing input down a pipe.
//
// For game code see: base/chopper2.cpp

#include "base/shared.h"
#include "base/sdl.h"
#include "base/input.h"
#include "base/sound.h"
#include "base/render.h"
#include "base/harness.h"
#include "base/turbo.h"

#include <stdio.h>
#include <signal.h>
#include <sys/time.h>
#include <time.h>
#include <execinfo.h>
#include <unistd.h>
#include <assert.h>
#include <pthread.h>

int64_t basenanos; // initted at main
int frames;

pthread_t game_thread;

int64_t clocknanos();
static void run_game_thread();

int main(int argc, char **argv)
{
    harness_init_from_args(argc, argv);

    // Seed the two RNG streams (I-5) from the harness before any game code runs.
    {
        uint64_t world, play;
        harness_get_seeds(&world, &play);
        rng_set_seeds(world, play);
    }

    basenanos = clocknanos();

    // Headless: no SDL window, no audio thread. Drive the game thread's entry
    // point directly on this thread; a replay runs to input exhaustion and the
    // harness exit()s with a pass/fail status.
    if (harness_is_headless())
    {
        if (harness_rec_mode() == REC_RECORD)
        {
            fprintf(stderr, "harness: --record needs a live keyboard; "
                            "run it without --headless\n");
            return 2;
        }

        font_init();      // glyph metrics feed the framebuffer, so still needed
        gamecode(NULL);
        return 0;         // gamecode does not otherwise return
    }

    input_init();
    font_init();
    render_init(harness_renderscale());
    sound_init();

    run_game_thread();

    while (true)
    {
        frames++;

        input();
        render();
    }
}

static void run_game_thread()
{
    int rc = pthread_create(&game_thread, NULL, gamecode, NULL);
    assert(rc == 0);
}

int64_t rawclocknanos()
{
    struct timespec ts;
    clock_gettime( CLOCK_MONOTONIC_RAW, &ts);
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int64_t clocknanos()
{
    return rawclocknanos() - basenanos;
}

int64_t epochnanos()
{
    struct timeval tv;
    int rc = gettimeofday(&tv, NULL);
    (void)(rc);

    return tv.tv_sec * 1000000000LL + tv.tv_usec * 1000;
}

int64_t threadnanos()
{
    struct timespec ts;
    clock_gettime( CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

#ifndef NDEBUG
void logprintf(const char* fmt, ...)
{
    char buf[4096];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, 4096, fmt, ap);
    va_end(ap);

    int64_t nanos = clocknanos();
    printf("%ld.%09ld %s", nanos / 1000000000, nanos % 1000000000, buf);
}
#endif
