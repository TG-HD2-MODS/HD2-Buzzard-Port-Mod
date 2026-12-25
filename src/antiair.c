/* Anti-air. The strikes' rows are of the Eagles' kind (strikes.c), and an Anti-Air Emplacement's turret blocks that kind: the game itself keeps
 * them from being called in its range and says so on the stratagem, "Obstructed by Anti-Air". Nothing is done here but to log what it shows.
 * (Answering no in ListStratagemUsable is no way to block one: the list leaves such an entry out.) */
#include "port.h"

#define AA_TURRET 0xAEAEF7A1851E6C9Dull /* the part of the emplacement that blocks */
#define AA_RANGE 150.0f                 /* metres, as its record has it */
#define HUD_ROWS 16u                    /* the list as it is shown: a row for each entry */
#define HUD_ROW_SIZE 0x3760u
#define HUD_ROW_STATE (0x110u + 0x14CCu) /* 3: on its way, 4: on cooldown. What it is for a blocked one is not known */

static HfFn_UpdateHudStratagemList g_update;
static uint8_t* g_list; /* the HUD's list, as it was last updated */

static void OnUpdate(uint8_t* list, float step, uint32_t player, float fade)
{
    g_list = list;
    g_update(list, step, player, fade);
}

void AntiAirHook(HfMod* mod)
{
    if (hf_hook_UpdateHudStratagemList(mod, OnUpdate, &g_update, 0) != 0) HF_API(mod)->log(mod, "the stratagem list is not seen: %s", HF_API(mod)->last_log(mod));
}

/* How the list shows the strikes and the Eagles, side by side: each change, while a turret is near. */
static void Shown(HfMod* mod, uint32_t* seen)
{
    const HfApi* hf = HF_API(mod);
    uint32_t types[HUD_ROWS];
    const uint32_t count = SlotTypes(mod, types, HUD_ROWS);
    for (uint32_t i = 0; g_list != NULL && i < count; i++)
    {
        uint32_t state;
        if (StrikeOf(types[i]) == NULL && !IsEagle(mod, types[i])) continue;
        if (hf->read((uintptr_t)g_list + HUD_ROW_STATE + i * HUD_ROW_SIZE, &state, sizeof state) != 0 || state == seen[i]) continue;
        seen[i] = state;
        hf->log(mod, "anti-air: the list shows %s in state %u", StrikeOf(types[i]) != NULL ? StrikeOf(types[i])->title : "an Eagle", state);
    }
}

static int g_near;

void AntiAirTick(HfMod* mod, float dt)
{
    static float clock;
    static uint32_t seen[HUD_ROWS];
    const HfApi* hf = HF_API(mod);
    clock += dt;
    if (clock < 0.25f) return;
    clock = 0.0f;
    float at[3];
    int near = 0;
    HfFoundEntity found[1];
    if (hf->game_state(mod) == HF_STATE_MISSION && RearmStrikes(mod) != 0 && PlayerPosition(mod, at))
    {
        HfEntityQuery q = {.size = sizeof q, .sides = HF_FIND_ANY, .centre = {at[0], at[1], at[2]}, .radius = AA_RANGE, .resource = AA_TURRET};
        near = hf->find_entities(mod, &q, found, 1) != 0;
    }
    if (near != g_near)
    {
        if (near) hf->log(mod, "anti-air: a turret %.0f m away, health %d", (double)found[0].distance, found[0].health);
        else hf->log(mod, "anti-air: clear");
        memset(seen, 0xFF, sizeof seen);
        Shown(mod, seen); /* on leaving, once more */
    }
    else if (near) Shown(mod, seen);
    g_near = near;
}

void AntiAirClear(void) { g_near = 0; g_list = NULL; }
