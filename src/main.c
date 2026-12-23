/* The mod's start, its events and its tick, and what is sent between players. */
#include "port.h"

uint32_t g_self;
static float g_hx, g_hy = 1.0f; /* the direction of the last throw that had one */

/* Solo, or the lobby's host: the only machine that may fire bombs and set off blasts. */
int IsHost(HfMod* mod)
{
    HfSession s = {sizeof s};
    HF_API(mod)->session(mod, &s);
    return s.role != HF_SESSION_JOINER;
}

/* Where an entity stands, from the motion manager. 0: not found. */
int EntityPosition(HfMod* mod, uint32_t entity, float out[3])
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

static void OnPlayer(HfMod* mod, const HfPlayerEvent* e, void* user)
{
    (void)mod; (void)user;
    if (e->local && e->entity != 0) g_self = e->entity;
}

/* A call begins, on the thrower's machine or, by its message, on another. */
static void Begin(HfMod* mod, const Call* call)
{
    BomberStart(mod, call);
    if (IsHost(mod)) StrikesStart(mod, call);
}

/* A beacon's countdown is over. Only the thrower's own machine hears of it. */
static void OnStratagem(HfMod* mod, const HfStratagemEvent* e, void* user)
{
    const HfApi* hf = HF_API(mod);
    (void)user;
    if (RearmThrown(mod, e->type)) return;
    for (uint32_t i = 0; i < STRIKE_COUNT; i++)
    {
        if (g_strikes[i].type == 0 || e->type != g_strikes[i].type) continue;
        Call call = {.strike = i};
        float self[3];
        memcpy(call.beacon, e->position, sizeof call.beacon);
        if (call.beacon[2] > 400.0f) call.beacon[2] -= 800.0f; /* some deliveries give the height with 800 m added */
        call.seed = (uint32_t)(call.beacon[0] * 31.0f) ^ ((uint32_t)(call.beacon[1] * 17.0f) << 7) ^ 0x9E3779B9u;
        int found = EntityPosition(mod, g_self, self) || EntityPosition(mod, e->thrower, self);
        if (found)
        {
            float dx = call.beacon[0] - self[0], dy = call.beacon[1] - self[1], far = sqrtf(dx * dx + dy * dy);
            if (far > 0.5f) { g_hx = dx / far; g_hy = dy / far; } /* nearer than that, the last throw's direction */
        }
        call.hx = g_hx;
        call.hy = g_hy;
        hf->log(mod, "%s: beacon at %.1f %.1f %.1f, heading %.2f %.2f%s", g_strikes[i].title, (double)call.beacon[0], (double)call.beacon[1],
                (double)call.beacon[2], (double)call.hx, (double)call.hy, found ? "" : " (the thrower was not found: the last heading)");
        Begin(mod, &call);
        HfSession s = {sizeof s};
        hf->session(mod, &s);
        if (s.role != HF_SESSION_SOLO && hf->send(mod, HF_TO_ALL, &call, sizeof call) != 0) hf->log(mod, "the call was not sent: %s", hf->last_log(mod));
        return;
    }
}

static void OnMessage(HfMod* mod, const HfMessageEvent* e, void* user)
{
    Call call;
    (void)user;
    if (e->bytes != sizeof call) return;
    memcpy(&call, e->data, sizeof call);
    float length = call.hx * call.hx + call.hy * call.hy; /* false for a NaN too */
    int sound = call.strike < STRIKE_COUNT && length > 0.98f && length < 1.02f;
    for (int k = 0; k < 3; k++) sound = sound && fabsf(call.beacon[k]) < 100000.0f;
    if (!sound) { HF_API(mod)->log(mod, "a call that makes no sense came in and is ignored"); return; }
    HF_API(mod)->log(mod, "%s: called by another player", g_strikes[call.strike].title);
    Begin(mod, &call);
}

static void OnExplosion(HfMod* mod, const HfExplosionEvent* e, void* user)
{
    (void)user;
    StrikesExplosion(mod, e);
}

static void OnMissionEnd(HfMod* mod, const HfStateEvent* e, void* user)
{
    (void)e; (void)user;
    StrikesClear();
    BomberClear(mod);
    RearmClear();
    g_self = 0;
}

static void OnRows(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    StrikesRows(mod);
}

static void Tick(HfMod* mod, float dt, void* user)
{
    (void)user;
    StrikesTick(mod, dt);
    BomberTick(mod, dt);
    RearmTick(mod, dt);
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi* hf, HfMod* mod)
{
    if (hf->version < 17 || hf->size < offsetof(HfApi, explosion_row) + sizeof hf->explosion_row) return 1;
    hf->log(mod, "Buzzard (official port), build %d, %s", PORT_BUILD, SHIP_UPGRADES ? "with ship upgrades" : "no ship upgrades");
    HfStratagemCategory category = {sizeof category, .name = "buzzard_port", .title = "Buzzard", .sort_order = 9};
    uint32_t heading = hf->add_stratagem_category(mod, &category);
    if (StrikesAdd(hf, mod, heading) == 0) return 1;
    RearmAdd(hf, mod, heading);
    hf_on_projectiles_ready(mod, OnRows, NULL);
    hf_on_stratagem(mod, OnStratagem, NULL, 0);
    hf_on_explosion(mod, OnExplosion, NULL, 0);
    hf_on_player_spawn(mod, OnPlayer, NULL, 0);
    hf_on_mission_end(mod, OnMissionEnd, NULL, 0);
    hf_subscribe_(mod, HF_ON_MESSAGE, HF_LISTENER_(OnMessage), NULL, 0);
    hf_on_game_thread(mod, Tick, NULL);
    return 0;
}
