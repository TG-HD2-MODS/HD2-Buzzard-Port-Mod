/* HellForge 0.5.0 has no calls for these, so they are done here with what it has: hooks by address, reads of the game's memory and the
 * engine's own functions. Every function is checked against its known first bytes before it is hooked or called. */
#include <stdlib.h>
#include "older.h"
#include "port.h"
#include "sides.h"

/* ---- hooks by address ------------------------------------------------------------------------------------------ */
#define WAIT_FOR_CODE 60.0f /* seconds: the game's code is decoded some time after it starts */

static const struct { const char* name; uint32_t rva; const char* code; } kHooks[HOOK_COUNT] = {
    [HOOK_USE_LIST_STRATAGEM] = {"UseListStratagem", 0x66E6D0u,
        "40 55 53 41 54 41 55 41 56 48 8D 6C 24 D1 48 81 EC D0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 FF 4C"},
    [HOOK_START_STRATAGEM_COOLDOWN] = {"StartStratagemCooldown", 0x135C2C0u,
        "40 53 41 54 41 57 48 83 EC 40 48 8B D9 45 8B E0 33 C9 4C 8B FA 44 8B 93 00 D2 02 00 45 85 D2 0F 84 D4 02 00"},
    [HOOK_UPDATE_HUD_STRATAGEM_LIST] = {"UpdateHudStratagemList", 0x1834A10u,
        "40 53 55 56 57 41 56 48 81 EC C0 00 00 00 44 3B 05 ?? ?? ?? ?? 41 8B D8 0F 29 BC 24 A0 00 00 00 48 8B F1 44"},
};
static struct { void* detour; void** original; const char* without; int waiting; } g_hooks[HOOK_COUNT];
static float g_waited;

void HookLater(HookId id, void* detour, void** original, const char* without)
{
    g_hooks[id].detour = detour;
    g_hooks[id].original = original;
    g_hooks[id].without = without;
    g_hooks[id].waiting = 1;
}

void OlderTick(HfMod* mod, float dt)
{
    const HfApi* hf = HF_API(mod);
    size_t size = 0;
    int waiting = 0;
    for (int i = 0; i < HOOK_COUNT; i++) waiting |= g_hooks[i].waiting;
    if (!waiting) return;
    g_waited += dt;
    const uintptr_t game = hf->module_base("game.dll", &size);
    for (int i = 0; i < HOOK_COUNT; i++)
    {
        if (!g_hooks[i].waiting) continue;
        const int known = game != 0 && hf->code_matches(game + kHooks[i].rva, kHooks[i].code);
        if (!known && g_waited < WAIT_FOR_CODE) continue;
        g_hooks[i].waiting = 0;
        if (!known) hf->log(mod, "%s: %s is not the known one", g_hooks[i].without, kHooks[i].name);
        else if (hf->hook_ex(mod, game + kHooks[i].rva, g_hooks[i].detour, g_hooks[i].original, 0) != 0) hf->log(mod, "%s: %s", g_hooks[i].without, hf->last_log(mod));
        else hf->log(mod, "%s is hooked", kHooks[i].name);
    }
}

/* ---- the engine's calls on units -------------------------------------------------------------------------------- */
static const struct { const char* name; uint32_t rva; const char* code; } kUnitCalls[UNIT_CALLS] = { /* in helldivers2.exe */
    [UNIT_ALIVE] = {"UnitAlive", 0x1FEEB0u, "48 83 EC 28 E8 07 EA E9 FF 48 85 C0 0F 95 C0 48 83 C4 28 C3"},
    [UNIT_WORLD_POSE] = {"UnitWorldPose", 0x1FD220u, "40 53 48 83 EC 20 48 63 DA E8 92 06 EA FF 48 8B C8 4C 8B 00 41 FF 90 E8 00 00 00 48 8B CB 48 C1"},
    [UNIT_HAS_NODE] = {"UnitHasNode", 0x1FE590u, "40 53 48 83 EC 20 8B DA E8 23 F3 E9 FF 48 8B C8 4C 8B 00 41 FF 90 E8 00 00 00 33 C9 44 8B 40 10"},
    [UNIT_NODE] = {"UnitNode", 0x1FE5E0u, "40 53 48 83 EC 20 8B DA E8 D3 F2 E9 FF 48 8B C8 4C 8B 00 41 FF 90 E8 00 00 00 48 8B D0 33 C0 44"},
};

uintptr_t FindUnitCall(HfMod* mod, UnitCall call)
{
    static uintptr_t found[UNIT_CALLS];
    static int logged[UNIT_CALLS];
    const HfApi* hf = HF_API(mod);
    size_t size = 0;
    if (found[call] != 0) return found[call];
    const uintptr_t exe = hf->module_base("helldivers2.exe", &size);
    if (exe != 0 && hf->code_matches(exe + kUnitCalls[call].rva, kUnitCalls[call].code)) found[call] = exe + kUnitCalls[call].rva;
    if (!logged[call] || found[call] != 0) hf->log(mod, "%s: %s", kUnitCalls[call].name, found[call] != 0 ? "found" : "its code is not the known one, so no enemies are found and the engine glow and guns are missing");
    logged[call] = 1;
    return found[call];
}

/* ---- the entities near a point --------------------------------------------------------------------------------- */
#define ENTITIES_MAX 0x100000u
#define FOUND_MAX 2048u
#define HEALTH_RECORD 0x1B8u /* bytes; its health and its life: 0 alive, 1 downed, 2 and more dead */
#define HEALTH_NOW 0x14u
#define HEALTH_LIFE 0x19Cu
#define FACTION_MAP 0x12050u

/* In sides.h, but HellForge does not take them for enemies by their type alone (parts of turrets and the like). */
static const uint64_t kNotByType[] = {
    0x52018DEB9AB6827Eull, 0x91EBD77931110AFCull, 0xB4ED319B39F5457Bull, 0xFC8DEC78BE8AB47Dull, 0x089833D2880D9E06ull, 0x96110F9D6B010E02ull, 0xFD5247653C897803ull,
    0x262351741C53FF0Cull, 0x2A12104F2853AE16ull, 0xAE57FCDB49F74E98ull, 0x611BA777783B08A2ull, 0xE44EC9F9B3FE1D2Aull, 0xB056F8FC74ABA02Dull, 0x9076EEED17FCEE35ull,
    0x9926876B2375A1BBull, 0x09DFB04B2E578BC3ull, 0xD1E990BAF22D5A52ull, 0x32CDEADA234FB8DFull, 0x1B5B9AC4F96B36E5ull, 0xA4552F97033392F4ull};

static int EnemyByType(uint64_t resource)
{
    for (size_t i = 0; i < sizeof kNotByType / sizeof kNotByType[0]; i++) if (kNotByType[i] == resource) return 0;
    for (size_t i = 0; i < sizeof kSides / sizeof kSides[0]; i++) if (kSides[i].resource == resource) return 1;
    return 0;
}

/* One of the game's maps from an entity to an index: open addressing, 8 bytes each: the key, then the index. */
typedef struct Map { uint64_t buckets; uint32_t capacity, empty, multiplier, pad; } Map;
_Static_assert(sizeof(Map) == 24, "a map's head");
static int MapFind(const HfApi* hf, const Map* m, uint32_t key, uint32_t* index)
{
    if (m->buckets == 0 || m->capacity == 0 || m->capacity > ENTITIES_MAX) return 0;
    for (uint32_t i = 0; i < m->capacity && i < 4096; i++)
    {
        uint32_t pair[2];
        if (hf->read((uintptr_t)(m->buckets + (uint64_t)((key * m->multiplier + i) % m->capacity) * 8), pair, sizeof pair) != 0 || pair[0] == m->empty) return 0;
        if (pair[0] != key) continue;
        *index = pair[1];
        return pair[1] != 0xFFFFFFFFu;
    }
    return 0;
}

/* 0: it has none. */
static uint32_t FactionMask(const HfApi* hf, const HfFactionManager* f, const Map* map, uint32_t entity)
{
    uint32_t index, mask = 0;
    if (f == NULL || !MapFind(hf, map, entity, &index) || hf->read((uintptr_t)f->masks + (size_t)index * 4, &mask, 4) != 0) return 0;
    return mask;
}

/* The engine takes an entity's number back with its last 8 bits counted up, so an old one shows. */
static int Alive(const HfApi* hf, const HfEngineEntityIndex* all, uint32_t entity)
{
    const uint32_t index = entity & 0x3FFFFFu;
    uint8_t generation;
    return all != NULL && index < all->size && hf->read((uintptr_t)all->generations + index, &generation, 1) == 0 && generation == (entity >> 22 & 0xFF);
}

static int Nearer(const void* a, const void* b)
{
    const float x = ((const HfFoundEntity*)a)->distance, y = ((const HfFoundEntity*)b)->distance;
    return x < y ? -1 : x > y;
}

uint32_t FindEntities(HfMod* mod, const HfEntityQuery* q, HfFoundEntity* out, uint32_t most)
{
    static HfFoundEntity all[FOUND_MAX];
    const HfApi* hf = HF_API(mod);
    if (hf->game_state(mod) != HF_STATE_MISSION) return 0;
    const HfHealthManager* health = hf_global_HealthManager(mod);
    const HfFactionManager* factions = hf_global_FactionManager(mod);
    const HfEngineEntityIndex* entities = hf_global_EngineEntityIndex(mod);
    HfFn_UnitAlive unit_alive = UnitAliveCall(mod);
    HfFn_UnitWorldPose unit_pose = UnitWorldPoseCall(mod);
    if (health == NULL || health->descriptors == NULL || health->records == NULL || health->count > ENTITIES_MAX || unit_alive == NULL || unit_pose == NULL) return 0;
    Map map = {0};
    if (factions == NULL || factions->masks == NULL || hf->read((uintptr_t)factions + FACTION_MAP, &map, 20) != 0) factions = NULL;
    uint32_t n = 0;
    for (uint32_t i = 0; i < health->count && n < FOUND_MAX; i++)
    {
        struct { uint64_t resource; uint32_t entity, unit; } d;
        uintptr_t descriptor;
        const uintptr_t record = (uintptr_t)health->records + (size_t)i * HEALTH_RECORD;
        uint32_t life;
        HfFoundEntity f = {0};
        if (hf->read(record + HEALTH_LIFE, &life, 4) != 0 || life >= 2) continue;
        if (hf->read((uintptr_t)health->descriptors + (size_t)i * 8, &descriptor, 8) != 0 || descriptor == 0 || hf->read(descriptor, &d, sizeof d) != 0) continue;
        if (d.entity == 0 || d.unit == 0 || (q->resource != 0 && q->resource != d.resource)) continue;
        const uint32_t mask = FactionMask(hf, factions, &map, d.entity);
        const uint32_t side = mask != 0 ? (mask & 1 ? HF_FIND_FRIENDLY : HF_FIND_HOSTILE) : EnemyByType(d.resource) ? HF_FIND_HOSTILE : HF_FIND_NEUTRAL;
        if (!(q->sides & side) || !Alive(hf, entities, d.entity) || !(unit_alive(d.unit) & 0xFF)) continue;
        const float* pose = unit_pose(d.unit, 0);
        if (pose == NULL) continue;
        memcpy(f.position, pose + 12, sizeof f.position);
        const float x = f.position[0] - q->centre[0], y = f.position[1] - q->centre[1], z = f.position[2] - q->centre[2];
        f.distance = sqrtf(x * x + y * y + z * z);
        if (!(f.distance <= q->radius)) continue; /* nor one that is no number */
        f.entity = d.entity;
        f.unit = d.unit;
        f.resource = d.resource;
        if (hf->read(record + HEALTH_NOW, &f.health, 4) != 0) f.health = 0;
        all[n++] = f;
    }
    qsort(all, n, sizeof all[0], Nearer);
    if (n > most) n = most;
    if (n != 0) memcpy(out, all, n * sizeof all[0]);
    return n;
}

/* ---- particles ------------------------------------------------------------------------------------------------- */
#define PARTICLES_TYPE 0xA8193123526FAD64ull
#define PARTICLES_CREATE 0x278u /* in the engine's list of world calls */

uint32_t PlayParticles(HfMod* mod, uint64_t particles, const float at[3])
{
    static const uint8_t known[] = {0x48, 0x8b, 0x89, 0x88, 0x08, 0x23, 0x00, 0x48, 0x8b, 0x01, 0x48, 0xff, 0x60, 0x08};
    const HfApi* hf = HF_API(mod);
    const uint8_t* api = (const uint8_t*)hf_global_EngineApi(mod);
    HfFn_MainWorld main_world = hf_fn_MainWorld(mod);
    HfFn_CanGetResource can = hf_fn_CanGetResource(mod);
    void* world = main_world != NULL ? main_world() : NULL;
    uintptr_t table = 0, create = 0;
    uint8_t code[sizeof known];
    if (api == NULL || world == NULL || can == NULL || hf->read((uintptr_t)api + 8, &table, 8) != 0 || hf->read(table + PARTICLES_CREATE, &create, 8) != 0
        || hf->read(create, code, sizeof code) != 0 || memcmp(code, known, sizeof known) != 0 || !(can(PARTICLES_TYPE, particles) & 0xFF)) return 0;
    const float pose[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1};
    return ((uint32_t (*)(void*, uint64_t, const float*))create)(world, particles, pose);
}

/* ---- the game's text ------------------------------------------------------------------------------------------- */
#define GUI_API 0x3326308u /* in game.dll: the engine's calls, whose +0x10 names the list with the text lookup */
#define GUI_API_TEXT 0x3E8u
#define TEXTS_MAX 8

typedef const char* (*TextLookup)(uint32_t id, void* a, void* b, void* c);
static TextLookup g_lookup; /* the one before this mod's */
static struct { uint32_t id; const char* volatile text; } g_texts[TEXTS_MAX];
static volatile int g_text_count;

static const char* OnText(uint32_t id, void* a, void* b, void* c)
{
    for (int i = 0; i < g_text_count; i++) if (g_texts[i].id == id) return g_texts[i].text;
    return g_lookup(id, a, b, c);
}

/* HellForge points the engine's lookup at its own once, for the texts mods add, and only while the game's is still there. So this
 * waits until HellForge's is in, and goes in front of it. */
int TextsReady(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    size_t size = 0;
    uintptr_t at = hf->module_base("game.dll", &size), now = 0;
    if (g_lookup != NULL) return 1;
    if (at == 0 || hf->read(at + GUI_API, &at, 8) != 0 || at == 0 || hf->read(at + 0x10, &at, 8) != 0 || at == 0) return 0;
    if (hf->read(at + GUI_API_TEXT, &now, 8) != 0 || now == 0) return 0;
    const uintptr_t exe = hf->module_base("helldivers2.exe", &size);
    if (exe == 0 || (now >= exe && now < exe + size)) return 0;
    const TextLookup mine = OnText;
    g_lookup = (TextLookup)now;
    if (hf->write(at + GUI_API_TEXT, &mine, sizeof mine) == 0) return 1;
    g_lookup = NULL;
    return 0;
}

int SetText(HfMod* mod, uint32_t id, const char* text)
{
    int i = 0;
    if (!TextsReady(mod)) return 1;
    while (i < g_text_count && g_texts[i].id != id) i++;
    if (i == TEXTS_MAX) return 1;
    g_texts[i].text = text;
    if (i < g_text_count) return 0;
    g_texts[i].id = id;
#ifdef _MSC_VER
    _ReadWriteBarrier();
#else
    __atomic_thread_fence(__ATOMIC_RELEASE); /* whole before the game can look it up */
#endif
    g_text_count = i + 1;
    return 0;
}
