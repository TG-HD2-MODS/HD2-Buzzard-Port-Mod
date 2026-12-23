/* The Mini-Nuke Strike and the Napalm Barrage. Each has rows of its own, copied from the closest vanilla ones for their
 * look and then given the live game's numbers. */
#include "port.h"

#if SHIP_UPGRADES
#define NUKE_USES 2u
#define NUKE_COOLDOWN 22.5f
#define NAPALM_USES 3u
#else
#define NUKE_USES 1u
#define NUKE_COOLDOWN 45.0f
#define NAPALM_USES 2u
#endif

/* Not published, so chosen here: how far apart the napalm bombs fall and how fast, how long the mini-nuke lies in the ground
 * and how far before its target a bomb leaves the aircraft. */
#define NAPALM_SPACING 6.0f
#define NAPALM_INTERVAL 0.09f
#define NAPALM_SCATTER 6.0f
#define NUKE_FUSE 2.0f
#define BOMB_LEAD 100.0f
#define NUKE_PASS_SPEED 65.0f

/* Vanilla rows the bombs copy, by projectile type. */
#define BOMB_EAGLE_NAPALM 141u
#define BOMB_EAGLE_500KG 239u

Strike g_strikes[STRIKE_COUNT] = {
    [STRIKE_NUKE] = {"Buzzard Mini-Nuke Strike", NUKE_USES, NUKE_COOLDOWN, 10.0f, 1, 0.0f, 0.0f, 0.0f, BOMB_LEAD, NUKE_FUSE + 1.0f, 0, 0, 0, 0},
    [STRIKE_NAPALM] = {"Buzzard Napalm Barrage", NAPALM_USES, 45.0f, 11.0f, 25, NAPALM_SPACING, NAPALM_INTERVAL, NAPALM_SCATTER,
                       BOMB_LEAD, 1.5f, 0, 0, 0, 0},
};

static const Round kRounds[STRIKE_COUNT] = {
    [STRIKE_NUKE] = {500.0f, 5.0f, 0.5f, 50.0f, 500.0f},
    [STRIKE_NAPALM] = {1000.0f, 1.0f, 0.5f, 25.0f, 500.0f},
};

/* The live game's damage. ap: a bomb's by the angle it hits at; an explosion's for its inner, outer and shockwave rings, with
 * the fourth value left as the copied row has it (-1). */
typedef struct DamageSpec
{
    const char* name;
    uint32_t base;
    int32_t damage;
    int ap[4];
    uint32_t demolition, stagger, push;
    struct { uint32_t type; float strength; } status[2];
    uint32_t id;
} DamageSpec;
enum { D_NUKE_HIT, D_NUKE_IMPACT, D_NUKE_BLAST, D_NAPALM_HIT, D_NAPALM_BLAST, D_COUNT };
static DamageSpec g_damage[D_COUNT] = {
    [D_NUKE_HIT] = {"tg/buzzard_port/mini_nuke_hit", HF_DAMAGE_EAGLE_500KG_BOMB, 2000, {7, 7, 7, 7}, 50, 20, 15, {{0, 0}}, 0},
    [D_NUKE_IMPACT] = {"tg/buzzard_port/mini_nuke_impact", HF_DAMAGE_EAGLE_500KG_BOMB_AND_1_OTHER, 100, {3, 2, 3, -1}, 40, 10, 40, {{0, 0}}, 0},
    [D_NUKE_BLAST] = {"tg/buzzard_port/mini_nuke_blast", HF_DAMAGE_B100_PORTABLE_HELLBOMB_AND_3_OTHERS, 10000, {10, 9, 10, -1}, 60, 50, 100, {{0, 0}}, 0},
    [D_NAPALM_HIT] = {"tg/buzzard_port/napalm_hit", HF_DAMAGE_EAGLE_AIRSTRIKE_AND_4_OTHERS, 1500, {7, 7, 7, 7}, 40, 20, 15, {{0, 0}}, 0},
    [D_NAPALM_BLAST] = {"tg/buzzard_port/napalm_blast", HF_DAMAGE_EAGLE_NAPALM_AIRSTRIKE_AND_2_OTHERS, 250, {3, 2, 3, -1}, 30, 50, 40,
                        {{HF_STATUS_FIRE, 100.0f}, {HF_STATUS_BURNING_HEAVY, 50.0f}}, 0},
};

typedef struct BlastSpec
{
    const char* name;
    uint32_t base;
    int damage;
    float inner, outer, shockwave;
    uint32_t fire; /* fire_template; 0 leaves the copied row's */
    uint32_t type;
} BlastSpec;
enum { B_NUKE_IMPACT, B_NUKE_BLAST, B_NAPALM, B_COUNT };
static BlastSpec g_blasts[B_COUNT] = {
    [B_NUKE_IMPACT] = {"tg/buzzard_port/mini_nuke_impact", HF_EXPLOSION_EAGLE_500KG_BOMB_PAYLOAD_IMPACT, D_NUKE_IMPACT, 1.0f, 3.0f, 6.0f, 0, 0},
    /* the live strike's package holds the Portable Hellbomb's effect, and its blast has the same numbers */
    [B_NUKE_BLAST] = {"tg/buzzard_port/mini_nuke_blast", HF_EXPLOSION_B100_PORTABLE_HELLBOMB_BEHAVIOR, D_NUKE_BLAST, 17.0f, 25.0f, 45.0f, 0, 0},
    [B_NAPALM] = {"tg/buzzard_port/napalm_blast", HF_EXPLOSION_EAGLE_NAPALM_AIRSTRIKE_PAYLOAD_IMPACT, D_NAPALM_BLAST, 1.6f, 8.0f, 10.0f, 4, 0},
};

float StrikeSpeed(const Strike* s) { return s->interval > 0.0f ? s->spacing / s->interval : NUKE_PASS_SPEED; }

/* ---- rows ---------------------------------------------------------------------------------------------------- */
static uint32_t AddBomb(const HfApi* hf, HfMod* mod, const char* name, uint32_t base, int damage, int blast)
{
    HfProjectile p = {sizeof p};
    p.base = base;
    p.name = name;
    p.damage = g_damage[damage].id;
    p.impact_explosion = p.expiry_explosion = g_blasts[blast].type;
    return hf->add_projectile(mod, &p);
}

static uint32_t AddStratagem(const HfApi* hf, HfMod* mod, StrikeId id, const char* name, const char* description, const char* code,
                             const char* icon, uint32_t traits, uint32_t heading)
{
    /* The beacon calls in an invisible trigger box: the bombs and the aircraft are the mod's. */
    static const uint64_t quiet[1] = {0x09F0FA5A99510465ull};
    const Strike* st = &g_strikes[id];
    HfStratagem s = {sizeof s};
    s.base = HF_STRATAGEM_ORBITAL_SMOKE_STRIKE;
    s.name = name;
    s.title = st->title;
    s.description = description;
    s.code = code;
    s.icon = icon;
    s.cooldown = st->cooldown;
    s.uses = (int32_t)st->uses;
    s.payload = quiet;
    s.payload_count = 1;
    s.category = HF_CATEGORY_OFFENSIVE;
    s.beam = HF_BEAM_RED;
    s.flags = traits;
    s.selection_category = heading;
    s.selection_order = (int32_t)id;
    return hf->add_stratagem(mod, &s);
}

/* How many of the strikes were added. */
int StrikesAdd(const HfApi* hf, HfMod* mod, uint32_t heading)
{
    for (int i = 0; i < D_COUNT; i++)
    {
        HfDamage d = {sizeof d, g_damage[i].base, g_damage[i].name, 1.0f};
        g_damage[i].id = hf->add_damage(mod, &d);
        if (g_damage[i].id == 0) { hf->log(mod, "%s: not added: %s", g_damage[i].name, hf->last_log(mod)); return 0; }
    }
    for (int i = 0; i < B_COUNT; i++)
    {
        BlastSpec* b = &g_blasts[i];
        HfExplosion e = {sizeof e};
        e.base = b->base;
        e.name = b->name;
        e.damage = g_damage[b->damage].id;
        e.inner_radius = b->inner;
        e.outer_radius = b->outer;
        e.shockwave_radius = b->shockwave;
        b->type = hf->add_explosion(mod, &e);
        if (b->type == 0) hf->log(mod, "%s: not added: %s", b->name, hf->last_log(mod));
    }
    Strike* nuke = &g_strikes[STRIKE_NUKE], * napalm = &g_strikes[STRIKE_NAPALM];
    nuke->impact = g_blasts[B_NUKE_IMPACT].type;
    nuke->blast = g_blasts[B_NUKE_BLAST].type;
    napalm->impact = napalm->blast = g_blasts[B_NAPALM].type;
    nuke->bomb = AddBomb(hf, mod, "tg/buzzard_port/mini_nuke_bomb", BOMB_EAGLE_500KG, D_NUKE_HIT, B_NUKE_IMPACT);
    napalm->bomb = AddBomb(hf, mod, "tg/buzzard_port/napalm_bomb", BOMB_EAGLE_NAPALM, D_NAPALM_HIT, B_NAPALM);
    if (nuke->bomb != 0 && nuke->impact != 0 && nuke->blast != 0)
        nuke->type = AddStratagem(hf, mod, STRIKE_NUKE, "tg/buzzard_port/mini_nuke_strike",
            "The Buzzard will drop a single mini-nuke, obliterating almost any target close to impact. Extremely effective.", "ULDDUU",
            ICON_NUKE, HF_TRAIT_EXPLOSIVE | HF_TRAIT_ANTI_TANK, heading);
    if (napalm->bomb != 0 && napalm->impact != 0)
        napalm->type = AddStratagem(hf, mod, STRIKE_NAPALM, "tg/buzzard_port/napalm_barrage",
            "The Buzzard will drop napalm bombs, creating a massive carpet of fire to halt the enemy.", "ULLRDD",
            ICON_NAPALM, HF_TRAIT_EXPLOSIVE | HF_TRAIT_FIRE, heading);
    for (int i = 0; i < STRIKE_COUNT; i++)
        hf->log(mod, "%s: stratagem %u, bomb %u, impact %u, blast %u (0: not added)", g_strikes[i].title, g_strikes[i].type,
                g_strikes[i].bomb, g_strikes[i].impact, g_strikes[i].blast);
    return (nuke->type != 0) + (napalm->type != 0);
}

/* The live game's numbers, written over the copies once the rows exist. What each copy held is logged. */
void StrikesRows(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    for (int i = 0; i < D_COUNT; i++)
    {
        const DamageSpec* s = &g_damage[i];
        HfDamageInfo* d = (HfDamageInfo*)hf->damage_row(s->id);
        if (d == NULL) { hf->log(mod, "%s: no damage row", s->name); continue; }
        hf->log(mod, "%s: copied damage %d/%d, penetration %u %u %u %u, demolition %u, stagger %u, push %u, status %u x%.1f, %u x%.1f", s->name,
                d->standard_damage, d->durable_damage, d->armor_penetration[0], d->armor_penetration[1], d->armor_penetration[2],
                d->armor_penetration[3], d->demolition, d->stagger, d->push_force, d->status_1_type, (double)d->status_1_strength,
                d->status_2_type, (double)d->status_2_strength);
        d->standard_damage = d->durable_damage = s->damage;
        for (int k = 0; k < 4; k++) if (s->ap[k] >= 0) d->armor_penetration[k] = (uint32_t)s->ap[k];
        d->demolition = s->demolition;
        d->stagger = s->stagger;
        d->push_force = s->push;
        d->status_1_type = s->status[0].type;
        d->status_1_strength = s->status[0].strength;
        d->status_2_type = s->status[1].type;
        d->status_2_strength = s->status[1].strength;
        d->status_3_type = d->status_4_type = 0;
        d->status_3_strength = d->status_4_strength = 0.0f;
    }
    for (int i = 0; i < B_COUNT; i++)
    {
        const BlastSpec* s = &g_blasts[i];
        HfExplosionSettings* e = s->type != 0 ? (HfExplosionSettings*)hf->explosion_row(s->type) : NULL;
        if (e == NULL) { hf->log(mod, "%s: no explosion row", s->name); continue; }
        if (s->fire != 0) e->fire_template = s->fire;
        hf->log(mod, "%s: radii %.1f/%.1f/%.1f, damage row %u, fire %u, shrapnel %u", s->name, (double)e->inner_radius, (double)e->outer_radius,
                (double)e->shockwave_radius, e->damage, e->fire_template, e->shrapnel_count);
    }
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        HfProjectileSettings* p = g_strikes[i].bomb != 0 ? (HfProjectileSettings*)hf->projectile_row(g_strikes[i].bomb) : NULL;
        if (p == NULL) { hf->log(mod, "%s: no bomb row", g_strikes[i].title); continue; }
        hf->log(mod, "%s: copied bomb %.0f mm, %.0f m/s, %.0f g, drag %.2f, gravity %.2f, lives %.1f s, arms after %.0f m, ricochets %u, effects %016llx %016llx",
                g_strikes[i].title, (double)p->caliber, (double)p->velocity, (double)p->mass, (double)p->drag, (double)p->gravity,
                (double)p->lifetime, (double)p->arming_distance, p->ricochets, (unsigned long long)p->spawn_effect, (unsigned long long)p->flight_effect);
        const Round* r = &kRounds[i];
        p->pellet_count = 1;
        p->caliber = r->calibre;
        p->velocity = r->speed;
        p->mass = r->mass;
        p->drag = r->drag;
        p->gravity = r->gravity;
        p->penetration_slowdown = 0.25f;
        p->arming_distance = 0.0f;
        p->ricochets = 0;
        p->lifetime = 10.0f;
        p->lifetime_variance = 0.0f;
        p->expiry_explosion = 0; /* the mini-nuke's fuse is this mod's (StrikesTick) */
    }
}

/* The countdown and the time the beacon stays, on the stratagem rows. They appear when a mission loads and are made anew for
 * each, so this looks every tick. */
static void BeaconRows(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        const Strike* s = &g_strikes[i];
        HfStratagemSettings* row = s->type != 0 ? (HfStratagemSettings*)hf->stratagem_row(s->type) : NULL;
        float call_in = s->call_in - ARRIVE_SECONDS;
        if (row == NULL || row->call_in_time == call_in) continue;
        hf->log(mod, "%s: beacon %.1f s and %.1f s after it, now %.1f s", s->title, (double)row->call_in_time, (double)row->linger, (double)call_in);
        row->call_in_time = call_in;
        row->linger = ARRIVE_SECONDS + (float)(s->bombs - 1) * s->interval + s->linger;
    }
}

/* ---- packages ------------------------------------------------------------------------------------------------ */
/* What holds the effects the copied rows play. */
static const uint64_t kPackages[] = {
    0xDE456F55554ABB56ull, /* Eagle Napalm Airstrike */
    0x9BC33B7058A2BD5Aull, /* Eagle 500kg Bomb */
    0x346D785D6CA13FF4ull, /* the Portable Hellbomb */
};
#define PACKAGES (sizeof kPackages / sizeof kPackages[0])

static void HoldPackages(HfMod* mod, float dt)
{
    static float clock = 1.0f;
    static int state[PACKAGES + 1];
    const HfApi* hf = HF_API(mod);
    const char* own = ASSET_PACKAGE;
    clock += dt;
    if (clock < 1.0f) return;
    clock = 0.0f;
    for (size_t i = 0; i < PACKAGES + (own != NULL); i++)
    {
        if (state[i] == HF_PACKAGE_RESIDENT) continue;
        int r = hf->load_package(mod, i < PACKAGES ? kPackages[i] : hf->resource_hash(own));
        if (r != state[i])
            hf->log(mod, "package %016llx: %s", (unsigned long long)(i < PACKAGES ? kPackages[i] : hf->resource_hash(own)),
                    r == HF_PACKAGE_RESIDENT ? "loaded" : r == HF_PACKAGE_LOADING ? "loading" : hf->last_log(mod));
        state[i] = r;
    }
}

/* ---- bombs --------------------------------------------------------------------------------------------------- */
typedef struct Sortie { int active, next; float t; Call call; } Sortie;
static Sortie g_sorties[8];
typedef struct Fuse { int active; float t, at[3]; } Fuse; /* a mini-nuke lying in the ground */
static Fuse g_fuses[8];
static struct { int on, strike; float t, expected, at[3], dir[3]; } g_check[STRIKE_COUNT]; /* where a call's first bomb is due, for the log */

void StrikesClear(void)
{
    memset(g_sorties, 0, sizeof g_sorties);
    memset(g_fuses, 0, sizeof g_fuses);
    memset(g_check, 0, sizeof g_check);
}

void StrikesStart(HfMod* mod, const Call* call)
{
    for (size_t i = 0; i < sizeof g_sorties / sizeof g_sorties[0]; i++)
    {
        if (g_sorties[i].active) continue;
        g_sorties[i] = (Sortie){.active = 1, .call = *call};
        return;
    }
    HF_API(mod)->log(mod, "%s: eight strikes are under way, so this one is dropped", g_strikes[call->strike].title);
}

/* -1 to 1, the same for the same bomb of the same call */
static float Scatter(uint32_t seed, uint32_t n)
{
    uint32_t h = (seed ^ (n * 0x9E3779B9u)) * 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFu) / 32767.5f - 1.0f;
}

/* 0: packages are still loading, so this bomb is tried again. */
static int DropBomb(HfMod* mod, const Sortie* s)
{
    const HfApi* hf = HF_API(mod);
    const Call* c = &s->call;
    const Strike* st = &g_strikes[c->strike];
    float along = (float)s->next * st->spacing, across = st->scatter * Scatter(c->seed, (uint32_t)s->next);
    float at[3] = {c->beacon[0] + along * c->hx - across * c->hy, c->beacon[1] + along * c->hy + across * c->hx, c->beacon[2]};
    /* It leaves the bay, on the aircraft's line; only its aim goes to the side. */
    float from[3] = {c->beacon[0] + (along - st->lead) * c->hx, c->beacon[1] + (along - st->lead) * c->hy, c->beacon[2] + DROP_HEIGHT};
    float fx = at[0] - from[0], fy = at[1] - from[1], flat = sqrtf(fx * fx + fy * fy), arc[2], seconds = 0.0f;
    if (!ArcAim(&kRounds[c->strike], flat, DROP_HEIGHT, arc, &seconds)) hf->log(mod, "%s: bomb %d has no arc to its target", st->title, s->next);
    float dir[3] = {fx / flat * arc[0], fy / flat * arc[0], arc[1]};
    int r = hf->spawn_projectile(mod, st->bomb, from, dir);
    if (r == HF_ACT_WAITING) return 0;
    if (s->next == 0)
    {
        g_check[c->strike].on = 1;
        g_check[c->strike].t = 0.0f;
        g_check[c->strike].expected = seconds;
        memcpy(g_check[c->strike].at, at, sizeof at);
        memcpy(g_check[c->strike].dir, dir, sizeof dir);
        hf->log(mod, "%s: first bomb answered %d, due at %.1f %.1f %.1f in %.2f s", st->title, r, (double)at[0], (double)at[1], (double)at[2], (double)seconds);
    }
    if (r == 0) hf->log(mod, "%s: bomb %d refused: %s", st->title, s->next, hf->last_log(mod));
    return 1;
}

/* The mini-nuke goes off. 0: try again. */
static int Detonate(HfMod* mod, const float at[3])
{
    const HfApi* hf = HF_API(mod);
    int r = hf->spawn_explosion(mod, g_strikes[STRIKE_NUKE].blast, at);
    if (r == HF_ACT_WAITING) return 0;
    if (r != 0) hf->log(mod, "mini-nuke: went off (%d)", r);
    else hf->log(mod, "mini-nuke: the blast was refused: %s", hf->last_log(mod));
    return 1;
}

/* The mini-nuke is in the ground. A joined player's machine sees it lie there; the host's sets it off. */
static void LightFuse(HfMod* mod, const float at[3])
{
    static const float down[3] = {0.0f, 0.0f, -1.0f};
    const float* dir = g_check[STRIKE_NUKE].dir;
    for (size_t i = 0; IsHost(mod) && i < sizeof g_fuses / sizeof g_fuses[0]; i++)
    {
        if (g_fuses[i].active) continue;
        g_fuses[i] = (Fuse){1, NUKE_FUSE, {at[0], at[1], at[2]}};
        break;
    }
    BombLies(mod, at, dir[2] < 0.0f ? dir : down, NUKE_FUSE);
}

/* An explosion was asked for: the mini-nuke's impact lights its fuse, and a call's first bomb is checked against its aim. */
void StrikesExplosion(HfMod* mod, const HfExplosionEvent* e)
{
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        if (g_strikes[i].impact == 0 || e->type != g_strikes[i].impact) continue;
        if (g_check[i].on)
        {
            g_check[i].on = 0;
            HF_API(mod)->log(mod, "%s: first bomb landed after %.2f s (due in %.2f), off by %.1f %.1f %.1f m", g_strikes[i].title, (double)g_check[i].t,
                             (double)g_check[i].expected, (double)(e->position[0] - g_check[i].at[0]), (double)(e->position[1] - g_check[i].at[1]),
                             (double)(e->position[2] - g_check[i].at[2]));
        }
        if (i == STRIKE_NUKE) LightFuse(mod, e->position);
    }
}

void StrikesTick(HfMod* mod, float dt)
{
    HoldPackages(mod, dt);
    BeaconRows(mod);
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        if (!g_check[i].on) continue;
        g_check[i].t += dt;
        if (g_check[i].t < g_check[i].expected + 3.0f) continue;
        g_check[i].on = 0;
        HF_API(mod)->log(mod, "%s: the first bomb's impact was never seen", g_strikes[i].title);
        if (i == STRIKE_NUKE) LightFuse(mod, g_check[i].at); /* so the strike is never a dud */
    }
    for (size_t i = 0; i < sizeof g_fuses / sizeof g_fuses[0]; i++)
    {
        if (!g_fuses[i].active || (g_fuses[i].t -= dt) > 0.0f) continue;
        if (Detonate(mod, g_fuses[i].at)) g_fuses[i].active = 0;
    }
    for (size_t i = 0; i < sizeof g_sorties / sizeof g_sorties[0]; i++)
    {
        Sortie* s = &g_sorties[i];
        if (!s->active) continue;
        const Strike* st = &g_strikes[s->call.strike];
        s->t += dt;
        while (s->next < st->bombs && s->t >= ARRIVE_SECONDS + (float)s->next * st->interval)
        {
            if (!DropBomb(mod, s)) break;
            s->next++;
        }
        if (s->next >= st->bombs) s->active = 0;
        else if (s->t > ARRIVE_SECONDS + 30.0f)
        {
            HF_API(mod)->log(mod, "%s: given up after 30 s, its packages never loaded", st->title);
            s->active = 0;
        }
    }
}
