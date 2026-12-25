/* Buzzard Rearm. The game adds and runs a rearm only for its Eagles, so this does the same on the local player's own
 * stratagem slots, which every machine keeps for its own player:
 *   - the Rearm shows while a strike is short of uses, and is called without a beacon (its row is the Eagle Rearm's);
 *   - calling it, or using the last bomb of every strike, holds the strikes on cooldown for the rearm's time and then gives
 *     them their uses back. */
#include "port.h"

#if SHIP_UPGRADES
#define REARM_SECONDS 240.0f
#else
#define REARM_SECONDS 300.0f
#endif

/* PlayerHistory: a record for each player, its slots inside (game build 25480438). */
#define RECORD_SIZE 0x1690u
#define SLOTS_AT 0x1C0u
#define SLOT_COUNT_AT 0x7C0u
#define DELIVERY_REARM 7u
#define CALLED_AFTER 10000000ull /* microseconds: a shorter cooldown on the Rearm's slot is not its own */

static uint32_t g_type;
static uint64_t g_end;  /* when the rearm under way is over; 0: none */
static uint64_t g_seen; /* the cooldown the Rearm's slot was last known to have */
static int g_told;      /* the slots were logged */
static int g_landed;    /* aboard the ship the slots can be short of uses too, with nothing to rearm */
static float g_empty;   /* seconds every strike has been out of uses */

void RearmClear(void)
{
    g_end = g_seen = 0;
    g_empty = 0.0f;
    g_landed = g_told = 0;
}

void RearmLanded(void) { g_landed = 1; }

void RearmAdd(const HfApi* hf, HfMod* mod, uint32_t heading)
{
    static const uint64_t quiet[1] = {EMPTY_BOX};
    HfStratagem s = {sizeof s};
    s.base = HF_STRATAGEM_ORBITAL_SMOKE_STRIKE; /* the loader takes only a base that players can pick; RearmRow does the rest */
    s.name = "tg/buzzard_port/rearm";
    s.title = "Buzzard Rearm";
    s.description = "Orders the Buzzard back to the Super Destroyer to rearm its strikes.";
    s.code = "ULDRUU";
    s.icon = ICON_REARM;
    s.cooldown = REARM_SECONDS;
    s.uses = -1;
    s.payload = quiet;
    s.payload_count = 1;
    s.category = HF_CATEGORY_OFFENSIVE;
    s.beam = HF_BEAM_RED;
    s.selection_category = heading;
    s.selection_order = STRIKE_COUNT;
    g_type = hf->add_stratagem(mod, &s);
    hf->log(mod, "Buzzard Rearm: stratagem %u (0: not added)", g_type);
}

/* The Rearm's row becomes the Eagle Rearm's, except for what is its own: type, texts, code, cooldown and icon. */
static void RearmRow(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    size_t size = 0;
    uint8_t* mine = (uint8_t*)hf->stratagem_row(g_type);
    uintptr_t game = hf->module_base("game.dll", &size), eagle = 0;
    _Alignas(8) uint8_t row[ROW_SIZE];
    uint32_t type = 0;
    static int failed;
    /* the game makes the rows again when a mission loads, so this looks at what is there */
    if (failed || mine == NULL || game == 0 || ((HfStratagemSettings*)mine)->delivery == DELIVERY_REARM) return;
    if (hf->read(game + ROW_LIST + HF_STRATAGEM_EAGLE_REARM * 8u, &eagle, 8) != 0 || eagle == 0) return;
    if (hf->read(eagle, row, sizeof row) == 0) memcpy(&type, row, 4);
    if (type != HF_STRATAGEM_EAGLE_REARM || ((HfStratagemSettings*)row)->delivery != DELIVERY_REARM)
    {
        failed = 1;
        hf->log(mod, "Buzzard Rearm: the Eagle Rearm's row was not found, so it is thrown as a beacon");
        return;
    }
    for (uint32_t i = 8; i < ROW_SIZE; i++)
    {
        int own = (i >= 0x28 && i < 0x34) || (i >= 0x40 && i < 0x50) || (i >= 0x68 && i < 0x6C) || (i >= 0xB0 && i < 0xB8);
        if (!own) mine[i] = row[i];
    }
    hf->log(mod, "Buzzard Rearm: works as the Eagle Rearm does, in %.0f s", (double)REARM_SECONDS);
}

static uint8_t* LocalRecord(HfMod* mod)
{
    HfPlayerHistory* history = hf_global_PlayerHistory(mod);
    HfLocalUser* user = hf_global_LocalUser(mod);
    if (history == NULL || user == NULL || user->peer == 0) return NULL;
    for (uint32_t i = 0; i < history->count && i < 64; i++)
    {
        uint8_t* record = (uint8_t*)history + (size_t)i * RECORD_SIZE;
        if (*(uint64_t*)record == user->peer) return record;
    }
    return NULL;
}
static Slot* Slots(uint8_t* record) { return (Slot*)(record + SLOTS_AT); }
static uint32_t* SlotCount(uint8_t* record) { return (uint32_t*)(record + SLOT_COUNT_AT); }

const Strike* StrikeOf(uint32_t type)
{
    for (int i = 0; i < STRIKE_COUNT; i++) if (type != 0 && g_strikes[i].type == type) return &g_strikes[i];
    return NULL;
}

uint32_t SlotTypes(HfMod* mod, uint32_t* out, uint32_t most)
{
    uint8_t* record = LocalRecord(mod);
    uint32_t n = 0;
    if (record == NULL || *SlotCount(record) > SLOTS_MAX) return 0;
    for (; n < *SlotCount(record) && n < most; n++) out[n] = Slots(record)[n].type;
    return n;
}

int RearmStrikes(HfMod* mod)
{
    uint8_t* record = LocalRecord(mod);
    int n = 0;
    if (record == NULL || *SlotCount(record) > SLOTS_MAX) return 0;
    for (uint32_t i = 0; i < *SlotCount(record); i++) n += StrikeOf(Slots(record)[i].type) != NULL;
    return n;
}

/* Whether any player of the mission brought one of the game's own smoke strikes. */
int SmokeCarried(HfMod* mod)
{
    HfPlayerHistory* history = hf_global_PlayerHistory(mod);
    if (history == NULL) return 0;
    for (uint32_t i = 0; i < history->count && i < 64; i++)
    {
        uint8_t* record = (uint8_t*)history + (size_t)i * RECORD_SIZE;
        for (uint32_t k = 0; k < *SlotCount(record) && k < SLOTS_MAX; k++)
            if (Slots(record)[k].type == HF_STRATAGEM_ORBITAL_SMOKE_STRIKE || Slots(record)[k].type == HF_STRATAGEM_EAGLE_SMOKE_STRIKE) return 1;
    }
    return 0;
}

/* The strikes of one player share their cooldown, as the Eagles do: where the game starts a used one's, it gives the player's other Eagles the
 * same end, and this does it for the Buzzard's. The game keeps more than one history, and calls this for each. */
static HfFn_StartStratagemCooldown g_start_cooldown;
static struct { uint32_t type, others; uint64_t end; } g_shared; /* for the log, which the tick writes */
static void OnCooldown(void* history, uint64_t peer, uint32_t slot, uint8_t stamp, float cooldown)
{
    g_start_cooldown(history, peer, slot, stamp, cooldown);
    if (history == NULL) return;
    for (uint32_t i = 0; i < ((HfPlayerHistory*)history)->count && i < 32; i++)
    {
        uint8_t* record = (uint8_t*)history + (size_t)i * RECORD_SIZE;
        const uint32_t count = *SlotCount(record);
        Slot* slots = Slots(record);
        if (*(uint64_t*)record != peer) continue;
        if (count > SLOTS_MAX || slot >= count || StrikeOf(slots[slot].type) == NULL) return;
        g_shared.type = slots[slot].type;
        g_shared.end = slots[slot].cooldown_end;
        g_shared.others = 0;
        for (uint32_t k = 0; k < count; k++)
        {
            if (k == slot || StrikeOf(slots[k].type) == NULL) continue;
            slots[k].cooldown_end = slots[slot].cooldown_end;
            g_shared.others++;
        }
        return;
    }
}

void SharedCooldownHook(HfMod* mod)
{
    if (hf_hook_StartStratagemCooldown(mod, OnCooldown, &g_start_cooldown, 0) != 0)
        HF_API(mod)->log(mod, "the strikes do not share a cooldown: %s", HF_API(mod)->last_log(mod));
}

/* The game adds a cooldown to the time the call arrives, so the slot holds that time, with whatever a mission does to it. */
float SlotArrival(HfMod* mod, uint32_t type)
{
    HfClock* clock = hf_global_Clock(mod);
    uint8_t* record = LocalRecord(mod);
    if (clock == NULL || record == NULL || *SlotCount(record) > SLOTS_MAX) return -1.0f;
    for (uint32_t i = 0; i < *SlotCount(record); i++)
    {
        const Slot* s = &Slots(record)[i];
        if (s->type == type) return s->arrival > clock->now ? (float)(s->arrival - clock->now) / 1e6f : -1.0f;
    }
    return -1.0f;
}

/* The strikes stay on cooldown until the rearm is over. */
static void Hold(Slot* slots, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++)
        if (StrikeOf(slots[i].type) != NULL || slots[i].type == g_type) slots[i].cooldown_end = g_end;
    g_seen = g_end;
}

static void Begin(HfMod* mod, uint8_t* record, uint64_t now, const char* why)
{
    g_end = now + (uint64_t)(REARM_SECONDS * 1e6f);
    g_empty = 0.0f;
    Hold(Slots(record), *SlotCount(record));
    VoiceRearm(0);
    HF_API(mod)->log(mod, "Buzzard Rearm: begins, %.0f s (%s)", (double)REARM_SECONDS, why);
}

void RearmTick(HfMod* mod, float dt)
{
    static float clock;
    clock += dt;
    if (g_type == 0 || clock < 0.25f) return;
    float passed = clock;
    clock = 0.0f;
    RearmRow(mod);
    HfClock* game_clock = hf_global_Clock(mod);
    uint8_t* record = LocalRecord(mod);
    if (!g_landed || game_clock == NULL || record == NULL || *SlotCount(record) > SLOTS_MAX) return;
    uint64_t now = game_clock->now;
    Slot* slots = Slots(record);
    uint32_t count = *SlotCount(record), strikes = 0, empty = 0, lacking = 0, own = SLOTS_MAX, sample = SLOTS_MAX;
    for (uint32_t i = 0; i < count; i++)
    {
        const Strike* s = StrikeOf(slots[i].type);
        if (slots[i].type == g_type) own = i;
        if (s == NULL) continue;
        strikes++;
        sample = i;
        empty += slots[i].uses == 0;
        lacking += slots[i].uses < s->uses;
    }
    if (strikes == 0) return;
    if (!g_told) /* the ship's Eagle upgrades may count for them now that they are of that kind */
        for (uint32_t i = 0; i < count; i++)
            if (StrikeOf(slots[i].type) != NULL) HF_API(mod)->log(mod, "%s: %u uses, %u as this mod has it", StrikeOf(slots[i].type)->title, slots[i].uses, StrikeOf(slots[i].type)->uses);
    g_told = 1;
    if (g_shared.type != 0)
        HF_API(mod)->log(mod, "%s: its cooldown is over in %.1f s, and that of %u other strike(s) with it", StrikeOf(g_shared.type)->title,
                         ((double)g_shared.end - (double)now) / 1e6, g_shared.others);
    g_shared.type = 0;
    if (g_end != 0 && now >= g_end)
    {
        for (uint32_t i = 0; i < count; i++)
        {
            const Strike* s = StrikeOf(slots[i].type);
            if (s == NULL) continue;
            slots[i].uses = s->uses;
            slots[i].cooldown_end = 0;
        }
        g_end = 0;
        lacking = empty = 0;
        VoiceRearm(1);
        HF_API(mod)->log(mod, "Buzzard Rearm: done, %u strike(s) ready", strikes);
    }
    /* the Rearm's own slot: a copy of a strike's, there only while there is something to rearm */
    if (lacking != 0 && own == SLOTS_MAX && count < SLOTS_MAX)
    {
        own = count;
        slots[own] = slots[sample];
        slots[own].type = g_type;
        slots[own].uses = 0xFFFFFFFFu;
        slots[own].cooldown_end = g_seen = g_end;
        *SlotCount(record) = ++count;
        HF_API(mod)->log(mod, "Buzzard Rearm: offered (slot %u)", own);
    }
    else if (lacking == 0 && own != SLOTS_MAX)
    {
        memmove(&slots[own], &slots[own + 1], (count - 1 - own) * sizeof(Slot));
        memset(&slots[count - 1], 0, sizeof(Slot));
        *SlotCount(record) = --count;
        own = SLOTS_MAX;
    }
    if (g_end != 0)
    {
        Hold(slots, count);
        return;
    }
    /* called: the game put its slot on cooldown */
    if (own != SLOTS_MAX && slots[own].cooldown_end > now + CALLED_AFTER && slots[own].cooldown_end != g_seen)
    {
        Begin(mod, record, now, "called");
        return;
    }
    /* Out of everything: it rearms by itself. The wait lets the last strike's own call finish. */
    g_empty = empty == strikes ? g_empty + passed : 0.0f;
    if (g_empty >= 2.0f) Begin(mod, record, now, "every strike is used up");
}

int RearmThrown(HfMod* mod, uint32_t type)
{
    if (g_type == 0 || type != g_type) return 0;
    HfClock* game_clock = hf_global_Clock(mod);
    uint8_t* record = LocalRecord(mod);
    if (g_end == 0 && game_clock != NULL && record != NULL && *SlotCount(record) <= SLOTS_MAX) Begin(mod, record, game_clock->now, "thrown");
    return 1;
}
