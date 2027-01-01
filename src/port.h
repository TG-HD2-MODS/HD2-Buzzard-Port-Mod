/* The live game's Buzzard stratagems, ported to HellForge's game build 25480438. What each file does:
 *   main.c     the mod's start, its events and its tick, and what is sent between players
 *   strikes.c  the strikes: their rows, and the bombs, missiles and rounds they send down
 *   arc.c      where a bomb lands, worked out from its row's numbers (no game calls: tests/ runs it alone)
 *   bomber.c   the aircraft, and the bombs and missiles as they are seen
 *   missiles.c the pursuit missiles' steering
 *   rearm.c    Buzzard Rearm, and the cooldown one player's strikes share
 *   antiair.c  what the stratagem list shows near an Anti-Air Emplacement, for the log
 *   voice.c    the pilot on the radio: his lines, read from the live game (voicebank.c), and when he says them
 *   settings.c what a player can change, where it is kept, and whose counts in co-op
 *   menu.c     the same in the Vanilla Plus Megapack's Mod Options Menu
 *   older.c    what HellForge 0.5.0 does not have: hooks by address, the entities near a point, effects, the game's texts */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hellforge_mod.h"
#include "assets.h"
#include "older.h"

#define PORT_VERSION "Version 1.1"

/* 0: the uses and times of a ship with no upgrades. 1: with the ship modules that change the Buzzard in the live game
 * (one more use of each strike, half the Mini-Nuke's cooldown, a rearm of 240 s in place of 300 s). */
#ifndef SHIP_UPGRADES
#define SHIP_UPGRADES 0
#endif

#define AFTER_START 0.95f    /* seconds of the countdown gone when the game counts the use */
#define CALL_IN_LEAST 5.0f   /* a call-in time a player can choose: the first bomb leaves the aircraft 3.2 s before it ends */
#define CALL_IN_MOST 60.0f

/* Every time below is on the call's own clock, in seconds: 0 is the moment the beacon's countdown ends. */
#define GONE_AFTER 1000.0f   /* metres past the beacon it is taken away at */
#define BAY_DROP 1.0f        /* metres from the aircraft's origin down to where a bomb is let go */
#define MAX_BOMBS 50
#define MAX_BURSTS 16     /* cases of missiles: four each, and MAX_SHOTS is room for two strikes of these */

#define ROW_LIST 0x37CB600u /* game.dll: the vanilla stratagems' rows, by type */
#define ROW_SIZE 400u
#define EMPTY_BOX 0x09F0FA5A99510465ull /* an invisible trigger box: what a call sends that this mod does the work of */

typedef enum { STRIKE_NUKE, STRIKE_NAPALM, STRIKE_BOMBS, STRIKE_MISSILES, STRIKE_STRAFE, STRIKE_SMOKE, STRIKE_GAS, STRIKE_500KG, STRIKE_COUNT } StrikeId;

typedef struct Strike
{
    const char *title, *name; /* name: the stratagem's own, filled in at start */
    uint32_t uses;       /* per rearm */
    float cooldown, call_in;
    float linger;        /* seconds the beacon stays after its countdown */
    float height, speed; /* the aircraft's, metres above the beacon and metres per second */
    float over;          /* when it is right above the beacon */
    int bombs;           /* those that fall and are seen to */
    int split;           /* missiles in each, let out `open` metres above the beacon; 0: it is a bomb that lands */
    float open;
    float fuse;          /* seconds a bomb lies in the ground before its blast; 0: it goes off as it lands */
    int rounds;          /* fired by the guns in place of bombs, if a call does not say otherwise (StrafeOf); release and near are then the rounds' */
    float release, release_step; /* when the first bomb leaves the aircraft, and the time between two */
    float land, land_step;       /* when the first bomb lands, and the time between two */
    float near, row;     /* metres past the beacon the first bomb lands at, and between two along the line */
    float side;          /* metres between the three columns the bombs fall in */
    uint32_t flyby, flyby_stop;           /* sound events, on the aircraft */
    uint32_t incoming, incoming_stop;     /* and under the beacon; the stop as the first lands, 0: that sound ends it itself */
    float incoming_at;                    /* the clock the incoming one starts at, or as the call does if that is later */
    uint32_t type, bomb, impact, blast; /* the game's numbers for this mod's rows, filled in at start */
} Strike;
extern Strike g_strikes[STRIKE_COUNT];

/* One call of a strike, the same on every machine. */
typedef struct Call
{
    uint32_t strike, seed;
    float beacon[3], hx, hy; /* hx, hy: the unit direction of the flight, from the thrower to the beacon */
    float clock;             /* what the call's clock says as this is sent */
    float length, duration;  /* a strafing run's: the metres along the ground its rounds cover, and the seconds it fires for */
    uint32_t bombs;          /* the thrower's number of them (of cases, for missiles); 0 on a strafing run */
} Call;

/* The strafing run: what it is if the player does not change it, and how far they can. */
#define STRAFE_LENGTH 80.0f
#define STRAFE_LENGTH_LEAST 20.0f
#define STRAFE_LENGTH_MOST 300.0f
#define STRAFE_SECONDS 1.0f
#define STRAFE_SECONDS_LEAST 0.5f
#define STRAFE_SECONDS_MOST 3.0f

/* One strafing run, worked out from its call. */
typedef struct Strafe
{
    int rounds;
    float row;        /* metres between two rounds along the line */
    float seconds;
    float drop, over; /* metres the aircraft comes down as it fires, and when it is right above the beacon */
} Strafe;

/* A strike's explosion as a player can change it. */
typedef struct BlastValues { float damage, inner, outer, shockwave; int percent; } BlastValues; /* damage under 0: it has none of its own; percent: of the vanilla row's */

/* One bomb of a call: a straight line at an even speed from the aircraft to where it lands. */
typedef struct Fall { float from[3], to[3], release, land; } Fall;

/* Where the aircraft of a call is and which way its nose points. */
typedef struct Flight { float at[3], forward[3]; } Flight;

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
int StrikeAsOrbital(HfMod* mod, uint32_t type); /* its row is an orbital's again, for as long as a call to the game takes. 1: it was an Eagle's, so StrikeAsEagle is due */
void StrikeAsEagle(HfMod* mod, uint32_t type);
int IsEagle(HfMod* mod, uint32_t type); /* one of the game's own */
void BombFall(const Call* call, int n, Fall* out);
void FlightAt(const Call* call, float clock, Flight* out);
Strafe StrafeOf(const Call* call);
float OverAt(const Call* call); /* when the aircraft is right above the beacon */
int StrikesBlastBase(int strike, BlastValues* out); /* 0: its explosion is not one to change */
void StrikesBlast(HfMod* mod, int strike, const BlastValues* v);

/* bomber.c */
void BomberStart(HfMod* mod, const Call* call);
void BomberTick(HfMod* mod, float dt);
void BomberClear(HfMod* mod);
void BombLies(HfMod* mod, uint32_t strike, const float at[3], const float dir[3], float seconds);
void BombLanded(HfMod* mod, uint32_t strike, const float at[3]);

uint32_t MissileSeen(HfMod* mod, uint32_t unit, const float at[3], const float dir[3]); /* the unit it is drawn as; 0 starts one */
void MissileGone(HfMod* mod, uint32_t unit);

/* missiles.c */
void MissilesStart(const Call* call);
void MissileLaunched(const float ground[3]);
void MissilesTick(HfMod* mod, float dt);
void MissilesClear(HfMod* mod);

/* rearm.c */
/* A stratagem a player has with them, in their record of the PlayerHistory (game build 25480438). */
#define SLOTS_MAX 32u
typedef struct Slot
{
    uint32_t type, uses;
    uint8_t unknown_08[0x10];
    uint64_t cooldown_end; /* microseconds, on the game's clock */
    uint64_t arrival;      /* when the last call arrives, which the cooldown is counted from */
    uint8_t unknown_28[0x8];
} Slot;
_Static_assert(sizeof(Slot) == 0x30 && offsetof(Slot, cooldown_end) == 0x18, "a slot's layout");
const Strike* StrikeOf(uint32_t type); /* NULL: the stratagem is not one of the strikes */
void SharedCooldownHook(void);
uint32_t SlotTypes(HfMod* mod, uint32_t* out, uint32_t most); /* what this player has with them, in the list's order */
void RearmAdd(const HfApi* hf, HfMod* mod, uint32_t heading);
void RearmTick(HfMod* mod, float dt);
int RearmThrown(HfMod* mod, uint32_t type); /* 1: it was the Rearm */
float SlotArrival(HfMod* mod, uint32_t type); /* seconds until the call last made of a stratagem arrives, as its slot says. Under 0: not known */
void RearmClear(void);
void RearmLanded(void); /* the mission has begun for this player */

int RearmStrikes(HfMod* mod); /* how many Buzzard strikes this player has with them */
int SmokeCarried(HfMod* mod);

/* antiair.c */
void AntiAirHook(void);
void AntiAirTick(HfMod* mod, float dt);
void AntiAirClear(void);

/* voice.c */
void VoiceRead(const HfApi* hf, HfMod* mod);
void VoiceTick(HfMod* mod, float dt);
void VoiceStart(const Call* call);
void VoiceRearm(int back); /* 0: the aircraft leaves to rearm, 1: it is back */
void VoiceLanded(HfMod* mod);
void VoiceClear(void);
int VoiceLibrary(const char* line, char* out, size_t size);

/* settings.c */
void SettingsAdd(const HfApi* hf, HfMod* mod);
void SettingsRows(void);
void SettingsTick(HfMod* mod, float dt);
void SettingsCall(Call* call);
int SettingsSound(const Call* call);
float CallIn(int strike); /* the countdown the player has chosen, in seconds */

/* main.c */
int IsHost(HfMod* mod);
int CallsSeen(void);
int PlayerPosition(HfMod* mod, float out[3]); /* 0: not known */
