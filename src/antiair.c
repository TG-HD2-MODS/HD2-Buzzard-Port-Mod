/* Anti-air. The strikes' rows are of the Eagles' kind (strikes.c), so what the game does to an Eagle near an Anti-Air Emplacement, and how it
 * shows that on the stratagem, it should do to them. Whether it does is not known from outside the game, so this looks too: while a working
 * emplacement has this player in its range and the game still lets a strike be called, the answer the list and the input get is no. */
#include "port.h"

#define AA_TURRET 0xAEAEF7A1851E6C9Dull /* the emplacement's turret: the part that blocks */
#define AA_RANGE 150.0f                 /* metres, if its own record does not read */
#define LIST_ENTRIES 0x188u             /* a loadout record's: its stratagems, 0x30 bytes each, and whose it is */
#define LIST_COUNT 0x788u
#define LIST_PEER 0x9E8u

static HfMod* g_mod;
static HfFn_ListStratagemUsable g_usable;
static int g_blocked;     /* an emplacement has this player in its range */
static int g_ours, g_its; /* since it has: strikes this kept from being called, and answers of no the game gave for a strike that was ready */

static uint8_t OnUsable(const void* stratagems, const uint8_t* list, uint32_t row)
{
    const uint8_t can = g_usable(stratagems, list, row);
    if (!g_blocked || list == NULL || row >= *(const uint32_t*)(list + LIST_COUNT) || row >= SLOTS_MAX) return can;
    const Slot* s = (const Slot*)(list + LIST_ENTRIES) + row;
    HfLocalUser* user = hf_global_LocalUser(g_mod);
    if (StrikeOf(s->type) == NULL || user == NULL || *(const uint64_t*)(list + LIST_PEER) != user->peer) return can;
    HfClock* clock = hf_global_Clock(g_mod);
    if (can) g_ours++;
    else if (s->uses != 0 && clock != NULL && s->cooldown_end <= clock->now && s->arrival <= clock->now) g_its++;
    return 0;
}

/* The hook goes in by address, as the game's code is there: HellForge names the function only for calling. */
void AntiAirHook(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    g_mod = mod;
    const uintptr_t at = (uintptr_t)hf_fn_ListStratagemUsable(mod);
    if (at == 0 || hf->hook(mod, at, (void*)OnUsable, (void**)&g_usable) != 0)
        hf->log(mod, "anti-air: the game's list is not asked (%s), so only the game itself can block a strike", hf->last_log(mod));
}

/* What the game's own blockers hold, for the log: the first 12 bytes are not known, and should say what each blocks. */
static void Blockers(HfMod* mod)
{
    static const struct { uint64_t id; const char* name; } all[] = {{AA_TURRET, "anti-air turret"}, {0x23C85E970FB46685ull, "stratagem jammer"},
        {0x7BDAA1BB44C3EE1Cull, "Terminid blocker"}, {0x485C04E03CCC969Eull, "command bunker"}};
    const HfApi* hf = HF_API(mod);
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++)
    {
        uint32_t stride = 0, w[5];
        const uintptr_t at = hf->component_record("StratagemBlockerComponentData", all[i].id, &stride);
        if (at == 0 || stride != sizeof w || hf->read(at, w, sizeof w) != 0) hf->log(mod, "%s: no blocker record of its own", all[i].name);
        else hf->log(mod, "%s: blocker %08x %08x %08x, %.0f m, enabled %u", all[i].name, w[0], w[1], w[2], (double)((const HfStratagemBlocker*)w)->radius, w[4] & 0xFF);
    }
}

static float Range(HfMod* mod)
{
    HfStratagemBlocker b;
    uint32_t stride = 0;
    const uintptr_t at = HF_API(mod)->component_record("StratagemBlockerComponentData", AA_TURRET, &stride);
    if (at == 0 || stride != sizeof b || HF_API(mod)->read(at, &b, sizeof b) != 0 || !(b.radius > 10.0f && b.radius < 1000.0f)) return AA_RANGE;
    return b.radius;
}

void AntiAirTick(HfMod* mod, float dt)
{
    static float clock, range;
    const HfApi* hf = HF_API(mod);
    clock += dt;
    if (clock < 0.25f) return;
    clock = 0.0f;
    float at[3];
    int near = 0;
    HfFoundEntity found[1];
    if (hf->game_state(mod) == HF_STATE_MISSION && RearmStrikes(mod) != 0 && PlayerPosition(mod, at))
    {
        if (range == 0.0f) { range = Range(mod); Blockers(mod); }
        HfEntityQuery q = {.size = sizeof q, .sides = HF_FIND_ANY, .centre = {at[0], at[1], at[2]}, .radius = range, .resource = AA_TURRET};
        near = hf->find_entities(mod, &q, found, 1) != 0;
    }
    if (near == g_blocked) return;
    if (near)
    {
        g_ours = g_its = 0;
        hf->log(mod, "anti-air: a turret %.0f m away (range %.0f m, health %d) blocks the Buzzard", (double)found[0].distance, (double)range, found[0].health);
    }
    else hf->log(mod, "anti-air: clear. The game itself said no %d times for a strike that was ready, and this mod %d times", g_its, g_ours);
    g_blocked = near;
}

void AntiAirClear(void) { g_blocked = 0; }
