#pragma once
//
// Sim-state serialization for the replay harness (Phase 0).
//
// This header is textually #included into chopper2.c AFTER all the game globals
// are declared, so it can read them directly. It builds the FNV-1a "sim digest"
// -- the channel that must never change during a refactor (I-4). The frame
// digest (the framebuffer) is handled entirely in base/harness.c.
//
// Rules that keep this deterministic across a record run and a replay run:
//   * Never hash a pointer. hole.image[] holds malloc() addresses that differ
//     between processes; only the crater geometry (hx/hy/screen/size) is hashed.
//   * Only hash active entities (sold[1..totalmen], bomb[1..bombtotal],
//     craters 1..hole.total). Inactive slots are zero-initialized globals and
//     would be deterministic anyway, but hashing only live ones keeps the digest
//     meaningful and cheap.
//   * The small status arrays (building/deheli/eheli) are fully initialized in
//     ResetVars(), so their used ranges are hashed wholesale.
//
// The list is intentionally the state that decides mission outcomes: chopper /
// man / enemy kinematics, status/condition, the ammo triple, buildings, dead
// helis, step, timers, and the score input CalcDif.

#include "base/harness.h"
#include <string.h>

static uint64_t harness_sim_hash(void)
{
    uint64_t h = harness_fnv_init();
    #define H(v) h = harness_fnv(h, &(v), sizeof (v))

    // chopper
    H(x); H(y); H(xv); H(yv); H(mfall); H(fall); H(status); H(damage);
    H(landed); H(eject); H(bpower); H(under); H(auto_); H(splash);

    // munitions
    H(ammo); H(ammo2); H(ammo3); H(bombtotal);

    // the pilot on foot
    H(man.x); H(man.y); H(man.xv); H(man.yv);
    H(man.cond); H(man.time); H(man.eject); H(man.screen);

    // enemy helicopter
    H(enemyheli.x); H(enemyheli.y); H(enemyheli.xv); H(enemyheli.yv);
    H(enemyheli.alive); H(enemyheli.fall); H(curreheli); H(deadheli);

    // cruise missile (state fields only -- the struct also carries sprite art)
    H(cruise.x); H(cruise.y); H(cruise.xv); H(cruise.yv);
    H(cruise.alive); H(cruise.screen);

    // tank (same cruisetype)
    H(tank.x); H(tank.y); H(tank.xv); H(tank.yv);
    H(tank.alive); H(tank.screen);

    // plane
    H(pl.x); H(pl.y); H(pl.xv); H(pl.yv);
    H(pl.alive); H(pl.status); H(pl.engine); H(pl.fall);

    // world / mission state
    H(onscreen); H(step); H(side); H(time_); H(time2);
    H(mis); H(level); H(lvl);
    H(HitTotal); H(totalejects); H(totalmen);
    H(noise1); H(noise2); H(noise3);
    H(area); H(counter2); H(CalcDif);

    // scene is a pointer to a string literal -- hash its content, not the address
    if (scene) h = harness_fnv(h, scene, strlen(scene));

    // status arrays (fully initialized in ResetVars, used ranges are 1-based)
    for (int i = 1; i <= NumofBuildings; i++) H(building[i]);
    for (int i = 1; i <= 10; i++) { H(deheli[i]); H(eheli[i]); }

    // active soldiers
    for (int i = 1; i <= totalmen && i <= MaxSoldiers; i++) {
        H(sold[i].x); H(sold[i].y); H(sold[i].xv); H(sold[i].yv);
        H(sold[i].cond); H(sold[i].screen);
    }

    // active bombs / missiles
    for (int i = 1; i <= bombtotal && i <= MaxBomb; i++) {
        H(bomb[i].x); H(bomb[i].y); H(bomb[i].xv); H(bomb[i].yv);
        H(bomb[i].power); H(bomb[i].kind); H(bomb[i].dir);
    }

    // craters: geometry only, never the captured-pixel pointers
    H(hole.total);
    for (int i = 1; i <= hole.total && i <= MaxHoles; i++) {
        H(hole.hx[i]); H(hole.hy[i]); H(hole.screen[i]); H(hole.size[i]);
    }

    #undef H
    return h;
}

// Called once per mission tick (top of Main's while loop) and once after
// CalcTime() so the outcome-deciding CalcDif lands in the trail. Cheap when the
// harness is off -- the hashes are only computed when recording or replaying.
static inline void harness_game_tick(void)
{
    if (harness_rec_mode() == REC_OFF) return;
    harness_tick(harness_sim_hash(), harness_hash_fb());
}
