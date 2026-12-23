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

#define PORT_BUILD 1

/* 0: the uses and times of a ship with no upgrades. 1: with the ship modules that change the Buzzard in the live game
 * (one more use of each strike, half the Mini-Nuke's cooldown, a rearm of 240 s in place of 300 s). */
#ifndef SHIP_UPGRADES
#define SHIP_UPGRADES 0
#endif

#define DROP_HEIGHT 180.0f   /* metres above the beacon a bomb leaves the aircraft at */
#define BAY_DROP 1.0f        /* metres from the aircraft's origin down to where a bomb is let go */
#define ARRIVE_SECONDS 3.0f  /* the aircraft's flight in. The game tells the mod of a call as its countdown ends, so the
                              * countdown is this much shorter than the call-in time and the first bomb is on time */

typedef enum { STRIKE_NUKE, STRIKE_NAPALM, STRIKE_COUNT } StrikeId;

typedef struct Strike
{
    const char* title;
    uint32_t uses;       /* per rearm */
    float cooldown, call_in;
    int bombs;
    float spacing, interval; /* metres and seconds between two bombs */
    float scatter;       /* metres a bomb may land to either side of the line */
    float lead;          /* metres before its target a bomb leaves the aircraft */
    float linger;        /* seconds the beacon stays after the last bomb */
    uint32_t type, bomb, impact, blast; /* the game's numbers for this mod's rows, filled in at start */
} Strike;
extern Strike g_strikes[STRIKE_COUNT];

/* One call of a strike, the same on every machine. */
typedef struct Call
{
    uint32_t strike, seed;
    float beacon[3], hx, hy; /* hx, hy: the unit direction of the line, away from the thrower */
} Call;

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
float StrikeSpeed(const Strike* s); /* the aircraft's, over its line */

/* bomber.c */
void BomberStart(HfMod* mod, const Call* call);
void BomberTick(HfMod* mod, float dt);
void BomberClear(HfMod* mod);
void BombLies(HfMod* mod, const float at[3], const float dir[3], float seconds);

/* rearm.c */
void RearmAdd(const HfApi* hf, HfMod* mod, uint32_t heading);
void RearmTick(HfMod* mod, float dt);
int RearmThrown(HfMod* mod, uint32_t type); /* 1: it was the Rearm */
void RearmClear(void);

/* main.c */
extern uint32_t g_self; /* this player's entity, 0 while not known */
int IsHost(HfMod* mod);
int EntityPosition(HfMod* mod, uint32_t entity, float out[3]);
