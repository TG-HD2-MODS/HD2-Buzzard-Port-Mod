/* The pursuit missiles' steering. Each is one of the game's own projectiles, turned a little every tick by writing its velocity
 * in the game's projectile pool (Buzzard Bomber's method, for game build 25480438 only), with the missile's model drawn on it.
 * A missile first flies as it was launched, then turns to the enemy that the fewest others are after. When there is none it pulls
 * up, winds its way forward, and dives on its own place on the ground. Enemies are looked for near the beacon and along the line the cases burst in. */
#include "port.h"
#include "targets.h"

#define TURN 3.142f          /* radians a second: 180 degrees. Much more looks like snapping */
#define CONE 0.0f            /* cosine of the half-angle ahead of a missile that it looks in */
#define VEER 0.25f           /* seconds it flies as launched */
#define AIM_HEIGHT 1.0f
#define NEAR_LINE 60.0f      /* metres around the beacon, and to either side of the line of bursts, that enemies are looked for in */
#define REACH 130.0f         /* one further than this is only gone for when those nearer have two missiles more after them */
#define LOB_FROM 40.0f       /* metres along the ground from which on it keeps height, to come down on its target from above, */
#define LOB_RISE 0.45f       /* this much for each further metre */
#define LOB_MOST 55.0f
#define GLIDE_RISE 1.3f      /* the same for one with no enemy, which keeps its height for longer */
#define GLIDE_FROM 25.0f
#define WIND 1.0f            /* how far to the side it winds, as a part of how far it goes forward */
#define WIND_EVERY 1.0f      /* seconds a turn of it takes */
#define WIND_UNTIL 30.0f     /* metres from its place that it goes straight at it */
#define LOOK_EVERY 0.15f
#define LIFE 10.0f
#define MAX_SHOTS 128        /* two strikes of MAX_BURSTS cases */
#define MAX_TARGETS 256

/* the projectile pool */
#define POOL_SLOTS 0x800u
#define POOL_RUNNING 0x28u
#define POOL_COUNTER 0x30u   /* shots fired so far; a shot's slot is the counter's low bits */
#define POOL_FLAGS 0x203Cu   /* u16 each: 2 in flight, 1 ended */
#define POOL_FLIGHT 0x3040u  /* 0x70 each: position, velocity (+0x0C), metres flown (+0x30) */
#define POOL_TYPE 0xE5040u

typedef struct Target { uint32_t entity; int tier; float at[3]; } Target;
typedef struct Shot { uint32_t slot, target, unit; float age, flown, ground[3]; int has_ground; } Shot;
typedef struct Launched { float ground[3]; } Launched;

static Target g_targets[MAX_TARGETS];
static uint32_t g_target_count;
static Shot g_shots[MAX_SHOTS];
static uint32_t g_shot_count;
static Launched g_launched[MAX_SHOTS]; /* fired, not yet seen in the pool; oldest first */
static uint32_t g_launched_count;
static float g_beacon[3], g_heading[2], g_line, g_look; /* g_line: metres from the first burst to the last */
static uintptr_t g_pool;
static uint32_t g_counter;
static int g_logged;

/* 0: not one to aim at, 1: a grunt, 2: a spawner, 3: anything bigger */
static int Tier(uint64_t resource)
{
    size_t low = 0, high = sizeof kTargets / sizeof kTargets[0];
    while (low < high)
    {
        size_t middle = (low + high) / 2;
        if (kTargets[middle].resource < resource) low = middle + 1;
        else high = middle;
    }
    return low < sizeof kTargets / sizeof kTargets[0] && kTargets[low].resource == resource ? kTargets[low].tier : 0;
}

static float Length(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

/* Bug holes and factories that are already closed: they still count as alive. */
static uint32_t Closed(HfMod* mod, uint32_t* out, uint32_t room)
{
    const HfApi* hf = HF_API(mod);
    HfDestructibles* all = hf_global_Destructibles(mod);
    uintptr_t records = (uintptr_t)hf_global_DestructionRecords(mod);
    uint32_t closed = 0;
    if (all == NULL || records == 0 || all->count > 1024) return 0;
    for (uint32_t i = 0; i < all->count && closed < room; i++)
    {
        uintptr_t descriptor = 0;
        int32_t index = -1;
        uint32_t entity = 0;
        uint8_t stage = 0;
        if (hf->read((uintptr_t)all + 0x4030 + (uintptr_t)i * 8, &descriptor, 8) != 0 || hf->read((uintptr_t)all + 0x6030 + (uintptr_t)i * 4, &index, 4) != 0
            || index < 0 || descriptor == 0 || hf->read(descriptor + 8, &entity, 4) != 0
            || hf->read(records + 0xC5F78 + (uintptr_t)index * 12 + 7, &stage, 1) != 0) continue;
        if (stage > 0) out[closed++] = entity;
    }
    return closed;
}

static void Look(HfMod* mod)
{
    static HfFoundEntity found[MAX_TARGETS];
    static uint32_t closed[256];
    const HfApi* hf = HF_API(mod);
    g_target_count = 0;
    if (hf->size < offsetof(HfApi, find_entities) + sizeof hf->find_entities || hf->find_entities == NULL) return;
    HfEntityQuery q = {.size = sizeof q, .sides = HF_FIND_HOSTILE | HF_FIND_NEUTRAL, .radius = 0.5f * g_line + NEAR_LINE,
                       .centre = {g_beacon[0] + 0.5f * g_line * g_heading[0], g_beacon[1] + 0.5f * g_line * g_heading[1], g_beacon[2]}};
    uint32_t n = hf->find_entities(mod, &q, found, MAX_TARGETS), closed_count = Closed(mod, closed, 256);
    for (uint32_t i = 0; i < n; i++)
    {
        int tier = Tier(found[i].resource), gone = 0;
        for (uint32_t k = 0; k < closed_count; k++) gone |= closed[k] == found[i].entity;
        if (tier == 0 || gone) continue;
        float x = found[i].position[0] - g_beacon[0], y = found[i].position[1] - g_beacon[1], along = x * g_heading[0] + y * g_heading[1];
        along = along < 0.0f ? 0.0f : along > g_line ? g_line : along;
        if (hypotf(x - along * g_heading[0], y - along * g_heading[1]) > NEAR_LINE) continue;
        Target* t = &g_targets[g_target_count++];
        *t = (Target){found[i].entity, tier, {found[i].position[0], found[i].position[1], found[i].position[2] + AIM_HEIGHT}};
    }
    if (g_logged) return;
    g_logged = 1;
    hf->log(mod, "missiles: %u entities around the line of bursts, %u of them to aim at", n, g_target_count);
}

static const Target* Find(uint32_t entity)
{
    for (uint32_t i = 0; i < g_target_count; i++) if (entity != 0 && g_targets[i].entity == entity) return &g_targets[i];
    return NULL;
}

/* The target ahead that the fewest other missiles are after; of those the biggest, then the nearest. One out of reach counts as if
 * two more were after it. */
static const Target* Choose(const Shot* s, const float at[3], const float v[3])
{
    const Target* best = NULL;
    float best_score = 0.0f, speed = Length(v);
    for (uint32_t i = 0; i < g_target_count; i++)
    {
        const Target* t = &g_targets[i];
        const float to[3] = {t->at[0] - at[0], t->at[1] - at[1], t->at[2] - at[2]};
        float far = Length(to), others = 0.0f;
        if (far < 0.5f || to[0] * v[0] + to[1] * v[1] + to[2] * v[2] < CONE * far * speed) continue;
        for (uint32_t k = 0; k < g_shot_count; k++) others += &g_shots[k] != s && g_shots[k].target == t->entity;
        float score = (others + (far > REACH ? 2.0f : 0.0f)) * 10000.0f - (float)t->tier * 1000.0f + (far < 900.0f ? far : 900.0f);
        if (best == NULL || score < best_score) { best = t; best_score = score; }
    }
    return best;
}

/* Turns a velocity towards a direction by `angle` at most; its speed stays. */
static void Turn(float v[3], const float to[3], float angle)
{
    float speed = Length(v), far = Length(to);
    if (speed < 1e-3f || far < 1e-3f) return;
    float c = (v[0] * to[0] + v[1] * to[1] + v[2] * to[2]) / (speed * far);
    float between = acosf(c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c), s = sinf(between);
    if (between < 0.001f) return;
    float part = angle >= between ? 1.0f : angle / between;
    float a = s > 1e-4f ? sinf((1.0f - part) * between) / s : 1.0f - part, b = s > 1e-4f ? sinf(part * between) / s : part;
    for (int k = 0; k < 3; k++) v[k] = a * v[k] + b * to[k] / far * speed;
}

/* A strike of missiles is on its way: where they look for enemies. */
void MissilesStart(const Call* call)
{
    const Strike* s = &g_strikes[call->strike];
    memcpy(g_beacon, call->beacon, sizeof g_beacon);
    g_heading[0] = call->hx;
    g_heading[1] = call->hy;
    g_line = s->near + s->row * (float)(call->bombs - 1);
}

/* A missile was fired: where it goes when it finds nobody. */
void MissileLaunched(const float ground[3])
{
    if (g_launched_count == MAX_SHOTS) return;
    memcpy(g_launched[g_launched_count++].ground, ground, 3 * sizeof(float));
}

void MissilesClear(HfMod* mod)
{
    for (uint32_t i = 0; i < g_shot_count; i++) MissileGone(mod, g_shots[i].unit);
    g_shot_count = g_launched_count = g_target_count = 0;
    g_pool = 0;
    g_logged = 0;
}

/* The shots fired since the last look, those that are missiles. */
static void TakeNew(HfMod* mod, uint32_t type)
{
    const HfApi* hf = HF_API(mod);
    uint32_t counter = 0;
    if (hf->read(g_pool + POOL_COUNTER, &counter, 4) != 0) return;
    uint32_t n = counter - g_counter;
    if (n > POOL_SLOTS) g_counter = counter - POOL_SLOTS;
    for (; g_counter != counter && g_shot_count < MAX_SHOTS; g_counter++)
    {
        uint32_t slot = g_counter & (POOL_SLOTS - 1), t = 0;
        if (hf->read(g_pool + POOL_TYPE + slot * 4, &t, 4) != 0 || t != type) continue;
        Shot* s = &g_shots[g_shot_count++];
        *s = (Shot){.slot = slot};
        if (g_launched_count == 0) continue; /* the host's, on another player's machine */
        s->has_ground = 1;
        memcpy(s->ground, g_launched[0].ground, sizeof s->ground);
        memmove(g_launched, g_launched + 1, --g_launched_count * sizeof g_launched[0]);
    }
    g_counter = counter;
}

/* The flourish of a missile with no enemy: the way it is to go turns round and round the way to its place, half of them each way,
 * and less and less as it gets there. */
static void Wind(const Shot* s, float to[3])
{
    float far = Length(to), flat = hypotf(to[0], to[1]);
    float part = (far - WIND_UNTIL) / WIND_UNTIL, turn = (s->age - VEER) * 6.2831853f / WIND_EVERY;
    if (part <= 0.0f || flat < 1.0f) return;
    float wide = WIND * far * (part < 1.0f ? part : 1.0f), side = wide * sinf(turn) * (s->slot % 2 == 0 ? 1.0f : -1.0f), up = wide * cosf(turn);
    const float right[3] = {to[1] / flat, -to[0] / flat, 0.0f}, over[3] = {-to[0] * to[2] / (flat * far), -to[1] * to[2] / (flat * far), flat / far};
    for (int k = 0; k < 3; k++) to[k] += side * right[k] + up * over[k];
}

/* 0: it has hit something. */
static int Steer(HfMod* mod, Shot* s, uint32_t type, float dt)
{
    const HfApi* hf = HF_API(mod);
    uintptr_t flight = g_pool + POOL_FLIGHT + (uintptr_t)s->slot * 0x70;
    float f[13], aim[3];
    uint32_t t = 0;
    uint16_t flags = 0;
    s->age += dt;
    if (s->age > LIFE || hf->read(g_pool + POOL_TYPE + s->slot * 4, &t, 4) != 0 || t != type || hf->read(g_pool + POOL_FLAGS + s->slot * 2, &flags, 2) != 0
        || (flags & 3) != 2 || hf->read(flight, f, sizeof f) != 0) return 0;
    for (int k = 0; k < 13; k++) if (!isfinite(f[k])) return 0;
    float speed = Length(f + 3);
    if (speed < 1.0f || speed > 2000.0f || f[12] < s->flown) return 0;
    s->flown = f[12];
    const float dir[3] = {f[3] / speed, f[4] / speed, f[5] / speed};
    s->unit = MissileSeen(mod, s->unit, f, dir);
    if (s->age < VEER) return 1;
    const Target* target = Find(s->target);
    if (target == NULL) target = Choose(s, f, f + 3);
    s->target = target != NULL ? target->entity : 0;
    if (target != NULL) memcpy(aim, target->at, sizeof aim);
    else if (s->has_ground) memcpy(aim, s->ground, sizeof aim);
    else return 1;
    float to[3] = {aim[0] - f[0], aim[1] - f[1], aim[2] - f[2]};
    if (target == NULL && to[2] > 0.0f) return 1; /* past its place on the ground */
    float lob = target != NULL ? (hypotf(to[0], to[1]) - LOB_FROM) * LOB_RISE : (hypotf(to[0], to[1]) - GLIDE_FROM) * GLIDE_RISE;
    to[2] += lob < 0.0f ? 0.0f : lob > LOB_MOST ? LOB_MOST : lob;
    if (target == NULL) Wind(s, to);
    Turn(f + 3, to, TURN * (dt > 0.0f && dt < 0.25f ? dt : 1.0f / 60.0f));
    memcpy((void*)(flight + 0x0C), f + 3, 3 * sizeof(float)); /* the bytes just read, so they can be written */
    return 1;
}

void MissilesTick(HfMod* mod, float dt)
{
    const HfApi* hf = HF_API(mod);
    uintptr_t pool = (uintptr_t)hf_global_ProjectileSystem(mod);
    uint32_t type = g_strikes[STRIKE_MISSILES].bomb;
    uint8_t running = 0;
    if (pool == 0 || type == 0 || hf->read(pool + POOL_RUNNING, &running, 1) != 0 || running != 1) { MissilesClear(mod); return; }
    if (pool != g_pool)
    {
        MissilesClear(mod);
        if (hf->read(pool + POOL_COUNTER, &g_counter, 4) == 0) g_pool = pool;
        return;
    }
    TakeNew(mod, type);
    if (g_shot_count == 0) { g_look = LOOK_EVERY; return; }
    g_look += dt;
    if (g_look >= LOOK_EVERY) { g_look = 0.0f; Look(mod); }
    for (uint32_t i = 0; i < g_shot_count;)
    {
        if (Steer(mod, &g_shots[i], type, dt)) { i++; continue; }
        MissileGone(mod, g_shots[i].unit);
        g_shots[i] = g_shots[--g_shot_count];
    }
    if (g_shot_count == 0) g_logged = 0;
}
