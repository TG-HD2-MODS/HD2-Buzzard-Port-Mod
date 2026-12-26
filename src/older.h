/* What HellForge 0.5.0 (mod SDK 20) does not have and this mod needs. The names and layouts are those of the newer SDK (hellforge_world.h,
 * MIT-0), so the rest of the mod reads as it does there. older.c does the work, on game build 25480438. */
#pragma once
#include "hellforge_mod.h"

/* ---- game functions this HellForge does not name ---- */
typedef void (*HfFn_UseListStratagem)(uint64_t unused, uint64_t peer, const uint32_t* use, const float* where, uint8_t flag);
typedef void (*HfFn_StartStratagemCooldown)(void* history, uint64_t peer, uint32_t slot, uint8_t stamp, float cooldown);
typedef void (*HfFn_UpdateHudStratagemList)(uint8_t* list, float step, uint32_t player, float fade);
typedef enum { HOOK_USE_LIST_STRATAGEM, HOOK_START_STRATAGEM_COOLDOWN, HOOK_UPDATE_HUD_STRATAGEM_LIST, HOOK_COUNT } HookId;
void HookLater(HookId id, void* detour, void** original, const char* without); /* goes in once the game's code can be read; without: what to log if it never does */
void OlderTick(HfMod* mod, float dt);

/* ---- the engine's calls on units that HellForge 0.5.0 lists but refuses to give out: it keeps the first 512 names of its list only ---- */
typedef enum { UNIT_ALIVE, UNIT_WORLD_POSE, UNIT_HAS_NODE, UNIT_NODE, UNIT_CALLS } UnitCall;
uintptr_t FindUnitCall(HfMod* mod, UnitCall call); /* 0: its code is not the known one (logged once) */
static inline HfFn_UnitAlive UnitAliveCall(HfMod* mod) { return (HfFn_UnitAlive)FindUnitCall(mod, UNIT_ALIVE); }
static inline HfFn_UnitWorldPose UnitWorldPoseCall(HfMod* mod) { return (HfFn_UnitWorldPose)FindUnitCall(mod, UNIT_WORLD_POSE); }
static inline HfFn_UnitHasNode UnitHasNodeCall(HfMod* mod) { return (HfFn_UnitHasNode)FindUnitCall(mod, UNIT_HAS_NODE); }
static inline HfFn_UnitNode UnitNodeCall(HfMod* mod) { return (HfFn_UnitNode)FindUnitCall(mod, UNIT_NODE); }

/* ---- the entities near a point, nearest first. How many were written; none outside a mission ---- */
#define HF_FIND_HOSTILE 0x1u  /* a faction mask without the Helldivers' bit, or none and an enemy's type */
#define HF_FIND_FRIENDLY 0x2u /* a faction mask with the Helldivers' bit */
#define HF_FIND_NEUTRAL 0x4u  /* the rest */
#define HF_FIND_ANY 0x7u
typedef struct HfEntityQuery
{
    uint32_t size, sides; /* sides: HF_FIND_... */
    float centre[3], radius;
    uint64_t resource;    /* only entities of this type; 0: any */
} HfEntityQuery;
typedef struct HfFoundEntity
{
    uint32_t entity, unit;
    uint64_t resource;
    float position[3], distance;
    int32_t health;
} HfFoundEntity;
uint32_t FindEntities(HfMod* mod, const HfEntityQuery* q, HfFoundEntity* out, uint32_t most);

/* ---- a particle effect that stays where it is put. The engine's id, 0: none ---- */
uint32_t PlayParticles(HfMod* mod, uint64_t particles, const float at[3]);

/* ---- the game's own text for an id ---- */
int TextsReady(HfMod* mod);                               /* 1: SetText works */
int SetText(HfMod* mod, uint32_t id, const char* text);   /* the text is not copied, so it has to stay. 0: done */

/* ---- fields of the game's rows this HellForge does not name ---- */
#define EXPLOSION_FIRE(row) (*(uint32_t*)((uint8_t*)(row) + 0x60))   /* fire_template: the fire it leaves */
#define PROJECTILE_CALIBRE(row) (*(float*)((uint8_t*)(row) + 0x18))  /* caliber, mm */
