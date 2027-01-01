/* Runs the whole mod against a stand-in for HellForge and the game: calls each strike, rearms, joins as a second player.
 *   gcc -g -fsanitize=address,undefined -Isrc -I<mod-sdk> '-D__declspec(x)=' tests/host_test.c src/[a-z]*.c -lm */
#include <sys/mman.h>
#include <stdarg.h>
#include <stdlib.h>
#include "port.h"
#include "settings.h"

int hellforge_mod_init(const HfApi* hf, HfMod* mod);

static HfApi api;
static struct { const HfApi* hf; } mod_object;
#define MOD ((HfMod*)&mod_object)
static int bad;
#define CHECK(x) do { if (!(x)) { bad++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static HfListener listeners[32];
static HfTickCallback tick;
static HfEventCallback rows_ready;
static HfDamageInfo damage[16];
static HfExplosionSettings blast[16];
static HfProjectileSettings shot[16];
static HfStratagemSettings strat[16];
#define REARM (150u + STRIKE_COUNT)
static uint32_t n_damage, n_blast, n_shot, n_strat, role, sent;
static Call last_sent;
static uint8_t* game;                 /* the vanilla row list */
static HfStratagemSettings eagle_rearm, eagle_airstrike;
static HfClock game_clock;
static uint8_t* history, * user_object;
static HfMotionManager motion;
static uint8_t descriptor[2][0x20];
static void* descriptors[2] = {descriptor[0], descriptor[1]}; /* the thrower and a beacon ball */
static HfFn_UseListStratagem use_list;
static HfFn_ActivateStratagemBeacon activate;
static HfFn_StartStratagemCooldown start_cooldown;
static HfFn_UpdateHudStratagemList update_hud;
static uint8_t* hud;
static int hud_told; /* what the log said of the list */
static int activated, no_activate, turret_near;
static const uint64_t jet[1] = {0x1EA61Eull};
static uint64_t eagle_payload[1];
static int hidden, used, landed_drawn;
static uint8_t position[2 * 0xA4];
static int shots, blasts, waiting, units, destroyed;
#define SHOTS 4096
static float shot_from[SHOTS][3], shot_dir[SHOTS][3], shot_time[SHOTS], now_s, nuke_at;
static uint32_t shot_type[SHOTS];
static float big_at[8];
static int bigs;
/* the game's projectile pool, for the missiles */
static uint8_t pool[0xE5040 + 0x800 * 4];
#define POOL_COUNT (*(uint32_t*)(pool + 0x30))
#define POOL_FLAG(i) (*(uint16_t*)(pool + 0x203C + (i) * 2))
#define POOL_FLY(i) ((float*)(pool + 0x3040 + (i) * 0x70))
#define POOL_KIND(i) (*(uint32_t*)(pool + 0xE5040 + (i) * 4))
static float hits[512][3], hit_time[512];
static float track[0x800][600][3]; /* where each missile was, tick by tick */
static int tracked[0x800];
static int n_hits, enemies;
static const float enemy_at[4][3] = {{110.0f, 60.0f, 10.0f}, {70.0f, 100.0f, 10.0f}, {130.0f, 95.0f, 10.0f}, {80.0f, 300.0f, 10.0f}}; /* the last down the line of bursts */

static void Log(HfMod* m, const char* f, ...) { (void)m; hud_told += strstr(f, "the list shows") != NULL; va_list a; va_start(a, f); printf("  %7.2f  ", (double)now_s); vprintf(f, a); va_end(a); puts(""); }
static const char* LastLog(HfMod* m) { (void)m; return "(why)"; }
static int On(HfMod* m, HfEvent e, HfEventCallback c, void* u) { (void)m; (void)u; if (e == HF_EVENT_PROJECTILES_READY) rows_ready = c; return 0; }
static int Subscribe(HfMod* m, uint32_t k, HfListener l, void* u, int32_t p) { (void)m; (void)u; (void)p; listeners[k] = l; return 1; }
static int OnThread(HfMod* m, HfTickCallback c, void* u) { (void)m; (void)u; tick = c; return 1; }
static uint32_t AddDamage(HfMod* m, const HfDamage* d) { (void)m; (void)d; return 700 + n_damage++; }
static uint32_t AddBlast(HfMod* m, const HfExplosion* e) { (void)m; blast[n_blast].inner_radius = e->inner_radius; blast[n_blast].outer_radius = e->outer_radius; blast[n_blast].shockwave_radius = e->shockwave_radius; return 500 + n_blast++; }
static uint32_t AddShot(HfMod* m, const HfProjectile* p) { (void)m; shot[n_shot].expiry_explosion = p->expiry_explosion; return 400 + n_shot++; }
static uint32_t AddStrat(HfMod* m, const HfStratagem* s) { (void)m; CHECK(s->base == HF_STRATAGEM_ORBITAL_SMOKE_STRIKE); strat[n_strat].type = 150 + n_strat; strat[n_strat].uses = (uint32_t)s->uses; strat[n_strat].cooldown = s->cooldown; strat[n_strat].delivery = 1; strat[n_strat].payload = (uint64_t)(uintptr_t)s->payload; strat[n_strat].payload_count = s->payload_count; strat[n_strat].origin_type = 7; memset((uint8_t*)&strat[n_strat] + 0xE4, 0x11, 4); return 150 + n_strat++; }
static uint32_t AddCategory(HfMod* m, const HfStratagemCategory* c) { (void)m; (void)c; return 1; }
static uintptr_t DamageRow(uint32_t i) { return (uintptr_t)&damage[i - 700]; }
static uintptr_t BlastRow(uint32_t i) { return (uintptr_t)&blast[i - 500]; }
static uintptr_t ShotRow(uint32_t i) { return (uintptr_t)&shot[i - 400]; }
static uintptr_t StratRow(uint32_t i) { return i - 150 < n_strat ? (uintptr_t)&strat[i - 150] : 0; }
static uint64_t Hash(const char* n) { return hf_wwise_id(n); }
static int Load(HfMod* m, uint64_t p) { (void)m; (void)p; return HF_PACKAGE_RESIDENT; }
static void Session(HfMod* m, HfSession* s) { (void)m; s->role = role; }
static int Send(HfMod* m, uint64_t to, const void* d, uint32_t n) { (void)m; (void)to; CHECK(n == sizeof last_sent); memcpy(&last_sent, d, n); sent++; return 0; }
static const char* ModFolder(HfMod* m) { (void)m; return getenv("LOCALAPPDATA"); }
/* the megapack's Mod Options Menu: what was registered, and the numbers a player left there */
typedef struct FakeSpec { const char* type; const char* label; const char* mod; const char* mod_id; const char* description; const char* const* choices;
    int32_t count, has_default; double def; int32_t has_min, has_max, has_step, pad; double min, max, step; int32_t flags, pad2; } FakeSpec;
static struct { char id[80]; double value; } menu[80];
static int n_menu, menu_there, menu_not_yet = 1; /* the first option is refused once, as a pack not up yet would */
static int MenuRegister(const char* id, const FakeSpec* s, const char** error)
{
    CHECK(!strcmp(s->type, "slider") && strlen(s->mod) <= 40 && strlen(s->mod_id) <= 64 && strlen(s->label) <= 64 && s->min < s->max && s->step > 0 && s->def >= s->min && s->def <= s->max);
    CHECK(fabs(remainder(s->def - s->min, s->step)) < 1e-3); /* on a step, or the pack moves it */
    if (menu_not_yet) { menu_not_yet = 0; *error = "not running"; return 0; }
    int i = 0;
    while (i < n_menu && strcmp(menu[i].id, id)) i++;
    if (i == n_menu)
    {
        snprintf(menu[i].id, sizeof menu[i].id, "%s", id);
        menu[n_menu++].value = s->def;
        if (!strcmp(id, "tg.buzzard_port/missile_blast.outer_radius")) menu[i].value = 9.0; /* saved from the last game */
        if (!strcmp(id, "tg.buzzard_port/strafing_run.length")) menu[i].value = 9999.0;
    }
    return 1;
}
static int MenuGet(const char* id, double* v) { for (int i = 0; i < n_menu; i++) if (!strcmp(menu[i].id, id)) { *v = menu[i].value; return 1; } return 0; }
const void* test_vpm_mom_api(void)
{
    static const struct { uint32_t version, size, spec_size, reserved; void *a, *b, *c, *d, *e; } api_ =
        {1, 56, 112, 64, (void*)MenuRegister, (void*)MenuGet, NULL, NULL, NULL};
    return menu_there ? &api_ : NULL;
}
static int GroupAt(int strike, const char* key)
{
    for (int i = 0; i < g_group_count; i++) if (g_groups[i].strike == strike && (key == NULL || !strcmp(g_groups[i].key, key))) return i;
    CHECK(!"the group is there");
    return 0;
}
static void Run(float seconds);
static void Pick(int g, const char* key, double v)
{
    char id[80];
    snprintf(id, sizeof id, "tg.buzzard_port/%s.%s", g_groups[g].key, key);
    for (int i = 0; i < n_menu; i++) if (!strcmp(menu[i].id, id)) { menu[i].value = v; return; }
    CHECK(!"the option is in the menu");
}
static float Now(int g, const char* key)
{
    for (int k = 0; k < g_groups[g].count; k++) if (!strcmp(g_groups[g].f[k].key, key)) return g_groups[g].f[k].value;
    CHECK(!"the field is there");
    return 0.0f;
}
/* One or two numbers of one strike, set in the menu. 1: the mod has taken them. */
static int Edit(int g, const char* a, double x, const char* b, double y)
{
    Pick(g, a, x);
    if (b != NULL) Pick(g, b, y);
    Run(0.6f);
    return Now(g, a) == (float)x && (b == NULL || Now(g, b) == (float)y);
}
static struct { float v[4]; int on, sets; } table[STRIKE_COUNT]; /* the host's table */
static int ShareSet(HfMod* m, uint64_t k, const void* v, uint32_t n) { (void)m; CHECK(role == HF_SESSION_HOST && k < STRIKE_COUNT && n == 16); memcpy(table[k].v, v, 16); table[k].on = 1; table[k].sets++; return 0; }
static uint32_t ShareGet(HfMod* m, uint64_t k, void* v, uint32_t n) { (void)m; CHECK(role == HF_SESSION_JOINER && n == 16); if (!table[k].on) return 0; memcpy(v, table[k].v, 16); return 16; }
static uint32_t Create(void* w, uint64_t p, const float pose[16]);
static void Link(void* w, uint32_t id, uint32_t u, int32_t n, const float pose[16], uint32_t o, uint8_t f);
static int Read(uintptr_t a, void* b, size_t n)
{
    static const uint8_t create[] = {0x48, 0x8b, 0x89, 0x88, 0x08, 0x23, 0x00, 0x48, 0x8b, 0x01, 0x48, 0xff, 0x60, 0x08, 0};
    static const uint8_t link[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x40};
    if (a == 0) return 1;
    if (a == (uintptr_t)Create) { memcpy(b, create, n); return 0; }
    if (a == (uintptr_t)Link) { memcpy(b, link, n); return 0; }
    memcpy(b, (void*)a, n);
    return 0;
}
/* the game's text for the two subtitles, one with the times it is shown between */
static char subtitle[2][64] = {"Launching smokescreen.", "{0.00->1.20} Deploying smokescreen."};
static const char* TextOfId(uint32_t id) { return id == 0x1D3A5089u ? subtitle[0] : id == 0x13538021u ? subtitle[1] : ""; }
static void* gui[126];
static const char* Subtitle(int i) { return ((const char* (*)(uint32_t, void*, void*, void*))gui[125])(i ? 0x13538021u : 0x1D3A5089u, NULL, NULL, NULL); }
static int Write(uintptr_t a, const void* b, size_t n) { CHECK(a == (uintptr_t)&gui[125] && n == 8); memcpy((void*)a, b, n); return 0; }
static uint8_t* exe_image; /* the four calls on units HellForge 0.5.0 gives no address for, each a jump at its place */
#define EXE_SIZE 0x200000u
static uintptr_t Base(const char* m, size_t* n)
{
    const int exe = !strcmp(m, "helldivers2.exe");
    CHECK(exe || !strcmp(m, "game.dll"));
    *n = 64;
    return !exe ? (uintptr_t)game : (uintptr_t)exe_image;
}
static int Shoot(HfMod* m, uint32_t t, const float p[3], const float d[3])
{
    (void)m;
    CHECK(role != HF_SESSION_JOINER);
    if (waiting > 0) { waiting--; return HF_ACT_WAITING; }
    memcpy(shot_from[shots], p, 12); memcpy(shot_dir[shots], d, 12);
    shot_time[shots] = now_s; shot_type[shots++] = t;
    uint32_t slot = POOL_COUNT++ & 0x7FF;
    tracked[slot] = 0;
    POOL_FLAG(slot) = 2; POOL_KIND(slot) = t; memset(POOL_FLY(slot), 0, 0x70); memcpy(POOL_FLY(slot), p, 12);
    for (int k = 0; k < 3; k++) POOL_FLY(slot)[3 + k] = d[k] * shot[t - 400].velocity;
    return HF_ACT_REQUESTED;
}
static int Blast(HfMod* m, uint32_t t, const float p[3])
{
    (void)m; (void)p;
    CHECK(role != HF_SESSION_JOINER);
    CHECK(t == g_strikes[STRIKE_NUKE].blast || t == g_strikes[STRIKE_500KG].blast);
    if (t == g_strikes[STRIKE_500KG].blast) big_at[bigs++ % 8] = now_s;
    blasts++; nuke_at = now_s;
    return HF_ACT_REQUESTED;
}
static void* World(void) { return game; }
static uint8_t Can(uint64_t t, uint64_t n) { (void)t; (void)n; return 1; }
typedef struct Object { uint32_t head[4]; uint64_t resource; int alive; float pose[16]; } Object;
static Object objects[4096];
static uint32_t n_objects;
static int playing, posts, falls, landings, incoming, stops, coming_in, smokes;
static float flyby_at, opened[12], lowest; /* lowest: the least height of a missile more than 50 m from its end */
static int opens;
static HfGame game_object;
static HfWwiseApi wwise;
static Object* Of(uint32_t h) { return h >= 1 && h <= n_objects && objects[h - 1].alive ? &objects[h - 1] : NULL; }
static void* SpawnUnit(void* w, const uint64_t* r, const uint64_t* n, const float* p, uint32_t a, uint64_t b, uint8_t c, uint64_t d)
{
    (void)w; (void)n; (void)a; (void)b; (void)c; (void)d;
    Object* o = &objects[n_objects++];
    o->head[2] = n_objects; o->resource = *r; o->alive = 1;
    memcpy(o->pose, p, sizeof o->pose);
    CHECK(p[15] == 1.0f && p[0] * p[0] + p[1] * p[1] + p[2] * p[2] > 0.0f);
    units++;
    return o;
}
static void* Unit(uint32_t h) { return Of(h); }
/* The entities with health: the health manager's arrays, the factions' map and the engine's list of which are alive. */
#define BEINGS 16
#define BEING_UNIT 0x10000u
static uint8_t health_manager[0x1070], faction_manager[0x12080], entity_index[0x90], generations[1024];
static uint8_t being_records[BEINGS][0x1B8];
static struct { uint64_t resource; uint32_t entity, unit, network, flags; } beings[BEINGS];
static void* being_descriptors[BEINGS];
static uint32_t faction_map[64][2], masks[BEINGS];
static float being_at[BEINGS][3];
static void Beings(void);
static int UnitIsAlive(uint32_t h) { return h >= BEING_UNIT ? h < BEING_UNIT + BEINGS : 0; }
static uint8_t HasNode(uint32_t h, uint32_t n) { (void)n; return Of(h) != NULL; }
static uint32_t Node(uint32_t h, uint32_t n) { (void)h; return n == JOINT_GUN_LEFT ? 3 : 4; }
static const float* WorldPose(uint32_t h, int32_t n)
{
    static float w[16];
    memset(w, 0, sizeof w);
    if (h >= BEING_UNIT) { CHECK(n == 0 && UnitIsAlive(h)); memcpy(w + 12, being_at[h - BEING_UNIT], 12); return w; }
    w[0] = w[5] = w[10] = 1.0f; w[15] = 1.0f;
    memcpy(w + 12, Of(h)->pose + 9, 12);
    w[12] += n == 3 ? 0.685f : -0.685f;
    return w;
}
/* the pilot: what he said and when */
#define RADIO ((void*)(uintptr_t)0x0DEF) /* the world's own sound object: posted on as it is */
static struct { uint32_t event; float at; } said[256];
static int n_said, voice_loads, voice_missing;
static const uint8_t* voice_bank;
static uint32_t voice_size;
static uint32_t state = HF_STATE_MISSION;
static uint32_t GameState(HfMod* m) { (void)m; Beings(); return state; }
static uint64_t Post(void* w, uint32_t event, void* o, uint64_t f)
{
    (void)w; (void)f;
    if (o == RADIO)
    {
        CHECK(voice_loads == 1);
        said[n_said % 256].event = event;
        said[n_said++ % 256].at = now_s;
        return 1;
    }
    CHECK(o != NULL && ((Object*)o)->alive && ((Object*)o)->pose[12] > 0.9f);
    if (event == SOUND_NUKE_FALLING) falls++;
    else if (event == SOUND_NAPALM_INCOMING) incoming++;
    else if (event == SOUND_NAPALM_BLAST) stops++;
    else if (event == SOUND_NUKE_LANDED) { landings++; CHECK(landings <= falls); }
    else if (event == SOUND_BOMBS_INCOMING || event == SOUND_MISSILES_INCOMING) coming_in++;
    else if (event == SOUND_BOMBS_INCOMING_STOP || event == SOUND_MISSILES_INCOMING_STOP) coming_in--;
    else if (event == SOUND_MISSILES_OPEN) opened[opens++ % 12] = now_s;
    else if (event == SOUND_STRAFE_FLYBY_START || event == SOUND_MISSILES_FLYBY_START) { playing++; flyby_at = now_s; }
    else if (event == SOUND_STRAFE_FLYBY_STOP || event == SOUND_MISSILES_FLYBY_STOP) playing--;
    else playing += event == SOUND_FLYBY_START ? 1 : event == SOUND_FLYBY_STOP ? -1 : 100;
    return (uint64_t)++posts;
}
static uint32_t Source(void* w, uint64_t u, uint32_t n) { (void)w; (void)n; return ((Object*)(uintptr_t)u)->head[2]; }
static void* SourceObject(void* w, uint32_t s) { (void)w; return s == 0x0DEFu ? (void*)(intptr_t)-1 : Of(s); } /* a world's object is no source */
static void Pose(uint32_t h, int32_t n, const float* p) { (void)n; CHECK(Of(h) != NULL); memcpy(Of(h)->pose, p, 64); }
static void Update(void* w, void* u) { (void)w; (void)u; }
static void Destroy(void* w, const uint32_t* u, uint32_t n) { (void)w; for (uint32_t i = 0; i < n; i++) { CHECK(Of(u[i]) != NULL); Of(u[i])->alive = 0; destroyed++; } }
static void Being(uint32_t entity, uint64_t resource, const float at[3], uint32_t mask, uint32_t life, int health)
{
    uint32_t n = (*(uint32_t*)(health_manager + 0x1020))++;
    CHECK(n < BEINGS);
    beings[n].resource = resource; beings[n].entity = entity; beings[n].unit = BEING_UNIT + n;
    being_descriptors[n] = &beings[n];
    memcpy(being_at[n], at, 12);
    memcpy(being_records[n] + 0x14, &health, 4);
    memcpy(being_records[n] + 0x19C, &life, 4);
    generations[entity & 0x3FFFFF] = (uint8_t)(entity >> 22);
    masks[n] = mask;
    if (mask == 0) return;
    uint32_t i = entity * 7u % 64u;
    while (faction_map[i][0] != 0xFFFFFFFFu) i = (i + 1) % 64;
    faction_map[i][0] = entity; faction_map[i][1] = n;
}
static float helldiver_at[3]; /* another Helldiver, who stands nearer to the beacon than the thrower */
static void Beings(void)
{
    static const uint64_t charger = 0x1A7FCDFF98C664B0ull, helldiver = 0x4D1C334D294DFA97ull;
    static const float turret[3] = {190.0f, 50.0f, 10.0f}, far[3] = {251.0f, 50.0f, 10.0f};
    *(uint32_t*)(health_manager + 0x1020) = 0;
    *(void**)(health_manager + 0x1048) = being_descriptors; *(void**)(health_manager + 0x1058) = being_records;
    *(void**)(faction_manager + 0x12050) = faction_map; *(uint32_t*)(faction_manager + 0x12058) = 64;
    *(uint32_t*)(faction_manager + 0x1205C) = 0xFFFFFFFFu; *(uint32_t*)(faction_manager + 0x12060) = 7; *(void**)(faction_manager + 0x12078) = masks;
    *(uint32_t*)(entity_index + 0x80) = sizeof generations; *(void**)(entity_index + 0x88) = generations;
    memset(faction_map, 0xFF, sizeof faction_map);
    if (!hidden)
    {
        Being(91, helldiver, helldiver_at, 1, 0, 100);
        Being(77, helldiver, (const float*)position, 1, 1, 50); /* downed */
    }
    for (int i = 0; i < enemies; i++) Being(300u + (uint32_t)i, charger, enemy_at[i], i % 2 ? 6u : 0u, 0, 1000); /* an enemy by its faction, or by its type */
    static const float beside[3] = {100.0f, 90.0f, 10.0f};
    Being(400, 5, beside, 0, 0, 1);        /* none to aim at */
    Being(401, charger, beside, 3, 0, 1);  /* on the Helldivers' side */
    Being(402, charger, beside, 0, 2, 0);  /* dead */
    Being(403, charger, beside, 0, 0, 1);  /* gone from the engine */
    generations[403] = 9;
    Being(501, 0xAEAEF7A1851E6C9Dull, far, 2, 0, 800); /* a turret out of its range */
    if (turret_near) Being(500, 0xAEAEF7A1851E6C9Dull, turret, 2, 0, 800);
}
/* A use starts the entry's cooldown on every history, and an Eagle's could use up Eagle Rearm: it must read an orbital here. */
static HfStratagemSettings* Kind(uint32_t type, uint32_t delivery)
{
    HfStratagemSettings* row = (HfStratagemSettings*)StratRow(type);
    CHECK(row != NULL && row->delivery == delivery && row->origin_type == (delivery == 0 ? 3u : 7u));
    /* an Eagle's kind with no jet for its payload crashes the game as the beacon lands, and an orbital's with one would send the jet's body */
    CHECK(row != NULL && row->payload_count == 1 && *(const uint64_t*)(uintptr_t)row->payload == (delivery == 0 ? jet[0] : 0x09F0FA5A99510465ull));
    return row;
}
static void GameUse(uint64_t a, uint64_t p, const uint32_t* u, const float* w, uint8_t f)
{
    (void)a; (void)w; (void)f;
    if (u[0] >= 150 && u[0] != REARM) Kind(u[0], 1);
    used++;
    if (start_cooldown != NULL) start_cooldown(history, p, u[1], 1, 0.0f);
}
static uint64_t GameActivate(void* m, int32_t e, uint32_t t, const float* p, void* r, uint32_t type, uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    (void)m; (void)r;
    CHECK(e == 6 && t == 55 && a == 1 && b == 2 && c == 3 && d == 4);
    if (type >= 150 && type != REARM) Kind(type, 1); /* an Eagle's would send a jet */
    HfStratagemEvent ev = {{sizeof ev, HF_ON_STRATAGEM, 0}, type, 0, {p[0], p[1], p[2]}};
    activated++;
    listeners[HF_ON_STRATAGEM](MOD, &ev.info, NULL);
    return 42;
}
static void GameCooldown(void* h, uint64_t p, uint32_t slot, uint8_t stamp, float cooldown)
{
    uint8_t* record = h;
    (void)stamp; (void)cooldown;
    if (*(uint64_t*)record != p || slot >= *(uint32_t*)(record + 0x7C0)) return;
    uint8_t* s = record + 0x1C0 + slot * 0x30;
    const uint64_t from = *(uint64_t*)(s + 0x20);
    if (StratRow(*(uint32_t*)s) != 0) *(uint64_t*)(s + 0x18) = (from > game_clock.now ? from : game_clock.now) + (uint64_t)(((HfStratagemSettings*)StratRow(*(uint32_t*)s))->cooldown * 1e6f);
}
static void GameUpdateHud(uint8_t* list, float step, uint32_t player, float fade) { CHECK(list == hud && step == 0.5f && player == 55 && fade == 1.0f); }
static int Hook(HfMod* m, const char* n, void* detour, void** original, int32_t p)
{
    (void)m; (void)p;
    if (!strcmp(n, "ActivateStratagemBeacon"))
    {
        activate = (HfFn_ActivateStratagemBeacon)detour;
        if (!no_activate) *original = (void*)GameActivate;
        return 0;
    }
    CHECK(!"a name HellForge 0.5.0 has");
    return 1;
}
static int decoded, hooked_at; /* the game's code can be read; how many hooks are in */
static int CodeMatches(uintptr_t a, const char* pattern) 
{
    if (a >= (uintptr_t)exe_image && a < (uintptr_t)exe_image + EXE_SIZE) return *(uint8_t*)a == 0x48; /* the exe's code is never encoded */
    CHECK(a > (uintptr_t)game && strlen(pattern) > 90);
    return decoded;
}
static int HookAt(HfMod* m, uintptr_t at, void* detour, void** original, int32_t p)
{
    (void)m; (void)p;
    CHECK(decoded);
    hooked_at++;
    if (at == (uintptr_t)game + 0x135C2C0u) { start_cooldown = (HfFn_StartStratagemCooldown)detour; *original = (void*)GameCooldown; }
    else if (at == (uintptr_t)game + 0x1834A10u) { update_hud = (HfFn_UpdateHudStratagemList)detour; *original = (void*)GameUpdateHud; }
    else { CHECK(at == (uintptr_t)game + 0x66E6D0u); use_list = (HfFn_UseListStratagem)detour; *original = (void*)GameUse; }
    return 0;
}
/* the engine's particle calls, behind code that reads as the known one */
static uint64_t world_table[0x400 / 8], * engine_api[4] = {NULL, world_table};
static int glows, linked;
static uint32_t Create(void* w, uint64_t p, const float pose[16]) { (void)w; if (p == CASE_BURST) { CHECK(pose[14] > 50.0f && pose[15] == 1.0f); return 5000u + (uint32_t)++smokes; } CHECK(p == Hash(ENGINE_GLOW) && pose[15] == 1.0f); return 900u + (uint32_t)++glows; }
static void Link(void* w, uint32_t id, uint32_t u, int32_t n, const float pose[16], uint32_t o, uint8_t f) { (void)w; (void)n; (void)f; CHECK(id > 900 && Of(u) != NULL && pose[15] == 1.0f && o == 0); linked++; }
static uintptr_t Function(HfMod* m, const char* n)
{
    (void)m;
    static const struct { const char* name; void* fn; } all[] = {{"MainWorld", (void*)World}, {"CanGetResource", (void*)Can},
        {"WorldSpawnUnit", (void*)SpawnUnit}, {"UnitFromHandle", (void*)Unit}, {"UnitSetLocalPose", (void*)Pose}, {"UpdateUnit", (void*)Update}, {"WorldQueueUnitsDestroy", (void*)Destroy}};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (!strcmp(all[i].name, n)) return (uintptr_t)all[i].fn;
    CHECK(!"a function HellForge 0.5.0 gives out");
    return 0;
}
static void MakeExe(void)
{
    static const struct { uint32_t rva; void* fn; } calls[] = {{0x1FEEB0u, (void*)UnitIsAlive}, {0x1FD220u, (void*)WorldPose}, {0x1FE590u, (void*)HasNode}, {0x1FE5E0u, (void*)Node}, {0x20u, (void*)TextOfId}};
    exe_image = mmap(NULL, EXE_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(exe_image != MAP_FAILED);
    for (size_t i = 0; i < sizeof calls / sizeof calls[0]; i++)
    {
        uint8_t* at = exe_image + calls[i].rva; /* mov rax, fn; jmp rax */
        at[0] = 0x48; at[1] = 0xB8; memcpy(at + 2, &calls[i].fn, 8); at[10] = 0xFF; at[11] = 0xE0;
    }
}
static uintptr_t Global(HfMod* m, const char* n)
{
    (void)m;
    static void* cell[8];
    static void* health_cell = health_manager, * faction_cell = faction_manager, * entity_cell = entity_index;
    if (!strcmp(n, "HealthManager")) return (uintptr_t)&health_cell;
    if (!strcmp(n, "FactionManager")) return (uintptr_t)&faction_cell;
    if (!strcmp(n, "EngineEntityIndex")) return (uintptr_t)&entity_cell;
    static void* engine_cell = engine_api;
    static void* pool_cell = pool;
    if (!strcmp(n, "ProjectileSystem")) return (uintptr_t)&pool_cell;
    if (!strcmp(n, "EngineApi")) return (uintptr_t)&engine_cell;
    void* o = !strcmp(n, "Clock") ? (void*)&game_clock : !strcmp(n, "PlayerHistory") ? history : !strcmp(n, "LocalUser") ? user_object
        : !strcmp(n, "MotionManager") ? (void*)&motion : !strcmp(n, "WwiseApi") ? (void*)&wwise : !strcmp(n, "Game") ? (void*)&game_object : NULL;
    int i = n[0] == 'C' ? 0 : n[0] == 'P' ? 1 : n[0] == 'L' ? 2 : n[0] == 'M' ? 3 : n[0] == 'W' ? 4 : 5;
    cell[i] = o;
    return o != NULL ? (uintptr_t)&cell[i] : 0;
}

/* a bomb lands when its arc says, and the game asks for its impact explosion */
static struct { int on; float at_s, p[3]; uint32_t type; } landing[SHOTS];
static struct { int on; float at_s; HfStratagemEvent e; } ending[8]; /* beacons counting down */
static float most_y, least_y; /* the aircraft's way */
static void Run(float seconds)
{
    static int seen;
    for (float t = 0; t < seconds; t += 1.0f / 60.0f)
    {
        now_s += 1.0f / 60.0f;
        game_clock.now += 16667;
        tick(MOD, 1.0f / 60.0f, NULL);
        for (int i = 0; i < 8; i++)
            if (ending[i].on && now_s >= ending[i].at_s) { ending[i].on = 0; (no_activate ? GameActivate : activate)(NULL, 6, 55, ending[i].e.position, NULL, ending[i].e.type, 1, 2, 3, 4); }
        for (uint32_t i = 0; i < n_objects; i++)
            if (objects[i].alive && objects[i].resource == Hash(AIRCRAFT_UNIT) && objects[i].pose[12] == 1.0f)
            {
                if (objects[i].pose[10] > most_y) most_y = objects[i].pose[10];
                if (objects[i].pose[10] < least_y) least_y = objects[i].pose[10];
            }
        for (; seen < shots; seen++)
        {
            int nuke = shot_type[seen] == g_strikes[STRIKE_NUKE].bomb || shot_type[seen] == g_strikes[STRIKE_500KG].bomb, which = 0;
            while (g_strikes[which].bomb != shot_type[seen]) which++;
            if (which == STRIKE_MISSILES) continue; /* flown below */
            float flat = sqrtf(shot_dir[seen][0] * shot_dir[seen][0] + shot_dir[seen][1] * shot_dir[seen][1]), s;
            Round r = nuke ? (Round){500, 5, 0.5f, 50, 500} : which == STRIKE_STRAFE ? (Round){900, 1, 0.3f, 30, 400} : (Round){1000, 1, 0.5f, 25, 500};
            float down = which == STRIKE_STRAFE ? shot_from[seen][2] - 10.0f : 100.0f; /* rounds are fired from the guns */
            float x = ArcFall(&r, flat, shot_dir[seen][2], down, &s);
            landing[seen].on = 1;
            landing[seen].at_s = now_s + s;
            landing[seen].type = g_strikes[which].impact;
            for (int k = 0; k < 2; k++) landing[seen].p[k] = shot_from[seen][k] + shot_dir[seen][k] / flat * x;
            landing[seen].p[2] = shot_from[seen][2] - down;
        }
        for (uint32_t i = 0; i < POOL_COUNT; i++) /* missiles fly as the mod steers them, until the ground */
        {
            float* f = POOL_FLY(i);
            if (POOL_KIND(i) != g_strikes[STRIKE_MISSILES].bomb || POOL_FLAG(i) != 2) continue;
            CHECK(fabsf(sqrtf(f[3] * f[3] + f[4] * f[4] + f[5] * f[5]) - 100.0f) < 0.5f);
            for (int k = 0; k < 3; k++) f[k] += f[3 + k] / 60.0f;
            f[12] += 100.0f / 60.0f;
            if (tracked[i] < 600) memcpy(track[i][tracked[i]++], f, 12);
            if (f[2] > 11.0f) continue;
            for (int k = 0; k < tracked[i]; k++) if (hypotf(track[i][k][0] - f[0], track[i][k][1] - f[1]) > 50.0f) lowest = fminf(lowest, track[i][k][2]);
            POOL_FLAG(i) = 3;
            hit_time[n_hits] = now_s;
            memcpy(hits[n_hits++], f, 12);
            HfExplosionEvent e = {{sizeof e, HF_ON_EXPLOSION, 0}};
            e.type = g_strikes[STRIKE_MISSILES].impact;
            memcpy(e.position, f, 12);
            listeners[HF_ON_EXPLOSION](MOD, &e.info, NULL);
        }
        for (int i = 0; i < shots; i++)
        {
            if (!landing[i].on || landing[i].at_s > now_s) continue;
            landing[i].on = 0;
            for (uint32_t k = 0; k < n_objects; k++) /* the drawn bomb is there when its blast is */
                if (objects[k].alive && objects[k].resource == BOMB_UNIT && hypotf(objects[k].pose[9] - landing[i].p[0], objects[k].pose[10] - landing[i].p[1]) < 9.0f
                    && fabsf(objects[k].pose[11] - landing[i].p[2]) < 9.0f) { landed_drawn++; break; }
            HfExplosionEvent e = {{sizeof e, HF_ON_EXPLOSION, 0}};
            e.type = landing[i].type;
            memcpy(e.position, landing[i].p, 12);
            listeners[HF_ON_EXPLOSION](MOD, &e.info, NULL);
        }
    }
}
static uint8_t* SlotAt(int i) { return history + 0x1C0 + i * 0x30; }
#define SLOT_TYPE(i) (*(uint32_t*)SlotAt(i))
#define SLOT_USES(i) (*(uint32_t*)(SlotAt(i) + 4))
#define SLOT_END(i) (*(uint64_t*)(SlotAt(i) + 0x18))
#define SLOT_ARRIVAL(i) (*(uint64_t*)(SlotAt(i) + 0x20))
#define SLOTS (*(uint32_t*)(history + 0x7C0))
static float modifier = 1.0f, slot_says; /* how much longer the mission makes every countdown, and what the slot has it at: 0 for no time */
static int missed; /* the start of a call is not seen */
/* The beacon is down: the game counts the use a second in, and the countdown ends when the row says. */
static void Throw(uint32_t strike, float x, float y, float z)
{
    for (uint32_t i = 0; i < SLOTS; i++) if (SLOT_TYPE(i) == g_strikes[strike].type) SLOT_USES(i)--;
    const float countdown = (CallIn((int)strike) - 0.95f) * modifier;
    for (uint32_t i = 0; i < SLOTS; i++)
        if (SLOT_TYPE(i) == g_strikes[strike].type && slot_says != 0.0f) SLOT_ARRIVAL(i) = game_clock.now + (uint64_t)((CallIn((int)strike) - 0.95f) * slot_says * 1e6f);
    const float at[3] = {x, y, z};
    helldiver_at[0] = x + 1.0f; helldiver_at[1] = y; helldiver_at[2] = z;
    uint32_t use[3] = {g_strikes[strike].type, 31, 55};
    for (uint32_t i = 0; i < SLOTS; i++) if (SLOT_TYPE(i) == use[0]) use[1] = i;
    Kind(g_strikes[strike].type, no_activate ? 1 : 0); /* the beacon lands: the game reads the row to plan its way */
    int before = used;
    if (!missed)
    {
        use_list(0, 1234, use, at, 1);
        use_list(0, 9999, use, at, 1); /* another player's: his own machine tells of it */
        CHECK(used == before + 2);
    }
    for (int i = 0; i < 8; i++)
    {
        if (ending[i].on) continue;
        ending[i].on = 1;
        ending[i].at_s = now_s + countdown;
        ending[i].e = (HfStratagemEvent){{sizeof(HfStratagemEvent), HF_ON_STRATAGEM, 0}, g_strikes[strike].type, 0, {x, y, z}};
        break;
    }
}

/* ---- the live game's voice archive, as this test makes it ---- */
static uint8_t arc[1 << 16], str[1 << 18];
static uint32_t arc_size, str_size;
static void W32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
static void W64(uint8_t* p, uint64_t v) { memcpy(p, &v, 8); }
static uint32_t R32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
#define VOICES 3
static const uint32_t clip_ids[VOICES] = {900u, 70u, 500u}; /* not in order */
static const uint32_t clip_sizes[VOICES] = {30001u, 517u, 70000u};
static uint8_t ClipByte(int c, uint32_t i) { return i < 4 ? (uint8_t)"RIFF"[i] : c == 1 ? (uint8_t)(i % 7) : (uint8_t)(i * 31u + (i >> 8) * 17u + (uint32_t)c); }

/* LZ4: one literal run, then a match that repeats its last `back` bytes, then the last literals */
static uint32_t Pack(const uint8_t* in, uint32_t n, uint8_t* out)
{
    uint32_t o = 0, back = 7, lead = 0, same;
    for (uint32_t i = back; i + 20 < n; i++) if (memcmp(in + i, in + i - back, 12) == 0) { lead = i; break; }
    if (lead == 0) lead = n;
    for (same = 0; lead < n && lead + same + 5 < n && in[lead + same] == in[lead + same - back];) same++;
    uint32_t match = lead < n ? same - 4 : 0;
    out[o++] = (uint8_t)((lead < 15 ? lead : 15) << 4 | (lead < n ? (match < 15 ? match : 15) : 0));
    if (lead >= 15) { uint32_t r = lead - 15; for (; r >= 255; r -= 255) out[o++] = 255; out[o++] = (uint8_t)r; }
    memcpy(out + o, in, lead); o += lead;
    if (lead == n) return o;
    out[o++] = (uint8_t)back; out[o++] = 0;
    if (match >= 15) { uint32_t r = match - 15; for (; r >= 255; r -= 255) out[o++] = 255; out[o++] = (uint8_t)r; }
    uint32_t rest = n - lead - same;
    if (rest >= 15) { out[o++] = 0xF0; uint32_t r = rest - 15; for (; r >= 255; r -= 255) out[o++] = 255; out[o++] = (uint8_t)r; } else out[o++] = (uint8_t)(rest << 4);
    memcpy(out + o, in + lead + same, rest);
    return o + rest;
}
static FILE* Contain(const uint8_t* data, uint32_t size, uint32_t each)
{
    static uint8_t packed[1 << 17];
    FILE* f = tmpfile();
    uint32_t count = (size + each - 1) / each, at = 32 + 32 * count;
    uint8_t head[32] = "DSAR", row[32];
    W32(head + 8, count); W32(head + 12, at); W64(head + 16, size);
    fwrite(head, 1, 32, f);
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t whole = i + 1 < count ? each : size - i * each, n = whole;
        const uint8_t* from = data + i * each;
        memset(row, 0, sizeof row);
        if (i % 2 == 1 && whole > 40) { n = Pack(from, whole, packed); from = packed; row[24] = 3; }
        W64(row, i * each); W64(row + 8, at); W32(row + 16, whole); W32(row + 20, n);
        fseek(f, 32 + 32 * (long)i, SEEK_SET); fwrite(row, 1, 32, f);
        fseek(f, (long)at, SEEK_SET); fwrite(from, 1, n, f);
        at += n;
    }
    return f;
}
static uint8_t* Entry(int i, const char* name, const char* type, uint32_t main_at, uint32_t main_size, uint32_t stream_at, uint32_t stream_size)
{
    uint8_t* e = arc + 72 + 32 * 2 + 80 * i;
    W64(e, Hash(name)); W64(e + 8, Hash(type)); W64(e + 16, main_at); W64(e + 24, stream_at); W32(e + 56, main_size); W32(e + 60, stream_size);
    return e;
}
int TestVoice(FILE** a, FILE** b);
int TestVoice(FILE** a, FILE** b)
{
    if (voice_missing) return 0;
    char name[64];
    W32(arc, 0xF0000011u); W32(arc + 4, 2); W32(arc + 8, VOICES + 1);
    uint8_t* bank = arc + 1024, * p = bank + 16;
    memcpy(p, "BKHD", 4); W32(p + 4, 40); for (int i = 0; i < 40; i++) p[8 + i] = (uint8_t)(0xA0 + i);
    p += 48;
    uint8_t* hirc = p;
    memcpy(p, "HIRC", 4); W32(p + 8, VOICES + 2);
    p += 12;
    for (int i = 0; i < VOICES; i++)
    {
        p[0] = 2; W32(p + 1, 53); W32(p + 5, 0x100u + (uint32_t)i); W32(p + 9, 0x00040001u); p[13] = 2; W32(p + 14, clip_ids[i]); W32(p + 18, 0x77u); W32(p + 22, 1484); p[26] = 1;
        p += 58;
        snprintf(name, sizeof name, "content/audio/us/%u", clip_ids[i]);
        while (str_size % 16 != 0) str_size++;
        Entry(i, name, "wwise_stream", 0, 12, str_size, clip_sizes[i]);
        for (uint32_t k = 0; k < clip_sizes[i]; k++) str[str_size + k] = ClipByte(i, k);
        str_size += clip_sizes[i];
    }
    p[0] = 7; W32(p + 1, 48); W32(p + 5, 0x0167059Bu); W32(p + 13, 0x069E69C4u); p += 53;
    p[0] = 7; W32(p + 1, 48); W32(p + 5, 0x33E2F756u); W32(p + 13, 0x069E69C4u); p += 53; /* not the pilot's: stays */
    W32(hirc + 4, (uint32_t)(p - hirc) - 8);
    Entry(VOICES, "content/audio/us/Radio_Buzzard_Pilot_VO", "wwise_bank", 1024, (uint32_t)(p - bank), 0, 0);
    arc_size = (uint32_t)(p - arc) + 100;
    *a = Contain(arc, arc_size, 300);
    *b = Contain(str, str_size, 8192);
    return 1;
}
uint8_t* TestAllocate(uint32_t size);
uint8_t* TestAllocate(uint32_t size) { uint8_t* p = aligned_alloc(16, (size + 15u) & ~15u); memset(p, 0, size); return p; }
int TestLoad(const void* b, uint32_t size, uint32_t* id);
int TestLoad(const void* b, uint32_t size, uint32_t* id) { voice_loads++; voice_bank = b; voice_size = size; *id = 1; return 1; }

static int hushed; /* times the stock lines were stopped */
static float hushed_at;
int TestAction(uint32_t event, int action, uint64_t object, int32_t fade, int curve, uint32_t playing);
int TestAction(uint32_t event, int action, uint64_t object, int32_t fade, int curve, uint32_t playing)
{
    CHECK((event == 0x06121EB5u || event == 0x06121EB6u || event == 0x589E1C81u || event == 0x589E1C82u) && action == 0 && object == ~0ull && fade == 0 && playing == 0);
    hushed++;
    hushed_at = now_s;
    return 1;
}

static void CheckBank(void)
{
    const uint8_t* p = voice_bank, * end = voice_bank + voice_size, * didx = NULL, * data = NULL, * hirc = NULL;
    CHECK(((uintptr_t)p & 15) == 0 && !memcmp(p, "BKHD", 4) && p[8] == 0xA0 && p[47] == 0xC7);
    while (p < end)
    {
        if (!memcmp(p, "DIDX", 4)) didx = p;
        if (!memcmp(p, "DATA", 4)) data = p;
        if (!memcmp(p, "HIRC", 4)) hirc = p;
        p += 8 + R32(p + 4);
    }
    CHECK(p == end && didx != NULL && data != NULL && hirc != NULL && R32(didx + 4) == 12 * VOICES && ((data + 8 - voice_bank) & 15) == 0);
    for (int i = 0; i < VOICES; i++)
    {
        const uint8_t* row = didx + 8 + 12 * i, * o = hirc + 12 + 58 * i;
        CHECK(i == 0 || R32(row) > R32(row - 12));
        int c = 0, wrong = 0;
        while (clip_ids[c] != R32(row)) c++;
        CHECK(R32(row + 8) == clip_sizes[c] && R32(row + 4) % 16 == 0);
        for (uint32_t k = 0; k < clip_sizes[c]; k++) wrong += data[8 + R32(row + 4) + k] != ClipByte(c, k);
        CHECK(wrong == 0);
        CHECK(o[13] == 0 && R32(o + 14) == clip_ids[i] && R32(o + 22) == clip_sizes[i] && o[26] == 1 && R32(o + 18) == 0x77);
    }
    CHECK(R32(hirc + 12 + 58 * VOICES + 13) == 0x6EBB0A06u && R32(hirc + 12 + 58 * VOICES + 53 + 13) == 0x069E69C4u);
}
static int Moment(uint32_t event) /* 0 reports in, 1 answers, 2 drops, 3 after the hit, 4 leaves, 5 is back */
{
    typedef enum { SAY_ARRIVE, SAY_ANSWER, SAY_DROP, SAY_HIT, SAY_LEAVE, SAY_BACK } M;
    enum { AT_TERMINIDS = 1, AT_AUTOMATONS = 2, AT_ILLUMINATE = 4, ONLY_BOMBS = 8, NOT_GUNS = 16 };
    typedef struct Line { uint32_t event; float seconds; M moment; int needs; const char* words; } Line;
#include "lines.h"
    for (size_t i = 0; i < sizeof kLines / sizeof kLines[0]; i++) if (kLines[i].event == event) return (int)kLines[i].moment;
    CHECK(!"a line of his");
    return -1;
}

int main(void)
{
    static const float column[3] = {0.0f, 1.0f, -1.0f}; /* middle, right, left */
    mod_object.hf = &api;
    game = calloc(1, 0x3800000);
    history = calloc(1, sizeof(HfPlayerHistory));
    user_object = calloc(1, sizeof(HfLocalUser));
    api.version = 20; api.size = sizeof api;
    api.log = Log; api.last_log = LastLog; api.on = On; api.subscribe = Subscribe; api.on_game_thread = OnThread; api.add_damage = AddDamage;
    api.add_explosion = AddBlast; api.add_projectile = AddShot; api.add_stratagem = AddStrat; api.add_stratagem_category = AddCategory;
    api.damage_row = DamageRow; api.explosion_row = BlastRow; api.projectile_row = ShotRow; api.stratagem_row = StratRow; api.resource_hash = Hash;
    api.load_package = Load; api.session = Session; api.send = Send; api.read = Read; api.module_base = Base; api.spawn_projectile = Shoot;
    api.spawn_explosion = Blast; api.function = Function; api.hook_function = Hook; api.global = Global;
    MakeExe();
    api.hook_ex = HookAt; api.code_matches = CodeMatches; api.write = Write; api.share_set = ShareSet; api.share_get = ShareGet;
    api.game_state = GameState;
    static void* gui_api[3] = {NULL, NULL, gui};
    gui[125] = (void*)(exe_image + 0x20);
    void** gui_at = gui_api;
    memcpy(game + 0x3326308, &gui_at, 8);
    *(uint32_t*)(game + 0x4148) = 0x0DEF;
    eagle_rearm.type = HF_STRATAGEM_EAGLE_REARM; eagle_rearm.delivery = 7; eagle_rearm.cooldown = 150.0f; eagle_rearm.uses = 0xFFFFFFFFu;
    *(void**)(game + 0x37CB600 + HF_STRATAGEM_EAGLE_REARM * 8) = &eagle_rearm;
    eagle_airstrike.type = HF_STRATAGEM_EAGLE_AIRSTRIKE; eagle_airstrike.delivery = 0; eagle_airstrike.origin_type = 3; eagle_airstrike.linked_type = HF_STRATAGEM_EAGLE_REARM;
    eagle_payload[0] = jet[0]; eagle_airstrike.payload = (uint64_t)(uintptr_t)eagle_payload; eagle_airstrike.payload_count = 1;
    *(void**)(game + 0x37CB600 + HF_STRATAGEM_EAGLE_AIRSTRIKE * 8) = &eagle_airstrike;
    ((HfLocalUser*)user_object)->peer = 1234;
    ((HfPlayerHistory*)history)->count = 1;
    *(uint64_t*)history = 1234;
    world_table[0x278 / 8] = (uintptr_t)Create; world_table[0x338 / 8] = (uintptr_t)Link;
    motion.count = 2; motion.descriptors = descriptors; motion.positions = position;
    *(uint32_t*)(descriptor[0] + 8) = 77; descriptor[0][0x14] = 1; *(uint32_t*)(descriptor[1] + 8) = 78; descriptor[1][0x14] = 1;
    ((float*)position)[0] = 100.0f; ((float*)position)[1] = 50.0f; ((float*)position)[2] = 10.0f;
    game_clock.now = 5000000;
    wwise.post = (void*)Post; wwise.unit_source = (void*)Source; wwise.source_object = (void*)SourceObject;
    game_object.wwise_world = game;
    pool[0x28] = 1;

    voice_missing = getenv("NO_VOICE") != NULL; /* the live game's voices are not there: all else goes on */
    char settings[400];
    snprintf(settings, sizeof settings, "%s/.settings.txt", getenv("LOCALAPPDATA"));
    FILE* file = fopen(settings, "w"); /* the player's: one good line among some that are not */
    fputs("\xEF\xBB\xBF# a comment\r\n# strafing_run.length=100\r\n smoke_call.call_in = 17 \r\ngas_call.bombs=999\r\n200kg_call.bombs=\r\nnonsense\r\n", file);
    fclose(file);
    menu_there = 1;
    no_activate = getenv("NO_ACTIVATE") != NULL; /* the hook that keeps a jet from being sent is not in: they must stay orbitals */
    api.mod_folder = ModFolder;
    CHECK(hellforge_mod_init(&api, MOD) == 0);
    CHECK(CallIn(STRIKE_SMOKE) == 17.0f && CallIn(STRIKE_GAS) == g_strikes[STRIKE_GAS].call_in); /* from the player's file */
    for (int i = 0; i < g_group_count; i++) for (int k = 0; k < g_groups[i].count; k++) g_groups[i].f[k].value = g_groups[i].f[k].base; /* the rest is checked with the mod's own */
    damage[13].standard_damage = 1500; damage[13].durable_damage = 1400; /* the Eagle 500kg's, as copied */
    /* the W.A.S.P.'s row as it is known: that is what lets the live sounds be written */
    *(uint64_t*)((uint8_t*)&blast[4] + 0x38) = 0x74CEB90B77ECB16Cull;
    *(uint64_t*)((uint8_t*)&shot[STRIKE_MISSILES] + 0x60) = 7;
    rows_ready(MOD, HF_EVENT_PROJECTILES_READY, NULL);
    CHECK(*(uint32_t*)((uint8_t*)&blast[3] + 0x40) == SOUND_BOMB_BLAST && *(uint32_t*)((uint8_t*)&blast[4] + 0x40) == SOUND_MISSILE_BLAST
          && *(uint32_t*)((uint8_t*)&blast[5] + 0x40) == SOUND_ROUND_BLAST && *(uint64_t*)((uint8_t*)&blast[5] + 0x38) == ROUND_BLAST
          && *(uint64_t*)((uint8_t*)&blast[4] + 0x38) == 0x74CEB90B77ECB16Cull && *(uint32_t*)((uint8_t*)&blast[1] + 0x40) == 0);
    CHECK(*(uint64_t*)((uint8_t*)&shot[STRIKE_MISSILES] + 0x60) == MISSILE_TRAIL && blast[3].outer_radius == 16.0f && damage[6].standard_damage == 1500 && damage[9].armor_penetration[3] == 0);
    CHECK(damage[2].standard_damage == 10000 && damage[2].armor_penetration[1] == 9 && damage[4].status_1_type == HF_STATUS_FIRE);
    CHECK(shot[0].velocity == 500.0f && shot[1].velocity == 1000.0f && shot[0].expiry_explosion == 0 && EXPLOSION_FIRE(&blast[2]) == 4);
    SLOTS = 3;
    SLOT_TYPE(0) = 30; SLOT_USES(0) = 4;
    SLOT_TYPE(1) = g_strikes[0].type; SLOT_USES(1) = g_strikes[0].uses;
    SLOT_TYPE(2) = g_strikes[1].type; SLOT_USES(2) = g_strikes[1].uses;
    HfWeaponEvent holds = {{sizeof holds, HF_ON_WEAPON, 0}, .avatar = 77};
    listeners[HF_ON_WEAPON](MOD, &holds.info, NULL);
    Run(0.5f);
    CHECK(hooked_at == 0 && gui[125] == (void*)(exe_image + 0x20)); /* the game's code cannot be read yet, and HellForge's texts are not in */
    decoded = 1;
    gui[125] = (void*)TextOfId; /* HellForge's own lookup is in, which is outside the exe */
    Run(0.5f);
    CHECK(hooked_at == 3);
    CHECK(Now(GroupAt(STRIKE_MISSILES, NULL), "outer_radius") == 9.0f && Now(GroupAt(STRIKE_STRAFE, "strafing_run"), "length") == 80.0f);
    CHECK(strat[0].call_in_time == 10.0f && strat[1].call_in_time == 11.0f && strat[STRIKE_COUNT].delivery == 7 && strat[STRIKE_COUNT].type == REARM && strat[STRIKE_COUNT].cooldown == (SHIP_UPGRADES ? 240.0f : 300.0f));
    CHECK(SLOTS == 3);
    SLOT_USES(1)--; /* aboard the ship: no Rearm is offered, whatever the slots say */
    Run(1);
    CHECK(SLOTS == 3);
    SLOT_USES(1)++;

    CHECK(voice_loads == !voice_missing && n_said == 0);
    if (!voice_missing) CheckBank();
    char folder[64];
    CHECK(VoiceLibrary("\t\t\"path\"\t\t\"D:\\\\Games\\\\Steam\"\n", folder, sizeof folder) == 1 && !strcmp(folder, "D:\\Games\\Steam"));
    CHECK(!VoiceLibrary("\t\t\"label\"\t\t\"\"\n", folder, sizeof folder) && !VoiceLibrary("\t\"path\"\t\"cut", folder, sizeof folder) && !VoiceLibrary("\"path\" \"D:\\\\0123456789\"", folder, 8));
    HfPlayerEvent down = {{sizeof down, HF_ON_PLAYER_SPAWN, 0}, .local = 1};
    state = HF_STATE_SHIP; /* walking about the ship is no landing */
    listeners[HF_ON_PLAYER_SPAWN](MOD, &down.info, NULL);
    Run(8);
    CHECK(n_said == 0);
    state = HF_STATE_MISSION;
    listeners[HF_ON_PLAYER_SPAWN](MOD, &down.info, NULL);
    Run(5);
    CHECK(n_said == 0);
    Run(8);
    CHECK(n_said == !voice_missing && (voice_missing || Moment(said[0].event) == 0));

    puts("-- napalm: 25 bombs in three columns, the aircraft from behind the thrower");
    float began = now_s;
    CHECK(hushed > 0 && now_s - hushed_at < 0.1f); /* a Buzzard strike is aboard and no smoke strike of the game's: kept quiet all along */
    uint32_t carried = SLOT_TYPE(0);
    SLOT_TYPE(0) = HF_STRATAGEM_ORBITAL_SMOKE_STRIKE; /* her line has its place then */
    hushed = 0;
    CHECK(!strcmp(Subtitle(0), " ") && !strcmp(Subtitle(1), "{0.00->0.01} "));
    Run(1);
    CHECK(hushed == 0);
    CHECK(!strcmp(Subtitle(0), "Launching smokescreen.") && !strcmp(Subtitle(1), "{0.00->1.20} Deploying smokescreen."));
    SLOT_TYPE(0) = carried;
    began = now_s;
    waiting = 3;
    most_y = -1e9f; least_y = 1e9f;
    Throw(STRIKE_NAPALM, 100.0f, 110.0f, 810.0f);
    Run(22);
    CHECK(least_y < 50.0f - 700.0f && most_y > 110.0f + 900.0f); /* he stands at 100 50 and throws along +y */
    printf("  drawn bombs at their blast: %d of 25\n", landed_drawn);
    CHECK(shots == 25 && landed_drawn == 25);
    for (int i = 0; i < shots; i++)
    {
        CHECK(fabsf(landing[i].p[1] - (113.0f + 2.4f * (float)i)) < 1.6f && fabsf(landing[i].p[0] - (100.0f + 14.0f * column[i % 3])) < 1.6f);
        CHECK(fabsf(landing[i].p[2] - 10.0f) < 0.1f && fabsf(landing[i].at_s - began - (10.05f - 0.55f + 0.0625f * (float)i)) < 0.08f);
    }
    CHECK(SLOTS == 4 && SLOT_TYPE(3) == REARM && SLOT_USES(3) == 0xFFFFFFFFu && SLOT_END(3) == 0);
    CHECK(incoming == 1 && stops == 25 && units == 29 && destroyed == 29 && playing == 0 && glows == 4 && linked == 4); /* the aircraft, two guns, 25 bombs and the unit their sound comes from */

    puts("-- mini-nuke: down on the beacon, then its blast as the countdown ends");
    began = now_s;
    landed_drawn = 0;
    Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
    Run(16);
    CHECK(shots == 26 && fabsf(landing[25].p[0] - 60.0f) < 1.0f && fabsf(landing[25].p[1] - 50.0f) < 1.0f && blasts == 1 && landed_drawn == 1);
    CHECK(fabsf(nuke_at - began - 9.05f) < 0.1f);
    CHECK(units == 35 && destroyed == 35 && posts == 32 && falls == 1 && landings == 1 && playing == 0);
    /* the aircraft, two guns, the falling bomb, the one in the ground and the one its sounds come from */

    /* the first call is answered, and each has a line as its bombs leave, 1 s before the first does */
    /* (one later call in three is answered too, so a line more may come before the last) */
    CHECK(voice_missing || ((n_said == 4 || (n_said == 5 && Moment(said[3].event) == 1)) && Moment(said[1].event) == 1 && Moment(said[2].event) == 2 && Moment(said[n_said - 1].event) == 2));
    const float drops = said[n_said > 0 ? n_said - 1 : 0].at - began - (9.05f - 2.07f - 1.0f);
    CHECK(voice_missing || fabsf(drops) < 0.1f || (n_said == 5 && drops > 0 && drops < 1.0f)); /* he lets his answer end first */

    puts("-- the last strike used: it rearms by itself");
    while (SLOT_USES(1) > 0) { Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f); Run(16); }
    while (SLOT_USES(2) > 0) { Throw(STRIKE_NAPALM, 100.0f, 90.0f, 10.0f); Run(21); }
    Run(3);
    uint64_t end = SLOT_END(1);
    CHECK(end > game_clock.now + 200000000ull && SLOT_END(2) == end && SLOT_END(3) == end && SLOT_END(0) == 0);
    CHECK(voice_missing || (Moment(said[n_said - 1].event) == 4 && Moment(said[n_said - 2].event) == 2)); /* he drops, then leaves */
    if (end < game_clock.now) return 1;
    Run((float)(end - game_clock.now) / 1e6f + 1.0f);
    CHECK(SLOTS == 3 && SLOT_USES(1) == g_strikes[0].uses && SLOT_USES(2) == g_strikes[1].uses && SLOT_END(1) == 0);
    CHECK(voice_missing || Moment(said[n_said - 1].event) == 5);

    puts("-- called early");
    int before = blasts;
    Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
    Run(16);
    CHECK(blasts == before + 1 && SLOTS == 4);
    SLOT_END(3) = game_clock.now + 300000000ull;
    Run(1);
    CHECK(SLOT_END(2) > game_clock.now + 200000000ull);

    puts("-- joined: the call goes to the others, and no bomb is fired here");
    role = HF_SESSION_JOINER;
    before = shots;
    int blasts_before = blasts;
    Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
    Run(16);
    CHECK(sent == 1 && shots == before && last_sent.hx < -0.99f);
    HfExplosionEvent hit = {{sizeof hit, HF_ON_EXPLOSION, 0}};
    hit.type = g_strikes[STRIKE_NUKE].impact;
    listeners[HF_ON_EXPLOSION](MOD, &hit.info, NULL); /* the host's bomb lands in this world too; Blast() refuses a joiner */
    Run(4);
    CHECK(blasts == blasts_before);
    puts("-- host: the joined player's call arrives");
    role = HF_SESSION_HOST;
    HfMessageEvent m = {{sizeof m, HF_ON_MESSAGE, 0}, 5, sizeof(Call), {0}};
    memcpy(m.data, &last_sent, sizeof last_sent);
    listeners[HF_ON_MESSAGE](MOD, &m.info, NULL);
    Run(16);
    CHECK(shots == before + 1 && blasts == blasts_before + 1);
    m.data[0] = 9;
    listeners[HF_ON_MESSAGE](MOD, &m.info, NULL);
    CHECK(shots == before + 1);

    puts("-- thrown at his own feet: in time, along the last throw's way");
    before = shots;
    began = now_s;
    Throw(STRIKE_NUKE, 100.2f, 50.0f, 10.0f);
    Run(16);
    CHECK(shots == before + 1 && fabsf(landing[before].p[0] - 100.2f) < 1.0f && fabsf(landing[before].p[1] - 50.0f) < 1.0f && fabsf(nuke_at - began - 9.05f) < 0.1f);

    puts("-- the use is not seen, and nobody is found near the beacon: late, but it comes");
    before = shots;
    missed = hidden = 1;
    most_y = -1e9f; least_y = 1e9f;
    Throw(STRIKE_NUKE, 100.0f, 80.0f, 10.0f);
    Run(27);
    CHECK(shots == before + 1 && fabsf(landing[before].p[1] - 80.0f) < 1.0f && least_y < -900.0f);
    missed = hidden = 0;

    puts("-- 200kg: 25 bombs from the beacon on, each drawn to its blast");
    before = shots;
    landed_drawn = 0;
    int units_before = units, gone_before = destroyed;
    began = now_s;
    Throw(STRIKE_BOMBS, 100.0f, 110.0f, 10.0f);
    Run(24);
    printf("  drawn bombs at their blast: %d of 25\n", landed_drawn);
    CHECK(shots == before + 25 && landed_drawn == 25 && coming_in == 0 && playing == 0 && units - units_before == destroyed - gone_before);
    CHECK(fabsf(landing[before].p[0] - 100.0f) < 1.6f && landing[before].p[1] > 110.0f && landing[before].p[1] < 115.0f); /* the first, just past the beacon */
    for (int i = 0; i < 25; i++)
    {
        const float* p = landing[before + i].p;
        CHECK(fabsf(p[0] - 100.0f - 18.0f * column[i % 3]) < 1.6f && fabsf(p[1] - 113.0f - 3.75f * (float)i) < 1.6f && fabsf(landing[before + i].at_s - began - (10.05f - 0.55f + 0.0625f * (float)i)) < 0.08f);
    }

    static const struct { StrikeId strike; int bombs; float row, side, land, step; const char* name; } carpets[] = {
        {STRIKE_SMOKE, 12, 4.5f, 21.0f, -0.55f, 0.13f, "smoke"}, {STRIKE_GAS, 12, 4.5f, 21.0f, -0.55f, 0.13f, "gas"}, {STRIKE_500KG, 6, 13.5f, 27.0f, -0.8f, 0.25f, "500kg"}};
    for (int c = 0; c < 3; c++)
    {
        printf("-- %s: %d bombs from the beacon on, each drawn to its blast\n", carpets[c].name, carpets[c].bombs);
        before = shots;
        landed_drawn = 0;
        units_before = units; gone_before = destroyed;
        bigs = 0;
        began = now_s;
        Throw(carpets[c].strike, 100.0f, 110.0f, 10.0f);
        Run(26);
        CHECK(shots == before + carpets[c].bombs && landed_drawn == carpets[c].bombs && coming_in == 0 && playing == 0 && units - units_before == destroyed - gone_before);
        for (int i = 0; i < carpets[c].bombs; i++)
        {
            const float* p = landing[before + i].p, due = 10.05f + carpets[c].land + carpets[c].step * (float)i;
            CHECK(fabsf(p[0] - 100.0f - carpets[c].side * column[i % 3]) < 1.6f && fabsf(p[1] - 113.0f - carpets[c].row * (float)i) < 1.6f && fabsf(landing[before + i].at_s - began - due) < 0.08f);
            if (carpets[c].strike == STRIKE_500KG) CHECK(bigs == 6 && fabsf(big_at[i] - began - due - 0.8f) < 0.1f); /* the first as the countdown ends */
        }
    }

    puts("-- pursuit missiles: 12 cases burst in a line, 4 missiles each, and each enemy is hit by its share");
    before = shots;
    enemies = 4;
    n_hits = opens = 0;
    lowest = 1e9f;
    began = now_s;
    Throw(STRIKE_MISSILES, 100.0f, 90.0f, 10.0f);
    Run(24);
    CHECK(shots == before + 48 && n_hits == 48 && units == destroyed && smokes == 12 && opens == 12 && coming_in == 0 && playing == 0);
    CHECK(fabsf(opened[0] - shot_time[before]) < 0.05f && fabsf(opened[0] - flyby_at - 6.7f - 1.35f) < 0.12f); /* the launch is heard as it leaves */
    for (int i = 0; i < 48; i++)
    {
        const float* p = shot_from[before + i];
        CHECK(fabsf(shot_time[before + i] - opened[0] - 0.22f * (float)(i / 4)) < 0.05f && fabsf(p[0] - 100.0f) < 1.5f && fabsf(p[1] - 93.0f - 24.2f * (float)(i / 4)) < 1.5f);
        CHECK(shot_dir[before + i][2] < -0.7f);
    }
    int share[4] = {0};
    for (int i = 0; i < n_hits; i++) for (int k = 0; k < 4; k++) share[k] += hypotf(hits[i][0] - enemy_at[k][0], hits[i][1] - enemy_at[k][1]) < 2.5f;
    printf("  first burst %.2f s after the use, hits from %.2f s to %.2f s after it, on the four enemies: %d %d %d %d; lowest far from its end: %.0f m\n", (double)(opened[0] - began),
           (double)(hit_time[0] - opened[0]), (double)(hit_time[47] - opened[0]), share[0], share[1], share[2], share[3], (double)(lowest - 10.0f));
    for (int k = 0; k < 4; k++) CHECK(share[k] >= 9);
    CHECK(lowest > 25.0f);

    puts("-- pursuit missiles with nobody there: they fly on and come down in a line past the beacon, winding their way");
    int smokes_before = smokes;
    n_hits = enemies = 0;
    lowest = 1e9f;
    Throw(STRIKE_MISSILES, 100.0f, 90.0f, 10.0f);
    Run(24);
    printf("  the first at %.0f m ahead, from %.2f s to %.2f s; lowest far from its end: %.0f m\n", (double)(hits[0][1] - 90.0f), (double)(hit_time[0] - opened[0]),
           (double)(hit_time[47] - opened[0]), (double)(lowest - 10.0f));
    CHECK(n_hits == 48 && lowest > 25.0f && smokes == smokes_before + 12); /* every call has the same look */
    for (int i = 0; i < n_hits; i++) CHECK(fabsf(hits[i][0] - 100.0f) < 20.0f && hits[i][1] > 90.0f + 40.0f && hits[i][1] < 90.0f + 270.0f + 80.0f);
    float least = 1e9f, first = 1e9f, last = 0.0f;
    for (int i = 0; i < 48; i++) /* none goes straight: how far each strays from the line between its start and its end */
    {
        const uint32_t slot = (POOL_COUNT - 48 + (uint32_t)i) & 0x7FF;
        const int n = tracked[slot];
        const float* a = track[slot][0], * b = track[slot][n - 1];
        float strays = 0.0f;
        for (int k = 0; k < n; k++)
        {
            const float part = ((track[slot][k][0] - a[0]) * (b[0] - a[0]) + (track[slot][k][1] - a[1]) * (b[1] - a[1]) + (track[slot][k][2] - a[2]) * (b[2] - a[2]))
                               / ((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
            float off = 0.0f;
            for (int m = 0; m < 3; m++) { const float d = track[slot][k][m] - a[m] - part * (b[m] - a[m]); off += d * d; }
            strays = fmaxf(strays, sqrtf(off));
        }
        least = fminf(least, strays);
        const float on = b[1] - 93.0f - 24.2f * (float)(i / 4); /* past its own burst */
        CHECK(on > 40.0f && on < 80.0f);
        first = fminf(first, b[1] - 90.0f); last = fmaxf(last, b[1] - 90.0f);
    }
    printf("  they land from %.0f m to %.0f m past the beacon, each strays %.0f m or more from a straight line\n", (double)first, (double)last, (double)least);
    CHECK(least > 6.0f);

    puts("-- enemies that are gone after a hit: he has something to say about it, one time in three or so");
    int hits_said = 0, lines_before = n_said;
    for (int i = 0; i < 36; i++)
    {
        enemies = 3;
        Throw(STRIKE_NUKE, 105.0f, 65.0f, 12.0f); /* beside the first of them */
        Run(8.8f);
        enemies = 0;
        Run(14);
    }
    for (int i = lines_before; i < n_said; i++)
    {
        int m = Moment(said[i % 256].event);
        CHECK(m >= 1 && m <= 5);
        hits_said += m == 3;
    }
    CHECK(voice_missing || (hits_said >= 3 && hits_said <= 24 && n_said - lines_before >= 36 + hits_said));

    puts("-- strafing run: the rounds leave the guns, sweep over the beacon, and the nose points at them");
    before = shots;
    began = now_s;
    Throw(STRIKE_STRAFE, 100.0f, 90.0f, 10.0f);
    Run(26);
    int fired = shots - before;
    printf("  %d rounds from %.2f s to %.2f s after the use\n", fired, (double)(shot_time[before] - began), (double)(shot_time[shots - 1] - began));
    CHECK(fired == g_strikes[STRIKE_STRAFE].rounds && units == destroyed && playing == 0);
    CHECK(fabsf(shot_time[before] - flyby_at - 7.1f) < 0.12f && fabsf(shot_time[shots - 1] - shot_time[before] - 0.98f) < 0.05f); /* as the guns are heard */
    for (int i = before; i < shots; i++)
    {
        const float along = 90.0f + 3.0f + 80.0f * (float)(i - before) / (float)fired;
        CHECK(fabsf(landing[i].p[0] - 100.0f) < 4.0f && fabsf(landing[i].p[1] - along) < 2.5f);
        Call c = {.strike = STRIKE_STRAFE, .beacon = {100.0f, 90.0f, 10.0f}, .hx = 0.0f, .hy = 1.0f, .length = 80.0f, .duration = 1.0f};
        Flight f;
        FlightAt(&c, g_strikes[STRIKE_STRAFE].release + g_strikes[STRIKE_STRAFE].release_step * (float)(i - before), &f);
        float dot = 0.0f;
        for (int k = 0; k < 3; k++) dot += f.forward[k] * shot_dir[i][k];
        CHECK(dot > 0.999f); /* within 2.6 degrees of where the guns are fixed */
    }
    printf("  they come down from %.1f m to %.1f m past the beacon\n", (double)(landing[before].p[1] - 90.0f), (double)(landing[shots - 1].p[1] - 90.0f));
    static const float runs[][2] = {{80, 1}, {20, 0.5f}, {20, 1}, {20, 3}, {80, 0.5f}, {80, 2}, {80, 3}, {160, 2}, {300, 0.5f}, {300, 1}, {300, 3}};
    for (size_t i = 0; i < sizeof runs / sizeof runs[0]; i++)
    {
        Call c = {.strike = STRIKE_STRAFE, .hx = 0.0f, .hy = 1.0f, .length = runs[i][0], .duration = runs[i][1]};
        Flight a, b;
        float lowest = 1e9f;
        FlightAt(&c, -11.0f, &a);
        for (float t = -11.0f; t < 14.0f; t += 1.0f / 60.0f, a = b) /* it never jumps, and never flies into the ground */
        {
            FlightAt(&c, t, &b);
            for (int k = 0; k < 3; k++) CHECK(fabsf(b.at[k] - a.at[k]) < 2.0f && fabsf(b.forward[k] - a.forward[k]) < 0.05f);
            if (b.at[2] < lowest) lowest = b.at[2];
        }
        printf("  %.0f m in %.1f s: lowest at %.0f m, above the beacon at %.2f s\n", (double)c.length, (double)c.duration, (double)lowest, (double)OverAt(&c));
        CHECK(lowest > 50.0f);
    }

    puts("-- the menu: the run's length and duration are the next call's, on the strike's page, and go to the other players");
    CHECK(g_group_count == 16);
    int run = GroupAt(STRIKE_STRAFE, "strafing_run");
    CHECK(g_groups[run].count == 2 && g_groups[run].f[0].value == 80.0f && g_groups[run].f[1].base == 1.0f && g_groups[run].used[0] == 80.0f);
    CHECK(!strcmp(g_groups[GroupAt(STRIKE_STRAFE, "round_blast")].title, "Round burst"));
    CHECK(!Edit(run, "length", 1000, NULL, 0) && !Edit(run, "duration", 0.1, NULL, 0)); /* too far, too short */
    CHECK(Edit(run, "length", 80, "duration", 1));
    CHECK(g_groups[run].f[0].value == 80.0f && g_groups[run].f[1].value == 1.0f);
    for (size_t i = 0; i < sizeof runs / sizeof runs[0]; i++)
    {
        const float length = runs[i][0], duration = runs[i][1];
        CHECK(Edit(run, "duration", (double)duration, "length", (double)length));
        role = i % 2 == 0 ? HF_SESSION_HOST : HF_SESSION_SOLO;
        before = shots;
        Throw(STRIKE_STRAFE, 100.0f, 90.0f, 10.0f);
        Run(27);
        fired = shots - before;
        CHECK(fired == (int)(duration * 50.0f + 0.5f) && units == destroyed && playing == 0 && g_groups[run].used[0] == length && g_groups[run].used[1] == duration);
        CHECK(fabsf(shot_time[shots - 1] - shot_time[before] - duration + 0.02f) < 0.05f);
        CHECK(role != HF_SESSION_HOST || (last_sent.length == length && last_sent.duration == duration));
        float steepest = 0.0f;
        for (int k = before; k < shots; k++)
        {
            const float along = 93.0f + length * (float)(k - before) / (float)fired;
            CHECK(fabsf(landing[k].p[0] - 100.0f) < 4.0f && fabsf(landing[k].p[1] - along) < 2.6f);
            steepest = fminf(steepest, shot_dir[k][2]);
        }
        printf("  %.0f m in %.1f s: %d rounds, from %.1f m to %.1f m, steepest %.0f degrees\n", (double)length, (double)duration, fired, (double)(landing[before].p[1] - 90.0f),
               (double)(landing[shots - 1].p[1] - 90.0f), (double)(-asinf(steepest) * 57.3f));
        CHECK(steepest > -0.71f); /* 45 degrees */
    }

    puts("-- another player's run is flown as they set it, and one that makes no sense is not");
    role = HF_SESSION_HOST;
    CHECK(Edit(run, "duration", 1, "length", 80));
    Call theirs = {.strike = STRIKE_STRAFE, .beacon = {100.0f, 90.0f, 10.0f}, .hy = 1.0f, .clock = -8.0f, .length = 200.0f, .duration = 2.0f};
    HfMessageEvent run_call = {{sizeof run_call, HF_ON_MESSAGE, 0}, 5, sizeof(Call), {0}};
    for (int i = 0; i < 4; i++)
    {
        Call c = theirs;
        if (i == 1) c.length = 1e9f;
        if (i == 2) c.duration = 0.0f;
        if (i == 3) c.length = NAN;
        before = shots;
        memcpy(run_call.data, &c, sizeof c);
        listeners[HF_ON_MESSAGE](MOD, &run_call.info, NULL);
        Run(26);
        CHECK(shots == before + (i == 0 ? 100 : 0));
        if (i == 0) CHECK(landing[shots - 1].p[1] > 90.0f + 190.0f);
    }

    puts("-- the menu: an explosion changes at once; a joined player has the host's, and their own again after");
    int big = GroupAt(STRIKE_500KG, NULL), nuke = GroupAt(STRIKE_NUKE, NULL);
    int gas = GroupAt(STRIKE_GAS, NULL);
    HfExplosionSettings* nuke_row = (HfExplosionSettings*)BlastRow(g_strikes[STRIKE_NUKE].blast), * big_row = (HfExplosionSettings*)BlastRow(g_strikes[STRIKE_500KG].blast);
    CHECK(g_groups[nuke].f[0].base == 10000.0f && g_groups[nuke].f[1].base == 17.0f && g_groups[gas].count == 3);
    CHECK(g_groups[nuke].used[0] == 10000.0f && g_groups[nuke].used[3] == 45.0f && damage[13].standard_damage == 1500 && damage[13].durable_damage == 1400);
    CHECK(Edit(nuke, "inner_radius", 30, NULL, 0)); /* past the outer one: held to it */
    Run(1);
    CHECK(nuke_row->inner_radius == 25.0f && g_groups[nuke].used[1] == 25.0f);
    CHECK(Edit(nuke, "inner_radius", 30, "outer_radius", 40) && Edit(big, "damage", 200, NULL, 0) && Edit(gas, "outer_radius", 20, NULL, 0));
    Run(1);
    CHECK(nuke_row->inner_radius == 30.0f && nuke_row->outer_radius == 40.0f && nuke_row->shockwave_radius == 45.0f && damage[2].standard_damage == 10000);
    CHECK(damage[13].standard_damage == 3000 && damage[13].durable_damage == 2800 && big_row->outer_radius == 25.0f && g_groups[nuke].used[1] == 30.0f);
    CHECK(table[STRIKE_NUKE].v[1] == 30.0f && table[STRIKE_500KG].v[0] == 200.0f && table[STRIKE_GAS].v[1] == 20.0f && !table[STRIKE_SMOKE].on);
    int sets = table[STRIKE_NUKE].sets;
    Run(5);
    CHECK(table[STRIKE_NUKE].sets == sets); /* once, not over and over */
    role = HF_SESSION_JOINER;
    table[STRIKE_NUKE].v[0] = 500.0f; table[STRIKE_NUKE].v[1] = 5.0f;
    table[STRIKE_500KG].v[1] = NAN; /* what makes no sense is left out */
    Run(1);
    CHECK(damage[2].standard_damage == 500 && nuke_row->inner_radius == 5.0f && g_groups[nuke].used[0] == 500.0f && damage[13].standard_damage == 3000 && big_row->inner_radius == 10.0f);
    role = HF_SESSION_SOLO;
    Run(1);
    CHECK(damage[2].standard_damage == 10000 && nuke_row->inner_radius == 30.0f);
    rows_ready(MOD, HF_EVENT_PROJECTILES_READY, NULL); /* the rows are written anew: the player's numbers stay */
    Run(1);
    CHECK(nuke_row->inner_radius == 30.0f && damage[13].standard_damage == 3000);

    puts("-- the number of bombs and the call-in time are the thrower's");
    {
        int five = GroupAt(STRIKE_500KG, NULL) , calls = 0, boom = 0, missiles = 0;
        for (int i = 0; i < g_group_count; i++)
        {
            if (g_groups[i].blast || g_groups[i].strike != STRIKE_500KG) continue;
            calls = i;
        }
        for (int i = 0; i < g_group_count; i++) if (!g_groups[i].blast && g_groups[i].strike == STRIKE_MISSILES) missiles = i;
        (void)five; (void)boom;
        CHECK(Edit(calls, "bombs", 3, "call_in", 20) && !Edit(calls, "bombs", 51, NULL, 0) && !Edit(missiles, "bombs", 17, NULL, 0));
        CHECK(Edit(calls, "bombs", 3, "call_in", 20));
        Call mine = {.strike = STRIKE_500KG};
        SettingsCall(&mine);
        CHECK(mine.bombs == 3 && CallIn(STRIKE_500KG) == 20.0f && CallIn(STRIKE_NUKE) == 10.0f && SettingsSound(&mine));
        CHECK(((HfStratagemSettings*)StratRow(g_strikes[STRIKE_500KG].type))->call_in_time == 20.0f);
        mine.bombs = 0; CHECK(!SettingsSound(&mine));
        mine.bombs = 51; CHECK(!SettingsSound(&mine));
        mine.strike = STRIKE_MISSILES; mine.bombs = 17; CHECK(!SettingsSound(&mine));
        /* thrown with them: three bombs after a countdown of 20 s, then fifty, and the most missiles after the least call-in */
        static const struct { StrikeId strike; int number, seconds, shots; } thrown[] = {{STRIKE_500KG, 3, 20, 3}, {STRIKE_500KG, 50, 5, 50}, {STRIKE_MISSILES, 16, 5, 64}, {STRIKE_NUKE, 4, 10, 4}};
        role = HF_SESSION_SOLO;
        for (size_t i = 0; i < sizeof thrown / sizeof thrown[0]; i++)
        {
            int of = 0;
            for (int k = 0; k < g_group_count; k++) if (!g_groups[k].blast && g_groups[k].strike == (int)thrown[i].strike) of = k;
            CHECK(Edit(of, "bombs", thrown[i].number, "call_in", thrown[i].seconds));
            SLOTS = 3; SLOT_TYPE(1) = g_strikes[thrown[i].strike].type; SLOT_USES(1) = 1;
            listeners[HF_ON_WEAPON](MOD, &holds.info, NULL);
            before = shots;
            const float started = now_s;
            Throw(thrown[i].strike, 60.0f, 50.0f, 12.0f);
            Run((float)thrown[i].seconds + 40.0f);
            printf("  %s: %d asked, %d sent down, the first %.1f s after the throw\n", g_strikes[thrown[i].strike].title, thrown[i].number, shots - before,
                   shots > before ? (double)(shot_time[before] - started) : 0.0);
            CHECK(shots - before == thrown[i].shots && units == destroyed && playing == 0);
            CHECK(shot_time[before] - started > (float)thrown[i].seconds - 5.0f && shot_time[before] - started < (float)thrown[i].seconds + 2.0f);
        }
        SLOT_TYPE(1) = g_strikes[0].type;
        static const StrikeId back[] = {STRIKE_500KG, STRIKE_MISSILES, STRIKE_NUKE}; /* the mod's own numbers again */
        for (size_t i = 0; i < 3; i++)
            for (int k = 0; k < g_group_count; k++)
                if (!g_groups[k].blast && g_groups[k].strike == (int)back[i]) CHECK(Edit(k, "bombs", g_groups[k].f[0].base, "call_in", g_groups[k].f[1].base));
        Run(30);
    }

    HfStateEvent over = {{sizeof over, HF_ON_MISSION_END, 0}};
    puts("-- the mission makes countdowns 1.5 times as long, or half: the strike follows its slot, from the first call on");
    for (int i = 0; i < 2; i++)
    {
        slot_says = modifier = i == 0 ? 1.5f : 0.5f;
        listeners[HF_ON_MISSION_END](MOD, &over.info, NULL); listeners[HF_ON_WEAPON](MOD, &holds.info, NULL);
        SLOTS = 3; /* the nuke's is the second */
        SLOT_USES(1) = 1;
        blasts_before = blasts;
        began = now_s;
        Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
        Run(24);
        CHECK(blasts == blasts_before + 1 && fabsf(nuke_at - began - 9.05f * modifier) < 0.1f && units == destroyed && playing == 0);
    }

    puts("-- the slot does not have it: the first call is early, the next is right, also for another strike");
    modifier = 1.5f;
    for (int wrong = 0; wrong < 2; wrong++) /* it says nothing; it says the plain time */
    {
        slot_says = wrong ? 1.0f : 0.0f;
        listeners[HF_ON_MISSION_END](MOD, &over.info, NULL); listeners[HF_ON_WEAPON](MOD, &holds.info, NULL);
        SLOTS = 3;
        SLOT_USES(1) = 2;
        Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
        Run(24);
        began = now_s;
        SLOT_USES(1) = 1;
        Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
        Run(24);
        CHECK(fabsf(nuke_at - began - 9.05f * 1.5f) < 0.1f);
        before = shots;
        began = now_s;
        Throw(STRIKE_STRAFE, 100.0f, 90.0f, 10.0f);
        Run(26);
        CHECK(fabsf(shot_time[before] - flyby_at - 7.1f) < 0.12f && fabsf(shot_time[before] - began - 8.05f * 1.5f + 0.85f) < 0.1f);
    }

    puts("-- another player's call with a long countdown waits here too");
    blasts_before = blasts;
    began = now_s;
    Call late = {.strike = STRIKE_NUKE, .beacon = {60.0f, 50.0f, 12.0f}, .hx = 1.0f, .clock = -13.5f, .bombs = 1};
    memcpy(m.data, &late, sizeof late);
    listeners[HF_ON_MESSAGE](MOD, &m.info, NULL);
    Run(24);
    CHECK(blasts == blasts_before + 1 && fabsf(nuke_at - began - 13.5f) < 0.1f);
    modifier = 1.0f; slot_says = 0.0f;
    listeners[HF_ON_MISSION_END](MOD, &over.info, NULL); listeners[HF_ON_WEAPON](MOD, &holds.info, NULL);

    puts("-- one player's strikes share a cooldown, on whichever history the game counts it; an Eagle's and another player's are left alone");
    SLOTS = 3;
    SLOT_USES(1) = SLOT_USES(2) = 2;
    SLOT_END(0) = SLOT_END(1) = SLOT_END(2) = 0;
    Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
    CHECK(SLOT_END(1) > game_clock.now + 20000000ull && SLOT_END(2) == SLOT_END(1) && SLOT_END(0) == 0);
    Run(12);
    uint8_t* second = calloc(1, sizeof(HfPlayerHistory));
    memcpy(second, history, sizeof(HfPlayerHistory));
    *(uint64_t*)(second + 0x1C0 + 2 * 0x30 + 0x18) = *(uint64_t*)(second + 0x1C0 + 0x30 + 0x18) = 0;
    start_cooldown(second, 1234, 2, 1, 0.0f);
    CHECK(*(uint64_t*)(second + 0x1C0 + 0x30 + 0x18) == *(uint64_t*)(second + 0x1C0 + 2 * 0x30 + 0x18) && *(uint64_t*)(second + 0x1C0 + 0x30 + 0x18) > game_clock.now);
    uint64_t own = SLOT_END(1);
    start_cooldown(history, 1234, 0, 1, 0.0f); /* an Eagle's use */
    start_cooldown(history, 9999, 1, 1, 0.0f);
    CHECK(SLOT_END(1) == own && SLOT_END(2) == own);

    puts("-- anti-air near: the log says how the list shows the strikes beside an Eagle, and only when it changes");
    hud = calloc(1, 0x110 + 16 * 0x3760);
    #define SHOWN(i) (*(uint32_t*)(hud + 0x110 + (i) * 0x3760 + 0x14CC))
    SLOT_TYPE(0) = HF_STRATAGEM_EAGLE_AIRSTRIKE;
    update_hud(hud, 0.5f, 55, 1.0f);
    Run(1);
    CHECK(hud_told == 0);
    turret_near = 1;
    Run(1);
    CHECK(hud_told == 3); /* the Eagle and both strikes */
    SHOWN(1) = 9;
    Run(2);
    CHECK(hud_told == 4);
    turret_near = 0;
    Run(1);
    CHECK(hud_told == 7);
    turret_near = 1;
    Run(1);
    listeners[HF_ON_MISSION_END](MOD, &over.info, NULL); listeners[HF_ON_WEAPON](MOD, &holds.info, NULL);
    turret_near = 0;
    SLOT_TYPE(0) = 30;

    puts("-- at rest every strike is of the Eagles' kind, also on rows made anew, and without the smoke strike's line");
    static const uint64_t box[1] = {0x09F0FA5A99510465ull};
    for (int pass = 0; pass < 2; pass++)
    {
        for (int i = 0; i < STRIKE_COUNT; i++)
        {
            uint32_t line;
            memcpy(&line, (uint8_t*)&strat[i] + 0xE4, 4);
            Kind(g_strikes[i].type, no_activate ? 1 : 0);
            CHECK(line == (no_activate ? 0x11111111u : 0u) && strat[i].call_in_time == g_strikes[i].call_in);
            strat[i].delivery = 1; strat[i].origin_type = 7; strat[i].payload = (uint64_t)(uintptr_t)box; strat[i].call_in_time = 0.0f; memset((uint8_t*)&strat[i] + 0xE4, 0x11, 4);
        }
        Run(0.1f);
    }
    CHECK(activated > 20 && strat[STRIKE_COUNT].delivery == 7);

    puts("-- the mission ends in the middle of a strike");
    Throw(STRIKE_NAPALM, 100.0f, 90.0f, 10.0f);
    Run(10.0f);
    before = shots;
    listeners[HF_ON_MISSION_END](MOD, &over.info, NULL);
    CHECK(playing == 0 && units == destroyed);
    memset(ending, 0, sizeof ending);
    Run(5);
    CHECK(shots == before);
    printf("%s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
