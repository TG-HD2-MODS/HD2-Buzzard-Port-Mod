/* Runs the whole mod against a stand-in for HellForge and the game: calls each strike, rearms, joins as a second player.
 *   gcc -g -fsanitize=address,undefined -Isrc -I<mod-sdk> '-D__declspec(x)=' tests/host_test.c src/[a-z]*.c -lm */
#include <stdarg.h>
#include <stdlib.h>
#include "port.h"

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
static HfStratagemSettings strat[8];
static uint32_t n_damage, n_blast, n_shot, n_strat, role, sent;
static Call last_sent;
static uint8_t* game;                 /* the vanilla row list */
static HfStratagemSettings eagle_rearm;
static HfClock game_clock;
static uint8_t* history, * user_object;
static HfMotionManager motion;
static uint8_t descriptor[0x20];
static void* descriptors[1] = {descriptor};
static uint8_t position[0xA4];
static int shots, blasts, waiting, units, destroyed;
static float shot_from[256][3], shot_dir[256][3], shot_time[256], now_s, nuke_at;
static uint32_t shot_type[256];

static void Log(HfMod* m, const char* f, ...) { (void)m; va_list a; va_start(a, f); printf("  %7.2f  ", (double)now_s); vprintf(f, a); va_end(a); puts(""); }
static const char* LastLog(HfMod* m) { (void)m; return "(why)"; }
static int On(HfMod* m, HfEvent e, HfEventCallback c, void* u) { (void)m; (void)u; if (e == HF_EVENT_PROJECTILES_READY) rows_ready = c; return 0; }
static int Subscribe(HfMod* m, uint32_t k, HfListener l, void* u, int32_t p) { (void)m; (void)u; (void)p; listeners[k] = l; return 1; }
static int OnThread(HfMod* m, HfTickCallback c, void* u) { (void)m; (void)u; tick = c; return 1; }
static uint32_t AddDamage(HfMod* m, const HfDamage* d) { (void)m; (void)d; return 700 + n_damage++; }
static uint32_t AddBlast(HfMod* m, const HfExplosion* e) { (void)m; blast[n_blast].inner_radius = e->inner_radius; blast[n_blast].outer_radius = e->outer_radius; blast[n_blast].shockwave_radius = e->shockwave_radius; return 500 + n_blast++; }
static uint32_t AddShot(HfMod* m, const HfProjectile* p) { (void)m; shot[n_shot].expiry_explosion = p->expiry_explosion; return 400 + n_shot++; }
static uint32_t AddStrat(HfMod* m, const HfStratagem* s) { (void)m; CHECK(s->base == HF_STRATAGEM_ORBITAL_SMOKE_STRIKE); strat[n_strat].type = 150 + n_strat; strat[n_strat].uses = (uint32_t)s->uses; strat[n_strat].cooldown = s->cooldown; return 150 + n_strat++; }
static uint32_t AddCategory(HfMod* m, const HfStratagemCategory* c) { (void)m; (void)c; return 1; }
static uintptr_t DamageRow(uint32_t i) { return (uintptr_t)&damage[i - 700]; }
static uintptr_t BlastRow(uint32_t i) { return (uintptr_t)&blast[i - 500]; }
static uintptr_t ShotRow(uint32_t i) { return (uintptr_t)&shot[i - 400]; }
static uintptr_t StratRow(uint32_t i) { return i - 150 < n_strat ? (uintptr_t)&strat[i - 150] : 0; }
static uint64_t Hash(const char* n) { return hf_wwise_id(n); }
static int Load(HfMod* m, uint64_t p) { (void)m; (void)p; return HF_PACKAGE_RESIDENT; }
static void Session(HfMod* m, HfSession* s) { (void)m; s->role = role; }
static int Send(HfMod* m, uint64_t to, const void* d, uint32_t n) { (void)m; (void)to; CHECK(n == sizeof last_sent); memcpy(&last_sent, d, n); sent++; return 0; }
static int Read(uintptr_t a, void* b, size_t n) { if (a == 0) return 1; memcpy(b, (void*)a, n); return 0; }
static uintptr_t Base(const char* m, size_t* n) { (void)m; *n = 0; return (uintptr_t)game; }
static int Shoot(HfMod* m, uint32_t t, const float p[3], const float d[3])
{
    (void)m;
    CHECK(role != HF_SESSION_JOINER);
    if (waiting > 0) { waiting--; return HF_ACT_WAITING; }
    memcpy(shot_from[shots], p, 12); memcpy(shot_dir[shots], d, 12);
    shot_time[shots] = now_s; shot_type[shots++] = t;
    return HF_ACT_REQUESTED;
}
static int Blast(HfMod* m, uint32_t t, const float p[3])
{
    (void)m; (void)p;
    CHECK(role != HF_SESSION_JOINER);
    CHECK(t == g_strikes[STRIKE_NUKE].blast);
    blasts++; nuke_at = now_s;
    return HF_ACT_REQUESTED;
}
static void* World(void) { return game; }
static uint8_t Can(uint64_t t, uint64_t n) { (void)t; (void)n; return 1; }
typedef struct Object { uint32_t head[4]; uint64_t resource; int alive; float pose[16]; } Object;
static Object objects[256];
static uint32_t n_objects;
static int playing, posts, falls, landings;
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
static uint8_t HasNode(uint32_t h, uint32_t n) { (void)n; return Of(h) != NULL; }
static uint32_t Node(uint32_t h, uint32_t n) { (void)h; return n == JOINT_GUN_LEFT ? 3 : 4; }
static const float* WorldPose(uint32_t h, int32_t n)
{
    static float w[16];
    memset(w, 0, sizeof w);
    w[0] = w[5] = w[10] = 1.0f; w[15] = 1.0f;
    memcpy(w + 12, Of(h)->pose + 9, 12);
    w[12] += n == 3 ? 0.685f : -0.685f;
    return w;
}
static uint64_t Post(void* w, uint32_t event, void* o, uint64_t f)
{
    (void)w; (void)f;
    CHECK(o != NULL && ((Object*)o)->alive && ((Object*)o)->pose[12] > 0.9f);
    if (event == SOUND_NUKE_FALLING) falls++;
    else if (event == SOUND_NUKE_LANDED) { landings++; CHECK(landings <= falls); }
    else playing += event == SOUND_FLYBY_START ? 1 : event == SOUND_FLYBY_STOP ? -1 : 100;
    return (uint64_t)++posts;
}
static uint32_t Source(void* w, uint64_t u, uint32_t n) { (void)w; (void)n; return ((Object*)(uintptr_t)u)->head[2]; }
static void* SourceObject(void* w, uint32_t s) { (void)w; return Of(s); }
static void Pose(uint32_t h, int32_t n, const float* p) { (void)n; CHECK(Of(h) != NULL); memcpy(Of(h)->pose, p, 64); }
static void Update(void* w, void* u) { (void)w; (void)u; }
static void Destroy(void* w, const uint32_t* u, uint32_t n) { (void)w; for (uint32_t i = 0; i < n; i++) { CHECK(Of(u[i]) != NULL); Of(u[i])->alive = 0; destroyed++; } }
static uintptr_t Function(HfMod* m, const char* n)
{
    (void)m;
    static const struct { const char* name; void* fn; } all[] = {{"UnitHasNode", (void*)HasNode}, {"UnitNode", (void*)Node}, {"UnitWorldPose", (void*)WorldPose}, {"MainWorld", (void*)World}, {"CanGetResource", (void*)Can},
        {"WorldSpawnUnit", (void*)SpawnUnit}, {"UnitFromHandle", (void*)Unit}, {"UnitSetLocalPose", (void*)Pose}, {"UpdateUnit", (void*)Update}, {"WorldQueueUnitsDestroy", (void*)Destroy}};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (!strcmp(all[i].name, n)) return (uintptr_t)all[i].fn;
    return 0;
}
static uintptr_t Global(HfMod* m, const char* n)
{
    (void)m;
    static void* cell[8];
    void* o = !strcmp(n, "Clock") ? (void*)&game_clock : !strcmp(n, "PlayerHistory") ? history : !strcmp(n, "LocalUser") ? user_object
        : !strcmp(n, "MotionManager") ? (void*)&motion : !strcmp(n, "WwiseApi") ? (void*)&wwise : !strcmp(n, "Game") ? (void*)&game_object : NULL;
    int i = n[0] == 'C' ? 0 : n[0] == 'P' ? 1 : n[0] == 'L' ? 2 : n[0] == 'M' ? 3 : n[0] == 'W' ? 4 : 5;
    cell[i] = o;
    return o != NULL ? (uintptr_t)&cell[i] : 0;
}

/* a bomb lands when its arc says, and the game asks for its impact explosion */
static struct { int on; float at_s, p[3]; uint32_t type; } landing[256];
static void Run(float seconds)
{
    static int seen;
    for (float t = 0; t < seconds; t += 1.0f / 60.0f)
    {
        now_s += 1.0f / 60.0f;
        game_clock.now += 16667;
        tick(MOD, 1.0f / 60.0f, NULL);
        for (; seen < shots; seen++)
        {
            int nuke = shot_type[seen] == g_strikes[STRIKE_NUKE].bomb;
            float flat = sqrtf(shot_dir[seen][0] * shot_dir[seen][0] + shot_dir[seen][1] * shot_dir[seen][1]), s;
            Round r = nuke ? (Round){500, 5, 0.5f, 50, 500} : (Round){1000, 1, 0.5f, 25, 500};
            float x = ArcFall(&r, flat, shot_dir[seen][2], DROP_HEIGHT, &s);
            landing[seen].on = 1;
            landing[seen].at_s = now_s + s;
            landing[seen].type = nuke ? g_strikes[STRIKE_NUKE].impact : g_strikes[STRIKE_NAPALM].impact;
            for (int k = 0; k < 2; k++) landing[seen].p[k] = shot_from[seen][k] + shot_dir[seen][k] / flat * x;
            landing[seen].p[2] = shot_from[seen][2] - DROP_HEIGHT;
        }
        for (int i = 0; i < shots; i++)
        {
            if (!landing[i].on || landing[i].at_s > now_s) continue;
            landing[i].on = 0;
            HfExplosionEvent e = {{sizeof e, HF_ON_EXPLOSION, 0}};
            e.type = landing[i].type;
            memcpy(e.position, landing[i].p, 12);
            listeners[HF_ON_EXPLOSION](MOD, &e.info, NULL);
        }
    }
}
static uint8_t* Slot(int i) { return history + 0x1C0 + i * 0x30; }
#define SLOT_TYPE(i) (*(uint32_t*)Slot(i))
#define SLOT_USES(i) (*(uint32_t*)(Slot(i) + 4))
#define SLOT_END(i) (*(uint64_t*)(Slot(i) + 0x18))
#define SLOTS (*(uint32_t*)(history + 0x7C0))
static void Throw(uint32_t strike, float x, float y, float z)
{
    if (strike < STRIKE_COUNT) for (uint32_t i = 0; i < SLOTS; i++) if (SLOT_TYPE(i) == g_strikes[strike].type) SLOT_USES(i)--;
    HfStratagemEvent e = {{sizeof e, HF_ON_STRATAGEM, 0}, g_strikes[strike].type, 0, {x, y, z}};
    listeners[HF_ON_STRATAGEM](MOD, &e.info, NULL);
}

int main(void)
{
    mod_object.hf = &api;
    game = calloc(1, 0x3800000);
    history = calloc(1, sizeof(HfPlayerHistory));
    user_object = calloc(1, sizeof(HfLocalUser));
    api.version = 23; api.size = sizeof api;
    api.log = Log; api.last_log = LastLog; api.on = On; api.subscribe = Subscribe; api.on_game_thread = OnThread; api.add_damage = AddDamage;
    api.add_explosion = AddBlast; api.add_projectile = AddShot; api.add_stratagem = AddStrat; api.add_stratagem_category = AddCategory;
    api.damage_row = DamageRow; api.explosion_row = BlastRow; api.projectile_row = ShotRow; api.stratagem_row = StratRow; api.resource_hash = Hash;
    api.load_package = Load; api.session = Session; api.send = Send; api.read = Read; api.module_base = Base; api.spawn_projectile = Shoot;
    api.spawn_explosion = Blast; api.function = Function; api.global = Global;
    eagle_rearm.type = HF_STRATAGEM_EAGLE_REARM; eagle_rearm.delivery = 7; eagle_rearm.cooldown = 150.0f; eagle_rearm.uses = 0xFFFFFFFFu;
    *(void**)(game + 0x37CB600 + HF_STRATAGEM_EAGLE_REARM * 8) = &eagle_rearm;
    ((HfLocalUser*)user_object)->peer = 1234;
    ((HfPlayerHistory*)history)->count = 1;
    *(uint64_t*)history = 1234;
    motion.count = 1; motion.descriptors = descriptors; motion.positions = position;
    *(uint32_t*)(descriptor + 8) = 77; descriptor[0x14] = 1;
    ((float*)position)[0] = 100.0f; ((float*)position)[1] = 50.0f; ((float*)position)[2] = 10.0f;
    game_clock.now = 5000000;
    wwise.post = (void*)Post; wwise.unit_source = (void*)Source; wwise.source_object = (void*)SourceObject;
    game_object.wwise_world = game;

    CHECK(hellforge_mod_init(&api, MOD) == 0);
    rows_ready(MOD, HF_EVENT_PROJECTILES_READY, NULL);
    CHECK(damage[2].standard_damage == 10000 && damage[2].armor_penetration[1] == 9 && damage[4].status_1_type == HF_STATUS_FIRE);
    CHECK(shot[0].velocity == 500.0f && shot[1].velocity == 1000.0f && shot[0].expiry_explosion == 0 && blast[2].fire_template == 4);
    SLOTS = 3;
    SLOT_TYPE(0) = 30; SLOT_USES(0) = 4;
    SLOT_TYPE(1) = g_strikes[0].type; SLOT_USES(1) = g_strikes[0].uses;
    SLOT_TYPE(2) = g_strikes[1].type; SLOT_USES(2) = g_strikes[1].uses;
    HfPlayerEvent player = {{sizeof player, HF_ON_PLAYER_SPAWN, 0}, 1234, 77, 1};
    listeners[HF_ON_PLAYER_SPAWN](MOD, &player.info, NULL);
    Run(1);
    CHECK(strat[0].call_in_time == 7.0f && strat[1].call_in_time == 8.0f && strat[2].delivery == 7 && strat[2].type == 152 && strat[2].cooldown == (SHIP_UPGRADES ? 240.0f : 300.0f));
    CHECK(SLOTS == 3);

    puts("-- napalm: 25 bombs straight ahead of the thrower, in a line from the beacon");
    float began = now_s;
    waiting = 3;
    Throw(STRIKE_NAPALM, 100.0f, 90.0f, 810.0f);
    Run(8);
    CHECK(shots == 25 && fabsf(shot_time[0] - began - 3.0f) < 0.12f && fabsf(shot_time[24] - shot_time[0] - 24 * 0.09f) < 0.12f);
    for (int i = 0; i < shots; i++)
        CHECK(fabsf(landing[i].p[1] - (90.0f + 6.0f * (float)i)) < 1.0f && fabsf(landing[i].p[0] - 100.0f) < 6.6f && fabsf(landing[i].p[2] - 10.0f) < 0.1f);
    CHECK(SLOTS == 4 && SLOT_TYPE(3) == 152 && SLOT_USES(3) == 0xFFFFFFFFu && SLOT_END(3) == 0);

    puts("-- mini-nuke: its impact, two seconds, its blast");
    began = now_s;
    Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
    Run(9);
    CHECK(shots == 26 && fabsf(landing[25].p[0] - 60.0f) < 1.0f && fabsf(landing[25].p[1] - 50.0f) < 1.0f && blasts == 1);
    CHECK(fabsf(nuke_at - began - 5.5f) < 0.2f);
    CHECK(units == 8 && destroyed == 8 && posts == 6 && falls == 1 && landings == 1 && playing == 0);
    /* two aircraft with two guns each, the bomb in the ground and the one its sounds come from */

    puts("-- the last strike used: it rearms by itself");
    while (SLOT_USES(1) > 0) { Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f); Run(7); }
    while (SLOT_USES(2) > 0) { Throw(STRIKE_NAPALM, 100.0f, 50.2f, 10.0f); Run(6); }
    Run(3);
    uint64_t end = SLOT_END(1);
    CHECK(end > game_clock.now + 200000000ull && SLOT_END(2) == end && SLOT_END(3) == end && SLOT_END(0) == 0);
    if (end < game_clock.now) return 1;
    Run((float)(end - game_clock.now) / 1e6f + 1.0f);
    CHECK(SLOTS == 3 && SLOT_USES(1) == g_strikes[0].uses && SLOT_USES(2) == g_strikes[1].uses && SLOT_END(1) == 0);

    puts("-- called early");
    int before = blasts;
    Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
    Run(7);
    CHECK(blasts == before + 1 && SLOTS == 4);
    SLOT_END(3) = game_clock.now + 300000000ull;
    Run(1);
    CHECK(SLOT_END(2) > game_clock.now + 200000000ull);

    puts("-- joined: the call goes to the others, and no bomb is fired here");
    role = HF_SESSION_JOINER;
    before = shots;
    int blasts_before = blasts;
    Throw(STRIKE_NUKE, 60.0f, 50.0f, 12.0f);
    Run(8);
    CHECK(sent == 1 && shots == before);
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
    Run(8);
    CHECK(shots == before + 1 && blasts == blasts_before + 1);
    m.data[0] = 9;
    listeners[HF_ON_MESSAGE](MOD, &m.info, NULL);
    CHECK(shots == before + 1);

    puts("-- the mission ends in the middle of a strike");
    Throw(STRIKE_NAPALM, 100.0f, 90.0f, 10.0f);
    Run(3.5f);
    before = shots;
    HfStateEvent over = {{sizeof over, HF_ON_MISSION_END, 0}};
    listeners[HF_ON_MISSION_END](MOD, &over.info, NULL);
    CHECK(playing == 0 && units == destroyed);
    Run(5);
    CHECK(shots == before);
    printf("%s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
