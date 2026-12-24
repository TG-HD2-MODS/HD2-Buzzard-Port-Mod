/* The aircraft with its two guns, its engines' glow and its fly-by sound, the bombs falling from it, and the mini-nuke lying in
 * the ground. They are bare units: they are drawn and moved, and
 * nothing else in the game knows of them. The bay doors open and close by the aircraft's own animation (animations/bomber.json),
 * which starts as it appears. Every machine flies its own from the same call, so nothing about them is sent. */
#include "port.h"

#define UNIT_TYPE 0xE0A48D0BE9A7453Full
#define PARTICLES_TYPE 0xA8193123526FAD64ull
#define BOMB_SIZE 1.5f     /* the bomb model is 3.1 m long; in the live game's recording a bomb looks 4 to 5 m */
#define MISSILE_SIZE 8.0f  /* the missile's model is 12 cm long, too small to see from the ground */
#define BURIED 4.0f       /* metres under the target the falling mini-nuke's sounds come from */
#define FALLING_SECONDS 15.0f
#define BLAST_SECONDS 10.0f /* the napalm blast's clips are over by then */
#define MISSED 0.6f       /* seconds a bomb flies on when the blast that should end it is not seen */

typedef struct Bomb { uint32_t unit; int over; } Bomb;
typedef struct Bomber
{
    int active, started, fell, landed; /* fell: its bombs' fall is heard; landed: the first is down */
    uint32_t unit;
    uint32_t guns[2];
    Bomb bombs[MAX_BOMBS];
    int sound;            /* 0: not played yet, 1: playing, 2: over */
    int dark;             /* its cases of missiles burst with the darker smoke */
    Call call;            /* its clock runs on */
} Bomber;
static Bomber g_bombers[8];
static uint32_t g_missile_calls;
/* A bomb's unit that is only there for a while: the mini-nuke in the ground, or buried out of sight where one is about to
 * land, for its sounds to come from. */
typedef struct Lying { int active; uint32_t falling, unit; float t; } Lying; /* falling: the sound event that plays from it, or 0 */
static Lying g_lying[96];

typedef uint64_t (*SoundPost)(void* world, uint32_t event, void* object, uint64_t flags);
typedef uint32_t (*SoundSource)(void* world, uint64_t unit, uint32_t node);
typedef void* (*SoundObject)(void* world, uint32_t source);

typedef struct Engine
{
    void* world;
    HfFn_CanGetResource can;
    HfFn_WorldSpawnUnit spawn;
    HfFn_UnitFromHandle unit;
    HfFn_UnitSetLocalPose pose;
    HfFn_UpdateUnit update;
    HfFn_WorldQueueUnitsDestroy destroy;
} Engine;

static int EngineCalls(HfMod* mod, Engine* e)
{
    HfFn_MainWorld world = hf_fn_MainWorld(mod);
    e->world = world != NULL ? world() : NULL;
    e->can = hf_fn_CanGetResource(mod);
    e->spawn = hf_fn_WorldSpawnUnit(mod);
    e->unit = hf_fn_UnitFromHandle(mod);
    e->pose = hf_fn_UnitSetLocalPose(mod);
    e->update = hf_fn_UpdateUnit(mod);
    e->destroy = hf_fn_WorldQueueUnitsDestroy(mod);
    return e->world != NULL && e->can != NULL && e->spawn != NULL && e->unit != NULL && e->pose != NULL && e->update != NULL && e->destroy != NULL;
}

/* Rows right, forward and up from the way it points (a unit vector). */
static void Facing(const float forward[3], float rows[9])
{
    float flat = sqrtf(forward[0] * forward[0] + forward[1] * forward[1]);
    float rx = flat > 1e-4f ? forward[1] / flat : 1.0f, ry = flat > 1e-4f ? -forward[0] / flat : 0.0f;
    const float up[3] = {ry * forward[2], -rx * forward[2], rx * forward[1] - ry * forward[0]};
    const float right[3] = {rx, ry, 0.0f};
    memcpy(rows, right, sizeof right);
    memcpy(rows + 3, forward, 3 * sizeof(float));
    memcpy(rows + 6, up, sizeof up);
}

/* A unit's handle, 0 when the engine made none. */
static uint32_t Spawn(const Engine* e, uint64_t name, const float rows[9], const float at[3], float size)
{
    float pose[16] = {0};
    uint64_t none = 0;
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) pose[r * 4 + c] = rows[r * 3 + c] * size;
    memcpy(pose + 12, at, 3 * sizeof(float));
    pose[15] = 1.0f;
    uint8_t* unit = e->spawn(e->world, &name, &none, pose, 0, 0, 1, 0);
    return unit != NULL ? *(uint32_t*)(unit + 8) : 0;
}

static void Move(const Engine* e, uint32_t unit, const float rows[9], const float at[3], float size)
{
    float pose[16] = {0};
    memcpy(pose, rows, 9 * sizeof(float));
    memcpy(pose + 9, at, 3 * sizeof(float));
    pose[12] = pose[13] = pose[14] = size;
    e->pose(unit, 0, pose);
    e->update(e->world, e->unit(unit));
}

/* Posts a sound event on a unit. The engine's playing id, 0: not played. */
static uint64_t Sound(HfMod* mod, const Engine* e, uint32_t unit, uint32_t event)
{
    HfWwiseApi* api = hf_global_WwiseApi(mod);
    HfGame* game = hf_global_Game(mod);
    if (api == NULL || api->post == NULL || api->unit_source == NULL || api->source_object == NULL || game == NULL || game->wwise_world == NULL) return 0;
    uint32_t source = ((SoundSource)api->unit_source)(game->wwise_world, (uint64_t)(uintptr_t)e->unit(unit), 0);
    if (source == 0xFFFFFFFFu) return 0;
    void* object = ((SoundObject)api->source_object)(game->wwise_world, source);
    if ((intptr_t)object == -1) return 0;
    return ((SoundPost)api->post)(game->wwise_world, event, object, 0);
}

/* The four engines' glow: a particle effect hung on the aircraft at each nozzle, which the engine takes away with it. HellForge's
 * play_effect hangs effects on game entities only and this is a bare unit, so the engine's own two calls are used, as HellForge
 * uses them (world_calls.c), once their code is seen to be the known one. */
typedef uint32_t (*ParticlesCreate)(void* world, uint64_t particles, const float pose[16]);
typedef void (*ParticlesLink)(void* world, uint32_t id, uint32_t unit, int32_t node, const float pose[16], uint32_t orphaned, uint8_t flag);

static void Glow(HfMod* mod, const Engine* e, uint32_t unit, const float at[3])
{
    static const uint8_t create_code[] = {0x48, 0x8b, 0x89, 0x88, 0x08, 0x23, 0x00, 0x48, 0x8b, 0x01, 0x48, 0xff, 0x60, 0x08};
    static const uint8_t link_code[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x40};
    static const uint32_t nozzles[4] = {JOINT_ENGINE_LEFT, JOINT_ENGINE_RIGHT, JOINT_ENGINE_LEFT_OUTER, JOINT_ENGINE_RIGHT_OUTER};
    static const float none[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const HfApi* hf = HF_API(mod);
    const uint8_t* api = (const uint8_t*)hf_global_EngineApi(mod);
    uintptr_t table = 0, create = 0, link = 0;
    uint8_t code[2][sizeof link_code];
    HfFn_UnitHasNode has = hf_fn_UnitHasNode(mod);
    HfFn_UnitNode node = hf_fn_UnitNode(mod);
    const uint64_t glow = hf->resource_hash(ENGINE_GLOW);
    if (api == NULL || has == NULL || node == NULL || hf->read((uintptr_t)api + 8, &table, 8) != 0 || hf->read(table + 0x278, &create, 8) != 0 || hf->read(table + 0x338, &link, 8) != 0
        || hf->read(create, code[0], sizeof create_code) != 0 || hf->read(link, code[1], sizeof link_code) != 0
        || memcmp(code[0], create_code, sizeof create_code) != 0 || memcmp(code[1], link_code, sizeof link_code) != 0)
    {
        hf->log(mod, "aircraft: no engine glow, the engine's particle calls are not the known ones");
        return;
    }
    if (!(e->can(PARTICLES_TYPE, glow) & 0xFF)) { hf->log(mod, "aircraft: no engine glow, its particles are not loaded"); return; }
    uint32_t ids[4] = {0};
    for (int i = 0; i < 4; i++)
    {
        if (!(has(unit, nozzles[i]) & 0xFF)) continue;
        const float start[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1};
        ids[i] = ((ParticlesCreate)create)(e->world, glow, start);
        ((ParticlesLink)link)(e->world, ids[i], unit, (int32_t)node(unit, nozzles[i]), none, 0, 0);
    }
    hf->log(mod, "aircraft: engine glow %u %u %u %u", ids[0], ids[1], ids[2], ids[3]);
}

/* The guns sit on their mounts, wherever the aircraft is. */
static void MoveGuns(HfMod* mod, const Engine* e, Bomber* b)
{
    static const uint32_t mounts[2] = {JOINT_GUN_LEFT, JOINT_GUN_RIGHT};
    static const char* const names[2] = {GUN_LEFT_UNIT, GUN_RIGHT_UNIT};
    HfFn_UnitHasNode has = hf_fn_UnitHasNode(mod);
    HfFn_UnitNode node = hf_fn_UnitNode(mod);
    HfFn_UnitWorldPose world = hf_fn_UnitWorldPose(mod);
    if (has == NULL || node == NULL || world == NULL) return;
    for (int i = 0; i < 2; i++)
    {
        if (!(has(b->unit, mounts[i]) & 0xFF)) continue;
        const float* w = world(b->unit, (int32_t)node(b->unit, mounts[i]));
        uint64_t name = HF_API(mod)->resource_hash(names[i]);
        float rows[9], at[3];
        if (w == NULL) continue;
        for (int r = 0; r < 3; r++)
        {
            float l = sqrtf(w[r * 4] * w[r * 4] + w[r * 4 + 1] * w[r * 4 + 1] + w[r * 4 + 2] * w[r * 4 + 2]);
            if (l < 1e-6f) return;
            for (int c = 0; c < 3; c++) rows[r * 3 + c] = w[r * 4 + c] / l;
        }
        memcpy(at, w + 12, sizeof at);
        if (b->guns[i] == 0 && (e->can(UNIT_TYPE, name) & 0xFF)) b->guns[i] = Spawn(e, name, rows, at, 1.0f);
        else if (b->guns[i] != 0 && e->unit(b->guns[i]) != NULL) Move(e, b->guns[i], rows, at, 1.0f);
    }
}

static void TakeBomb(const Engine* e, Bomb* bomb)
{
    if (bomb->unit != 0 && e->unit(bomb->unit) != NULL) e->destroy(e->world, &bomb->unit, 1);
    *bomb = (Bomb){.over = 1};
}

static void Remove(HfMod* mod, const Engine* e, Bomber* b)
{
    uint32_t units[3] = {b->unit, b->guns[0], b->guns[1]};
    if (b->sound == 1 && e->unit(b->unit) != NULL) Sound(mod, e, b->unit, g_strikes[b->call.strike].flyby_stop);
    b->sound = 2;
    for (int i = 0; i < 3; i++) if (units[i] != 0 && e->unit(units[i]) != NULL) e->destroy(e->world, &units[i], 1);
    for (int i = 0; i < MAX_BOMBS; i++) if (b->bombs[i].unit != 0) TakeBomb(e, &b->bombs[i]);
}

static Lying* LieDown(HfMod* mod, const Engine* e, const float at[3], const float dir[3], float seconds)
{
    float rows[9];
    if (!(e->can(UNIT_TYPE, BOMB_UNIT) & 0xFF))
    {
        HF_API(mod)->log(mod, "the bomb model is not loaded, so a bomb is neither seen nor heard");
        return NULL;
    }
    Facing(dir, rows);
    for (size_t i = 0; i < sizeof g_lying / sizeof g_lying[0]; i++)
    {
        Lying* l = &g_lying[i];
        if (l->active) continue;
        *l = (Lying){.unit = Spawn(e, BOMB_UNIT, rows, at, BOMB_SIZE), .t = seconds};
        l->active = l->unit != 0;
        return l->active ? l : NULL;
    }
    return NULL;
}

/* Bombs are heard falling from under their target. The mini-nuke's landing sound cuts its fall's short, the first napalm blast's the napalm's,
 * and the others have a stop of their own. */
static void HearFalling(HfMod* mod, const Call* call)
{
    static const float down[3] = {0.0f, 0.0f, -1.0f};
    const float at[3] = {call->beacon[0], call->beacon[1], call->beacon[2] - BURIED};
    Engine e;
    Lying* l = EngineCalls(mod, &e) ? LieDown(mod, &e, at, down, FALLING_SECONDS) : NULL;
    if (l == NULL) return;
    l->falling = g_strikes[call->strike].incoming;
    HF_API(mod)->log(mod, "%s: falling sound %llu (0: not played)", g_strikes[call->strike].title, (unsigned long long)Sound(mod, &e, l->unit, l->falling));
}

void BomberStart(HfMod* mod, const Call* call)
{
    for (size_t i = 0; i < sizeof g_bombers / sizeof g_bombers[0]; i++)
    {
        if (g_bombers[i].active) continue;
        g_bombers[i] = (Bomber){.active = 1, .call = *call};
        if (call->strike == STRIKE_MISSILES) g_bombers[i].dark = g_missile_calls++ % 2; /* by turns, so that both are seen */
        return;
    }
    HF_API(mod)->log(mod, "aircraft: eight are flying, so this strike goes without");
}

/* A sound is heard from a bomb's unit, which goes under the ground for that and is no longer the aircraft's. The engine's playing
 * id, 0: not heard. */
static uint64_t BuriedSound(HfMod* mod, const Engine* e, Bomb* bomb, const float at[3], uint32_t event)
{
    static const float down[3] = {0.0f, 0.0f, -1.0f};
    const float under[3] = {at[0], at[1], at[2] - BURIED};
    float rows[9];
    for (size_t i = 0; i < sizeof g_lying / sizeof g_lying[0]; i++)
    {
        if (g_lying[i].active || e->unit(bomb->unit) == NULL) continue;
        Facing(down, rows);
        Move(e, bomb->unit, rows, under, BOMB_SIZE);
        g_lying[i] = (Lying){.active = 1, .unit = bomb->unit, .t = BLAST_SECONDS};
        bomb->unit = 0;
        return Sound(mod, e, g_lying[i].unit, event);
    }
    return 0;
}

/* A case of pursuit missiles bursts: it is gone, with a flash and smoke, and is heard from the ground under it. */
static void Open(HfMod* mod, const Engine* e, Bomb* bomb, const float at[3], float ground, int dark, int first)
{
    const HfApi* hf = HF_API(mod);
    const float under[3] = {at[0], at[1], ground};
    HfEffect smoke = {.size = sizeof smoke, .particles = dark ? CASE_BURST_DARK : CASE_BURST, .position = {at[0], at[1], at[2]}};
    uint32_t shown = 0;
    uint64_t heard = bomb->unit != 0 ? BuriedSound(mod, e, bomb, under, SOUND_MISSILES_OPEN) : 0;
    if (hf->size >= offsetof(HfApi, play_effect) + sizeof hf->play_effect && hf->play_effect != NULL) shown = hf->play_effect(mod, &smoke);
    if (first) hf->log(mod, "missiles: the first case opens, sound %llu, %s burst %u (0: none)", (unsigned long long)heard, dark ? "dark" : "live", shown);
    TakeBomb(e, bomb);
}

/* The bombs on their way down, each drawn on its line until its blast is seen. */
static void MoveBombs(HfMod* mod, const Engine* e, Bomber* b)
{
    const Strike* s = &g_strikes[b->call.strike];
    float now = b->call.clock;
    if (now < s->release || !(e->can(UNIT_TYPE, BOMB_UNIT) & 0xFF)) return;
    for (int i = 0; i < s->bombs; i++)
    {
        Bomb* bomb = &b->bombs[i];
        Fall f;
        if (bomb->over) continue;
        BombFall(&b->call, i, &f);
        if (now < f.release) continue;
        if (s->split != 0 && now >= f.land) { Open(mod, e, bomb, f.to, b->call.beacon[2], b->dark, i == 0); continue; }
        if (now > f.land + MISSED) { TakeBomb(e, bomb); continue; }
        float part = (now - f.release) / (f.land - f.release), line[3], at[3], length = 0.0f, rows[9];
        for (int k = 0; k < 3; k++) { line[k] = f.to[k] - f.from[k]; at[k] = f.from[k] + line[k] * part; length += line[k] * line[k]; }
        for (int k = 0; k < 3; k++) line[k] /= sqrtf(length);
        Facing(line, rows);
        if (bomb->unit == 0)
        {
            bomb->unit = Spawn(e, BOMB_UNIT, rows, at, BOMB_SIZE);
            bomb->over = bomb->unit == 0;
            if (i == 0) HF_API(mod)->log(mod, "%s: bomb unit %u (0: none) leaves the aircraft at clock %.2f", s->title, bomb->unit, (double)now);
        }
        else if (e->unit(bomb->unit) != NULL) Move(e, bomb->unit, rows, at, BOMB_SIZE);
        else *bomb = (Bomb){.over = 1};
    }
}

/* The unit a strike's falling sound comes from, which stays only `seconds` more. NULL: none. */
static Lying* StopFalling(const Engine* e, uint32_t event, float seconds)
{
    for (size_t i = 0; i < sizeof g_lying / sizeof g_lying[0]; i++)
    {
        Lying* l = &g_lying[i];
        if (!l->active || l->falling != event || e->unit(l->unit) == NULL) continue;
        l->falling = 0;
        l->t = seconds;
        return l;
    }
    return NULL;
}

/* A blast of a strike's bombs: the drawn bomb nearest to it, of those about to land, is gone. */
void BombLanded(HfMod* mod, uint32_t strike, const float at[3])
{
    Engine e;
    Bomber* from = NULL;
    int which = 0;
    float nearest = 12.0f;
    for (size_t i = 0; i < sizeof g_bombers / sizeof g_bombers[0]; i++)
    {
        Bomber* b = &g_bombers[i];
        if (!b->active || b->call.strike != strike || g_strikes[strike].split != 0) continue; /* a case is gone as it opens */
        for (int n = 0; n < g_strikes[strike].bombs; n++)
        {
            Fall f;
            if (b->bombs[n].unit == 0) continue;
            BombFall(&b->call, n, &f);
            float apart = hypotf(f.to[0] - at[0], f.to[1] - at[1]) + 10.0f * fabsf(b->call.clock - f.land);
            if (apart < nearest) { nearest = apart; from = b; which = n; }
        }
    }
    if (g_strikes[strike].incoming_stop != 0 && EngineCalls(mod, &e)) /* the first to land ends the sound of their coming in */
    {
        Lying* l = StopFalling(&e, g_strikes[strike].incoming, 1.0f);
        if (l != NULL) Sound(mod, &e, l->unit, g_strikes[strike].incoming_stop);
    }
    if (from == NULL || !EngineCalls(mod, &e)) return;
    if (strike == STRIKE_NAPALM)
    {
        uint64_t heard = BuriedSound(mod, &e, &from->bombs[which], at, SOUND_NAPALM_BLAST);
        if (!from->landed) HF_API(mod)->log(mod, "napalm: blast sound %llu (0: not played)", (unsigned long long)heard);
        if (heard != 0 && !from->landed) StopFalling(&e, SOUND_NAPALM_INCOMING, 1.0f);
    }
    TakeBomb(&e, &from->bombs[which]);
    from->landed = 1;
}

void BomberTick(HfMod* mod, float dt)
{
    const HfApi* hf = HF_API(mod);
    Engine e;
    int ready = -1; /* the engine's calls are only looked up when something is flying */
    for (size_t i = 0; i < sizeof g_bombers / sizeof g_bombers[0]; i++)
    {
        Bomber* b = &g_bombers[i];
        if (!b->active) continue;
        const Strike* s = &g_strikes[b->call.strike];
        if (ready < 0) ready = EngineCalls(mod, &e);
        b->call.clock += dt;
        float now = b->call.clock, d = s->speed * (now - s->over); /* metres past the beacon */
        if (!ready || d > GONE_AFTER)
        {
            if (ready) Remove(mod, &e, b);
            if (!b->started) hf->log(mod, "aircraft: never seen (%s)", ready ? "its model was not loaded" : "an engine call is missing");
            b->active = 0;
            continue;
        }
        if (!b->fell && s->incoming != 0 && now >= s->incoming_at)
        {
            b->fell = 1;
            HearFalling(mod, &b->call);
        }
        Flight f;
        float rows[9];
        FlightAt(&b->call, now, &f);
        Facing(f.forward, rows);
        MoveBombs(mod, &e, b);
        if (!b->started)
        {
            uint64_t name = hf->resource_hash(AIRCRAFT_UNIT);
            if (!(e.can(UNIT_TYPE, name) & 0xFF)) continue; /* still loading: it joins the line late */
            b->started = 1;
            b->unit = Spawn(&e, name, rows, f.at, 1.0f);
            hf->log(mod, "aircraft: unit %u (0: none) at clock %.2f, %.0f m before the beacon, %.0f m up, %.0f m/s", b->unit, (double)now, (double)-d,
                    (double)(f.at[2] - b->call.beacon[2]), (double)s->speed);
        }
        else if (b->unit != 0 && e.unit(b->unit) != NULL)
        {
            Move(&e, b->unit, rows, f.at, 1.0f);
            MoveGuns(mod, &e, b);
            if (b->sound == 0) /* its first move is done, so it stands where it is drawn */
            {
                Glow(mod, &e, b->unit, f.at);
                uint64_t id = Sound(mod, &e, b->unit, s->flyby);
                b->sound = id != 0 ? 1 : 2;
                hf->log(mod, "aircraft: fly-by sound %llu (0: not played), guns %u and %u", (unsigned long long)id, b->guns[0], b->guns[1]);
            }
        }
    }
    for (size_t i = 0; i < sizeof g_lying / sizeof g_lying[0]; i++)
    {
        Lying* l = &g_lying[i];
        if (!l->active || (l->t -= dt) > 0.0f) continue;
        if (ready < 0) ready = EngineCalls(mod, &e);
        if (ready && e.unit(l->unit) != NULL) e.destroy(e.world, &l->unit, 1);
        l->active = 0;
    }
}

/* A bomb with a fuse stuck in the ground where it hit, nose first, until it goes off. */
void BombLies(HfMod* mod, uint32_t strike, const float at[3], const float dir[3], float seconds)
{
    Engine e;
    if (!EngineCalls(mod, &e)) return;
    LieDown(mod, &e, at, dir, seconds);
    if (strike != STRIKE_NUKE) return;
    Lying* l = StopFalling(&e, SOUND_NUKE_FALLING, 2.5f); /* the landing sound's length */
    if (l != NULL) HF_API(mod)->log(mod, "mini-nuke: landing sound %llu (0: not played)", (unsigned long long)Sound(mod, &e, l->unit, SOUND_NUKE_LANDED));
}

/* A pursuit missile as it is seen: the unit it is drawn as, moved to where it is. */
uint32_t MissileSeen(HfMod* mod, uint32_t unit, const float at[3], const float dir[3])
{
    Engine e;
    float rows[9];
    if (!EngineCalls(mod, &e) || !(e.can(UNIT_TYPE, MISSILE_UNIT) & 0xFF)) return unit;
    Facing(dir, rows);
    if (unit == 0) return Spawn(&e, MISSILE_UNIT, rows, at, MISSILE_SIZE);
    if (e.unit(unit) != NULL) Move(&e, unit, rows, at, MISSILE_SIZE);
    return unit;
}

void MissileGone(HfMod* mod, uint32_t unit)
{
    Engine e;
    if (unit != 0 && EngineCalls(mod, &e) && e.unit(unit) != NULL) e.destroy(e.world, &unit, 1);
}

/* The mission is over. Units its world has already taken away no longer answer to their handles. */
void BomberClear(HfMod* mod)
{
    Engine e;
    if (EngineCalls(mod, &e))
    {
        for (size_t i = 0; i < sizeof g_bombers / sizeof g_bombers[0]; i++) if (g_bombers[i].active) Remove(mod, &e, &g_bombers[i]);
        for (size_t i = 0; i < sizeof g_lying / sizeof g_lying[0]; i++)
            if (g_lying[i].active && e.unit(g_lying[i].unit) != NULL) e.destroy(e.world, &g_lying[i].unit, 1);
    }
    memset(g_bombers, 0, sizeof g_bombers);
    memset(g_lying, 0, sizeof g_lying);
}
