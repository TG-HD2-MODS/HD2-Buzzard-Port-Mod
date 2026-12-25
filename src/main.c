/* The mod's start, its events and its tick, and what is sent between players. */
#include "port.h"

#define HELLDIVER 0x4D1C334D294DFA97ull /* the entity type of a player's body */
#define HELLPOD_BLAST 113u
#define WAITS_MAX 60.0f    /* seconds: no countdown is longer */
#define NOT_EARLY (-9.0f)  /* the clock a call starts at when its beginning was missed: late, but whole */

static uint32_t g_body, g_dropped; /* this player's Helldiver: from what it holds, and from the hellpod it came in */
static float g_hx, g_hy = 1.0f;    /* the direction of the last throw that had one */
/* A mission can make every countdown longer or shorter. How much is read from the stratagem's slot as it is used, and the last
 * countdown shows it too: what it took against what it takes with no modifier, and whether the slot was right. */
static float g_stretch = 1.0f;
static int g_slot_wrong;

/* A strike's use as the game counts it, kept for the tick; and a call that has begun, until its countdown is seen to end. */
typedef struct Use { uint32_t strike, player; float where[3]; } Use;
static Use g_uses[8];
static uint32_t g_use_count;
typedef struct Begun { int on; float t, expected, slot, beacon[3]; } Begun; /* expected: how long it was taken to be; slot: as its slot said */
static Begun g_begun[STRIKE_COUNT][4];
static struct { int on; Call call; } g_waiting[8]; /* calls whose countdown is longer than the strike: they begin when that much is left */
static HfFn_UseListStratagem g_use_list;
static HfFn_ActivateStratagemBeacon g_activate;

/* Solo, or the lobby's host: the only machine that may fire bombs and set off blasts. */
int IsHost(HfMod* mod)
{
    HfSession s = {sizeof s};
    HF_API(mod)->session(mod, &s);
    return s.role != HF_SESSION_JOINER;
}

/* Where an entity stands, from the motion manager. 0: not found. */
static int EntityPosition(HfMod* mod, uint32_t entity, float out[3])
{
    HfMotionManager* m = hf_global_MotionManager(mod);
    if (entity == 0 || m == NULL || m->descriptors == NULL || m->positions == NULL || m->count > 200000) return 0;
    for (uint32_t i = 0; i < m->count; i++)
    {
        const uint8_t* d = ((uint8_t* const*)m->descriptors)[i];
        if (d == NULL || !(d[0x14] & 1) || *(const uint32_t*)(d + 8) != entity) continue;
        memcpy(out, (const uint8_t*)m->positions + (size_t)i * 0xA4u, 3 * sizeof(float));
        return 1;
    }
    return 0;
}

int PlayerPosition(HfMod* mod, float out[3]) { return EntityPosition(mod, g_body, out) || EntityPosition(mod, g_dropped, out); }

static float Apart(const float a[3], const float b[3]) { return hypotf(a[0] - b[0], a[1] - b[1]); }

/* Where the thrower stands. Every Helldiver near the beacon is asked for; the one that is this player's counts, or the only
 * one, or the nearest. What was used, or NULL for nobody. */
static const char* FindThrower(HfMod* mod, const float beacon[3], float out[3])
{
    const HfApi* hf = HF_API(mod);
    HfFoundEntity found[8];
    uint32_t n = 0;
    if (hf->size >= offsetof(HfApi, find_entities) + sizeof hf->find_entities && hf->find_entities != NULL)
    {
        HfEntityQuery q = {.size = sizeof q, .sides = HF_FIND_ANY, .centre = {beacon[0], beacon[1], beacon[2]}, .radius = 300.0f, .resource = HELLDIVER};
        n = hf->find_entities(mod, &q, found, 8);
    }
    for (int pass = 0; pass < 2; pass++)
        for (uint32_t i = 0; i < n; i++)
        {
            if (found[i].entity == 0 || found[i].entity != (pass == 0 ? g_body : g_dropped)) continue;
            memcpy(out, found[i].position, 3 * sizeof(float));
            return pass == 0 ? "by what you hold" : "by your hellpod";
        }
    if (EntityPosition(mod, g_body, out)) return "moving, by what you hold";
    if (EntityPosition(mod, g_dropped, out)) return "moving, by your hellpod";
    if (n == 0) return NULL;
    memcpy(out, found[0].position, 3 * sizeof(float));
    return n == 1 ? "the only Helldiver" : "the nearest Helldiver";
}

/* A call begins, on the thrower's machine or, by its message, on another. */
static void Begin(HfMod* mod, const Call* call)
{
    if (call->clock < AFTER_START - g_strikes[call->strike].call_in)
        for (size_t i = 0; i < sizeof g_waiting / sizeof g_waiting[0]; i++)
        {
            if (g_waiting[i].on) continue;
            g_waiting[i].on = 1;
            g_waiting[i].call = *call;
            return;
        }
    if (call->strike == STRIKE_MISSILES) MissilesStart(call);
    BomberStart(mod, call);
    VoiceStart(call);
    if (IsHost(mod)) StrikesStart(mod, call);
}

static void WaitForStart(HfMod* mod, float dt)
{
    for (size_t i = 0; i < sizeof g_waiting / sizeof g_waiting[0]; i++)
    {
        if (!g_waiting[i].on || (g_waiting[i].call.clock += dt) < AFTER_START - g_strikes[g_waiting[i].call.strike].call_in) continue;
        g_waiting[i].on = 0;
        Begin(mod, &g_waiting[i].call);
    }
}

/* This player's strike: the flight goes from behind the thrower over the beacon. */
static void Start(HfMod* mod, uint32_t strike, const float beacon[3], float clock)
{
    const HfApi* hf = HF_API(mod);
    Call call = {.strike = strike, .clock = clock};
    float self[3] = {0};
    memcpy(call.beacon, beacon, sizeof call.beacon);
    call.seed = (uint32_t)(int32_t)(beacon[0] * 31.0f) ^ ((uint32_t)(int32_t)(beacon[1] * 17.0f) << 7) ^ 0x9E3779B9u;
    const char* how = FindThrower(mod, beacon, self);
    float far = how != NULL ? Apart(beacon, self) : 0.0f;
    if (far > 0.5f) { g_hx = (beacon[0] - self[0]) / far; g_hy = (beacon[1] - self[1]) / far; } /* nearer than that, the last throw's direction */
    call.hx = g_hx;
    call.hy = g_hy;
    SettingsCall(&call);
    hf->log(mod, "%s: beacon at %.1f %.1f %.1f, thrower at %.1f %.1f (%s), %.0f m, heading %.2f %.2f, clock %.2f", g_strikes[strike].title,
            (double)beacon[0], (double)beacon[1], (double)beacon[2], (double)self[0], (double)self[1], how != NULL ? how : "NOT FOUND: the last heading",
            (double)far, (double)call.hx, (double)call.hy, (double)clock);
    Begin(mod, &call);
    HfSession s = {sizeof s};
    hf->session(mod, &s);
    if (s.role != HF_SESSION_SOLO && hf->send(mod, HF_TO_ALL, &call, sizeof call) != 0) hf->log(mod, "the call was not sent: %s", hf->last_log(mod));
}

static void Grounded(float at[3]) { if (at[2] > 400.0f) at[2] -= 800.0f; } /* some deliveries give the height with 800 m added */

/* Seconds until the countdown of a call that was just used ends. */
static float Countdown(HfMod* mod, const Strike* s, float* slot)
{
    const float plain = s->call_in - AFTER_START;
    const char* by = "the last one";
    float left = plain * g_stretch;
    *slot = SlotArrival(mod, s->type);
    if (!g_slot_wrong && *slot > 0.25f * plain && *slot < 4.0f * plain) { left = *slot; by = "its slot"; }
    HF_API(mod)->log(mod, "%s: countdown %.2f s by %s, %.2f with no modifier, %.2f by the last one, slot says %.2f", s->title, (double)left, by, (double)plain,
                     (double)(plain * g_stretch), (double)*slot);
    return left;
}

static void TakeUses(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    for (uint32_t n = 0; n < g_use_count; n++)
    {
        Use* u = &g_uses[n];
        const Strike* s = &g_strikes[u->strike];
        float slot, left;
        Grounded(u->where); /* the beacon's place, however close to the thrower it is */
        hf->log(mod, "%s: used at %.1f %.1f %.1f, player entity %u, body %u, hellpod's %u", s->title, (double)u->where[0], (double)u->where[1],
                (double)u->where[2], u->player, g_body, g_dropped);
        left = Countdown(mod, s, &slot);
        for (int i = 0; i < 4; i++)
        {
            Begun* b = &g_begun[u->strike][i];
            if (b->on) continue;
            *b = (Begun){.on = 1, .expected = left, .slot = slot};
            memcpy(b->beacon, u->where, sizeof b->beacon);
            break;
        }
        Start(mod, u->strike, u->where, -left);
    }
    if (g_use_count != 0) RearmLanded();
    g_use_count = 0;
}

static HfMod* g_mod;
/* The game counts a use, about a second into the beacon's countdown. It is only noted here, for the tick. */
static void OnUse(uint64_t unused, uint64_t peer, const uint32_t* use, const float* where, uint8_t flag)
{
    HfLocalUser* user = hf_global_LocalUser(g_mod);
    if (use != NULL && where != NULL && (user == NULL || user->peer == peer))
        for (uint32_t i = 0; i < STRIKE_COUNT; i++)
            if (g_strikes[i].type != 0 && use[0] == g_strikes[i].type && g_use_count < sizeof g_uses / sizeof g_uses[0])
                g_uses[g_use_count++] = (Use){i, use[2], {where[0], where[1], where[2]}};
    /* after an Eagle the game looks whether Eagle Rearm is due: not for these */
    const int turned = use != NULL && StrikeAsOrbital(g_mod, use[0]);
    g_use_list(unused, peer, use, where, flag);
    if (turned) StrikeAsEagle(g_mod, use[0]);
}

/* The end of a countdown, where the game sends what was called: a jet, if it were an Eagle's. */
static uint64_t OnActivate(void* manager, int32_t element, uint32_t thrower, const float* position, void* record, uint32_t type, uint64_t s7, uint64_t s8,
                           uint64_t s9, uint64_t s10)
{
    const int turned = StrikeAsOrbital(g_mod, type);
    const uint64_t r = g_activate(manager, element, thrower, position, record, type, s7, s8, s9, s10);
    if (turned) StrikeAsEagle(g_mod, type);
    return r;
}

/* The hooks go in once the game's code is ready. With either one missing the strikes must stay orbitals. */
int CallsSeen(void) { return g_use_list != NULL && g_activate != NULL; }

/* A beacon's countdown is over: its strike began long before, unless that was missed. Only the thrower's own machine hears. */
static void OnStratagem(HfMod* mod, const HfStratagemEvent* e, void* user)
{
    const HfApi* hf = HF_API(mod);
    (void)user;
    if (RearmThrown(mod, e->type)) return;
    for (uint32_t i = 0; i < STRIKE_COUNT; i++)
    {
        if (g_strikes[i].type == 0 || e->type != g_strikes[i].type) continue;
        float beacon[3];
        Begun* first = NULL;
        memcpy(beacon, e->position, sizeof beacon);
        Grounded(beacon);
        for (int k = 0; k < 4; k++) if (g_begun[i][k].on && (first == NULL || g_begun[i][k].t > first->t)) first = &g_begun[i][k];
        if (first == NULL) { hf->log(mod, "%s: its beginning was missed", g_strikes[i].title); Start(mod, i, beacon, NOT_EARLY); return; }
        float stretch = first->t / (g_strikes[i].call_in - AFTER_START);
        hf->log(mod, "%s: the countdown ended %.2f s after the use (taken as %.2f, x%.2f), and %.1f m from where the beacon was taken to be",
                g_strikes[i].title, (double)first->t, (double)first->expected, (double)stretch, (double)Apart(beacon, first->beacon));
        if (stretch > 0.25f && stretch < 4.0f) g_stretch = stretch;
        if (first->slot > 0.0f && fabsf(first->slot - first->t) > 0.3f && !g_slot_wrong)
        {
            g_slot_wrong = 1;
            hf->log(mod, "the slot's time was not the countdown's, so the next calls go by this one");
        }
        first->on = 0;
        return;
    }
}

static void OnWeapon(HfMod* mod, const HfWeaponEvent* e, void* user)
{
    (void)mod; (void)user;
    if (e->avatar != 0) g_body = e->avatar;
}

static void OnMessage(HfMod* mod, const HfMessageEvent* e, void* user)
{
    Call call;
    (void)user;
    if (e->bytes != sizeof call) return;
    memcpy(&call, e->data, sizeof call);
    float length = call.hx * call.hx + call.hy * call.hy; /* false for a NaN too */
    int sound = call.strike < STRIKE_COUNT && length > 0.98f && length < 1.02f && call.clock > -WAITS_MAX && call.clock < 1.0f;
    for (int k = 0; k < 3; k++) sound = sound && fabsf(call.beacon[k]) < 100000.0f;
    sound = sound && SettingsSound(&call);
    if (!sound) { HF_API(mod)->log(mod, "a call that makes no sense came in and is ignored"); return; }
    HF_API(mod)->log(mod, "%s: called by another player", g_strikes[call.strike].title);
    Begin(mod, &call);
}

static void OnExplosion(HfMod* mod, const HfExplosionEvent* e, void* user)
{
    (void)user;
    /* Buzzard Bomber learns its player the same way: the hellpod's own blast belongs to who was in it */
    if (e->type == HELLPOD_BLAST) { RearmLanded(); VoiceLanded(mod); }
    if (e->type == HELLPOD_BLAST && e->owner != 0) g_dropped = e->owner;
    StrikesExplosion(mod, e);
}

static void OnLanded(HfMod* mod, const HfPlayerEvent* e, void* user)
{
    (void)user;
    if (e->local) VoiceLanded(mod);
}

static void OnMissionEnd(HfMod* mod, const HfStateEvent* e, void* user)
{
    (void)e; (void)user;
    StrikesClear();
    MissilesClear(mod);
    BomberClear(mod);
    RearmClear();
    AntiAirClear();
    VoiceClear();
    g_body = g_dropped = 0;
    g_use_count = 0;
    memset(g_begun, 0, sizeof g_begun);
    memset(g_waiting, 0, sizeof g_waiting);
    g_stretch = 1.0f;
}

static void OnGame(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    AntiAirHook(mod);
}

static void OnRows(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    StrikesRows(mod);
}

static void Tick(HfMod* mod, float dt, void* user)
{
    (void)user;
    for (int i = 0; i < STRIKE_COUNT; i++)
        for (int k = 0; k < 4; k++)
            if (g_begun[i][k].on && (g_begun[i][k].t += dt) > WAITS_MAX) g_begun[i][k].on = 0; /* its countdown was never seen to end */
    WaitForStart(mod, dt);
    TakeUses(mod);
    SettingsTick(mod, dt);
    StrikesTick(mod, dt);
    MissilesTick(mod, dt);
    BomberTick(mod, dt);
    RearmTick(mod, dt);
    AntiAirTick(mod, dt);
    VoiceTick(mod, dt);
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi* hf, HfMod* mod)
{
    if (hf->version < 17 || hf->size < offsetof(HfApi, explosion_row) + sizeof hf->explosion_row) return 1;
    hf->log(mod, "Buzzard Port, Pre-Release Build %d, %s", PORT_BUILD, SHIP_UPGRADES ? "with ship upgrades" : "no ship upgrades");
    HfStratagemCategory category = {sizeof category, .name = "buzzard_port", .title = "Buzzard", .sort_order = 9};
    uint32_t heading = hf->add_stratagem_category(mod, &category);
    if (StrikesAdd(hf, mod, heading) == 0) return 1;
    RearmAdd(hf, mod, heading);
    SettingsAdd(hf, mod);
    VoiceRead(hf, mod);
    g_mod = mod;
    if (hf_hook_UseListStratagem(mod, OnUse, &g_use_list, 0) != 0) hf->log(mod, "the start of a call is not seen (%s): strikes come late", hf->last_log(mod));
    if (hf_hook_ActivateStratagemBeacon(mod, OnActivate, &g_activate, 0) != 0) hf->log(mod, "the strikes stay orbitals: %s", hf->last_log(mod));
    SharedCooldownHook(mod);
    hf_on_game_loaded(mod, OnGame, NULL);
    hf_on_projectiles_ready(mod, OnRows, NULL);
    hf_on_stratagem(mod, OnStratagem, NULL, 0);
    hf_on_explosion(mod, OnExplosion, NULL, 0);
    hf_on_weapon(mod, OnWeapon, NULL, 0);
    hf_on_player_spawn(mod, OnLanded, NULL, 0);
    hf_on_mission_end(mod, OnMissionEnd, NULL, 0);
    hf_subscribe_(mod, HF_ON_MESSAGE, HF_LISTENER_(OnMessage), NULL, 0);
    hf_on_game_thread(mod, Tick, NULL);
    return 0;
}
