/* The aircraft with its two guns, its fly-by sound, and the mini-nuke lying in the ground. They are bare units: they are drawn and moved, and
 * nothing else in the game knows of them. The bay doors open and close by the aircraft's own animation (animations/bomber.json),
 * which starts as it appears. Every machine flies its own from the same call, so nothing about them is sent. */
#include "port.h"

#define UNIT_TYPE 0xE0A48D0BE9A7453Full
#define APPROACH 1000.0f  /* metres before its first release it appears at, too far off to be seen appearing */
#define GROW 0.4f         /* seconds it takes to grow there from a speck, and to shrink again as it leaves */
#define SPECK 0.002f      /* never 0: the engine may drop a unit with no size */
#define BURIED 4.0f       /* metres under the target the falling mini-nuke's sounds come from */
#define FALLING_SECONDS 12.0f
#define RUN_OUT 1.5f      /* seconds it flies on after its last bomb before it speeds away */

typedef struct Bomber
{
    int active, started;
    uint32_t unit;
    uint32_t guns[2];
    float t, speed, leave;
    int sound;            /* 0: not played yet, 1: playing, 2: over */
    Call call;
} Bomber;
static Bomber g_bombers[8];
/* A bomb's unit that is only there for a while: the mini-nuke in the ground, or buried out of sight where one is about to
 * land, for its sounds to come from. */
typedef struct Lying { int active, falling; uint32_t unit; float t; } Lying;
static Lying g_lying[16];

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

static float Ease(float x) { return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x); }

/* Metres past the beacon along the line, and the size it is drawn at. It comes in fast and slows to its line's speed just as
 * the first bomb is due, and leaves the same way backwards. */
static float Along(const Bomber* b, float* size)
{
    float lead = g_strikes[b->call.strike].lead, T = ARRIVE_SECONDS;
    float slow = 2.0f * (APPROACH - b->speed * T) / (T * T);
    if (b->t < T)
    {
        float left = T - b->t;
        *size = Ease(b->t / GROW);
        return -lead - (b->speed * left + 0.5f * slow * left * left);
    }
    float line = b->speed * ((b->t < b->leave ? b->t : b->leave) - T) - lead, out = b->t - b->leave;
    *size = 1.0f;
    if (out <= 0.0f) return line;
    if (out > T) out = T;
    *size = Ease((T - out) / GROW);
    return line + b->speed * out + 0.5f * slow * out * out;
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

/* The guns sit on their mounts, wherever the aircraft is. */
static void MoveGuns(HfMod* mod, const Engine* e, Bomber* b, float size)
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
        if (b->guns[i] == 0 && (e->can(UNIT_TYPE, name) & 0xFF)) b->guns[i] = Spawn(e, name, rows, at, size);
        else if (b->guns[i] != 0 && e->unit(b->guns[i]) != NULL) Move(e, b->guns[i], rows, at, size);
    }
}

static void Remove(HfMod* mod, const Engine* e, Bomber* b)
{
    uint32_t units[3] = {b->unit, b->guns[0], b->guns[1]};
    if (b->sound == 1 && e->unit(b->unit) != NULL) Sound(mod, e, b->unit, SOUND_FLYBY_STOP);
    b->sound = 2;
    for (int i = 0; i < 3; i++) if (units[i] != 0 && e->unit(units[i]) != NULL) e->destroy(e->world, &units[i], 1);
}

static Lying* LieDown(HfMod* mod, const Engine* e, const float at[3], const float dir[3], float seconds)
{
    float rows[9];
    if (!(e->can(UNIT_TYPE, BOMB_UNIT) & 0xFF))
    {
        HF_API(mod)->log(mod, "mini-nuke: its model is not loaded, so it is neither seen nor heard");
        return NULL;
    }
    Facing(dir, rows);
    for (size_t i = 0; i < sizeof g_lying / sizeof g_lying[0]; i++)
    {
        Lying* l = &g_lying[i];
        if (l->active) continue;
        *l = (Lying){.unit = Spawn(e, BOMB_UNIT, rows, at, 1.0f), .t = seconds};
        l->active = l->unit != 0;
        return l->active ? l : NULL;
    }
    return NULL;
}

/* The mini-nuke is heard falling from the moment the aircraft comes in, and its landing sound cuts that short. */
static void HearFalling(HfMod* mod, const Call* call)
{
    static const float down[3] = {0.0f, 0.0f, -1.0f};
    const float at[3] = {call->beacon[0], call->beacon[1], call->beacon[2] - BURIED};
    Engine e;
    Lying* l = EngineCalls(mod, &e) ? LieDown(mod, &e, at, down, FALLING_SECONDS) : NULL;
    if (l == NULL) return;
    l->falling = 1;
    HF_API(mod)->log(mod, "mini-nuke: falling sound %llu (0: not played)", (unsigned long long)Sound(mod, &e, l->unit, SOUND_NUKE_FALLING));
}

void BomberStart(HfMod* mod, const Call* call)
{
    const Strike* s = &g_strikes[call->strike];
    if (call->strike == STRIKE_NUKE) HearFalling(mod, call);
    for (size_t i = 0; i < sizeof g_bombers / sizeof g_bombers[0]; i++)
    {
        if (g_bombers[i].active) continue;
        g_bombers[i] = (Bomber){.active = 1, .speed = StrikeSpeed(s), .call = *call};
        g_bombers[i].leave = ARRIVE_SECONDS + (float)(s->bombs - 1) * s->interval + RUN_OUT;
        return;
    }
    HF_API(mod)->log(mod, "aircraft: eight are flying, so this strike goes without");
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
        if (ready < 0) ready = EngineCalls(mod, &e);
        b->t += dt;
        if (!ready || b->t > b->leave + ARRIVE_SECONDS)
        {
            if (ready) Remove(mod, &e, b);
            if (!b->started) hf->log(mod, "aircraft: never seen (%s)", ready ? "its model was not loaded" : "an engine call is missing");
            b->active = 0;
            continue;
        }
        float size, d = Along(b, &size), rows[9];
        const float forward[3] = {b->call.hx, b->call.hy, 0.0f};
        const float at[3] = {b->call.beacon[0] + d * forward[0], b->call.beacon[1] + d * forward[1], b->call.beacon[2] + DROP_HEIGHT + BAY_DROP};
        size = SPECK + (1.0f - SPECK) * size;
        Facing(forward, rows);
        if (!b->started)
        {
            uint64_t name = hf->resource_hash(AIRCRAFT_UNIT);
            if (!(e.can(UNIT_TYPE, name) & 0xFF)) continue; /* still loading: it joins the line late */
            b->started = 1;
            b->unit = Spawn(&e, name, rows, at, size);
            hf->log(mod, "aircraft: unit %u (0: none) after %.2f s, %.0f m/s over its line", b->unit, (double)b->t, (double)b->speed);
            if (b->unit == 0) b->active = 0;
        }
        else if (e.unit(b->unit) != NULL)
        {
            if (b->sound == 1 && size < 0.99f) /* far off and about to vanish */
            {
                Sound(mod, &e, b->unit, SOUND_FLYBY_STOP);
                b->sound = 2;
            }
            Move(&e, b->unit, rows, at, size);
            MoveGuns(mod, &e, b, size);
            if (b->sound == 0 && size > 0.99f) /* a sound source may not accept a unit that is still growing */
            {
                uint64_t id = Sound(mod, &e, b->unit, SOUND_FLYBY_START);
                b->sound = id != 0 ? 1 : 2;
                hf->log(mod, "aircraft: fly-by sound %llu (0: not played), guns %u and %u", (unsigned long long)id, b->guns[0], b->guns[1]);
            }
        }
        else b->active = 0; /* its world is gone */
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

/* The mini-nuke stuck in the ground where it hit, nose first, until it goes off. */
void BombLies(HfMod* mod, const float at[3], const float dir[3], float seconds)
{
    Engine e;
    if (!EngineCalls(mod, &e)) return;
    LieDown(mod, &e, at, dir, seconds);
    for (size_t i = 0; i < sizeof g_lying / sizeof g_lying[0]; i++)
    {
        Lying* l = &g_lying[i];
        if (!l->active || !l->falling || e.unit(l->unit) == NULL) continue;
        l->falling = 0;
        l->t = seconds + 1.0f; /* the landing sound's length */
        HF_API(mod)->log(mod, "mini-nuke: landing sound %llu (0: not played)", (unsigned long long)Sound(mod, &e, l->unit, SOUND_NUKE_LANDED));
        return;
    }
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
