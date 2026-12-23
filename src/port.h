/* The live game's Buzzard stratagems, ported to HellForge's game build 25480438. What each file does:
 *   main.c     the mod's start, its events and its tick, and what is sent between players
 *   strikes.c  the two strikes: their rows (the live game's numbers) and the bombs they drop
 *   arc.c      where a bomb lands, worked out from its row's numbers (no game calls: tests/ runs it alone)
 *   bomber.c   the aircraft and the mini-nuke lying in the ground
 *   rearm.c    Buzzard Rearm */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hellforge_mod.h"
#include "assets.h"

#define PORT_BUILD 2

/* 0: the uses and times of a ship with no upgrades. 1: with the ship modules that change the Buzzard in the live game
 * (one more use of each strike, half the Mini-Nuke's cooldown, a rearm of 240 s in place of 300 s). */
#ifndef SHIP_UPGRADES
#define SHIP_UPGRADES 0
#endif

/* Every time below is on the call's own clock, in seconds: 0 is the moment the beacon's countdown ends. */
#define GONE_AFTER 1000.0f   /* metres past the beacon it is taken away at */
#define BAY_DROP 1.0f        /* metres from the aircraft's origin down to where a bomb is let go */
#define MAX_BOMBS 25

typedef enum { STRIKE_NUKE, STRIKE_NAPALM, STRIKE_COUNT } StrikeId;

typedef struct Strike
{
    const char* title;
    uint32_t uses;       /* per rearm */
    float cooldown, call_in;
    float linger;        /* seconds the beacon stays after its countdown */
    float height, speed; /* the aircraft's, metres above the beacon and metres per second */
    float over;          /* when it is right above the beacon */
    int bombs;
    float release, release_step; /* when the first bomb leaves the aircraft, and the time between two */
    float land, land_step;       /* when the first bomb lands, and the time between two */
    float near, row;     /* metres past the beacon the first bomb lands at, and between two along the line */
    float side;          /* metres between the three columns the bombs fall in */
    uint32_t type, bomb, impact, blast; /* the game's numbers for this mod's rows, filled in at start */
} Strike;
extern Strike g_strikes[STRIKE_COUNT];

/* One call of a strike, the same on every machine. */
typedef struct Call
{
    uint32_t strike, seed;
    float beacon[3], hx, hy; /* hx, hy: the unit direction of the flight, from the thrower to the beacon */
    float clock;             /* what the call's clock says as this is sent */
} Call;

/* One bomb of a call: a straight line at an even speed from the aircraft to where it lands. */
typedef struct Fall { float from[3], to[3], release, land; } Fall;

/* arc.c */
typedef struct Round { float speed, gravity, drag, calibre, mass; } Round; /* m/s, times 9.82, -, mm, g */
float ArcFall(const Round* r, float dx, float dz, float height, float* seconds);
int ArcAim(const Round* r, float lead, float height, float dir[2], float* seconds);

/* strikes.c */
int StrikesAdd(const HfApi* hf, HfMod* mod, uint32_t heading);
void StrikesRows(HfMod* mod);
void StrikesTick(HfMod* mod, float dt);
void StrikesStart(HfMod* mod, const Call* call);
void StrikesExplosion(HfMod* mod, const HfExplosionEvent* e);
void StrikesClear(void);
void BombFall(const Call* call, int n, Fall* out);

/* bomber.c */
void BomberStart(HfMod* mod, const Call* call);
void BomberTick(HfMod* mod, float dt);
void BomberClear(HfMod* mod);
void BombLies(HfMod* mod, const float at[3], const float dir[3], float seconds);
void BombLanded(HfMod* mod, uint32_t strike, const float at[3]);

/* rearm.c */
void RearmAdd(const HfApi* hf, HfMod* mod, uint32_t heading);
void RearmTick(HfMod* mod, float dt);
int RearmThrown(HfMod* mod, uint32_t type); /* 1: it was the Rearm */
void RearmClear(void);

/* main.c */
int IsHost(HfMod* mod);
