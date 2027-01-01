/* What a player can change: the strafing run's length and duration, each strike's explosion, its number of bombs and its
 * call-in time. In the Vanilla Plus Megapack's Mod Options Menu (menu.c), which keeps the values between games, or in
 * .settings.txt in the mod's folder, which comes with the mod and is read as the game starts. The mod only reads it. Its
 * name starts with a dot so that HellForge leaves it out of what co-op compares. A number changed in the menu counts over
 * the file. A strafing run's values and the number of bombs are the thrower's and go with the call, and the call-in time is
 * the thrower's too. The explosions are the host's, in the mod's shared table. */
#include <stdlib.h>
#include "port.h"
#include "settings.h"
#ifdef _WIN32
#include <windows.h>
#endif

#define LOOK_EVERY 0.25f /* seconds */

Group g_groups[GROUPS_MAX];
int g_group_count;
static int g_rows;

static int Within(const Field* f, float v) { return v >= f->least && v <= f->most; } /* false for a NaN */

/* An explosion's full damage cannot reach further than its damage does. */
static int Fits(const Group* g, const float v[FIELDS])
{
    float inner = 0.0f, outer = 1e9f;
    for (int i = 0; i < g->count; i++)
    {
        if (!strcmp(g->f[i].key, "inner_radius")) inner = v[i];
        if (!strcmp(g->f[i].key, "outer_radius")) outer = v[i];
    }
    return inner <= outer;
}

/* ---- the values ---------------------------------------------------------------------------------------------- */
static void AddField(Group* g, const char* key, const char* title, const char* unit, float least, float most, float step, float base)
{
    g->f[g->count++] = (Field){key, title, unit, least, most, step, base, base};
}

/* ---- the file ------------------------------------------------------------------------------------------------ */
static FILE* OpenSettings(const char* folder) /* the path is never logged: it may hold the player's Windows name */
{
#ifdef _WIN32
    wchar_t path[1024];
    if (folder == NULL || MultiByteToWideChar(CP_UTF8, 0, folder, -1, path, 1000) == 0) return NULL;
    wcscat(path, L"\\.settings.txt");
    return _wfopen(path, L"r");
#else /* the tests */
    char path[1024];
    if (folder == NULL || snprintf(path, sizeof path, "%s/.settings.txt", folder) >= (int)sizeof path) return NULL;
    return fopen(path, "r");
#endif
}

/* Lines of "group.field=number", spaces allowed. Anything else, or a number out of range, is passed over. */
static void Load(const HfApi* hf, HfMod* mod)
{
    FILE* file = OpenSettings(hf->mod_folder(mod));
    char line[160], name[128];
    int n = 0;
    if (file == NULL) return;
    while (fgets(line, sizeof line, file) != NULL)
    {
        char* is = strchr(line, '=');
        if (is == NULL) continue;
        *is = 0;
        char* key = line + strspn(line, " \t");
        key[strcspn(key, " \t")] = 0;
        char* end;
        const float v = strtof(is + 1, &end);
        if (end == is + 1) continue;
        for (int i = 0; i < g_group_count; i++)
            for (int k = 0; k < g_groups[i].count; k++)
            {
                Field* f = &g_groups[i].f[k];
                snprintf(name, sizeof name, "%s.%s", g_groups[i].key, f->key);
                if (strcmp(name, key)) continue;
                if (!Within(f, v)) { hf->log(mod, "settings: %s in .settings.txt is out of range", name); continue; }
                f->value = v;
                n++;
            }
    }
    fclose(file);
    hf->log(mod, "settings: %d numbers from .settings.txt", n);
}

/* After the strikes, whose numbers are the ones to start from. */
void SettingsAdd(const HfApi* hf, HfMod* mod)
{
    static const char* const keys[STRIKE_COUNT] = {"mini_nuke_blast", "napalm_blast", "200kg_blast", "missile_blast", "round_blast", "smoke_blast", "gas_blast", "500kg_blast"};
    Group* run = &g_groups[g_group_count++];
    *run = (Group){.strike = STRIKE_STRAFE, .key = "strafing_run", .title = "Strafing run"};
    AddField(run, "length", "Length", "m", STRAFE_LENGTH_LEAST, STRAFE_LENGTH_MOST, 5.0f, STRAFE_LENGTH);
    AddField(run, "duration", "Attack duration", "s", STRAFE_SECONDS_LEAST, STRAFE_SECONDS_MOST, 0.1f, STRAFE_SECONDS);
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        BlastValues b;
        if (!StrikesBlastBase(i, &b)) continue;
        Group* g = &g_groups[g_group_count++];
        *g = (Group){.strike = i, .key = keys[i], .title = i == STRIKE_STRAFE ? "Round burst" : "Explosion", .blast = 1};
        if (b.percent) AddField(g, "damage", "Damage, of the Eagle's", "%", 0.0f, 1000.0f, 5.0f, b.damage);
        else if (b.damage >= 0.0f) AddField(g, "damage", "Damage", "", 0.0f, 100000.0f, 10.0f, b.damage);
        AddField(g, "inner_radius", "Full damage radius", "m", 0.0f, 100.0f, 0.1f, b.inner);
        AddField(g, "outer_radius", "Outer radius", "m", 0.0f, 100.0f, 0.1f, b.outer);
        AddField(g, "shockwave_radius", "Shockwave radius", "m", 0.0f, 150.0f, 0.1f, b.shockwave);
    }
    static const char* const calls[STRIKE_COUNT] = {"mini_nuke_call", "napalm_call", "200kg_call", "missile_call", "strafing_call", "smoke_call", "gas_call", "500kg_call"};
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        Group* g = &g_groups[g_group_count++];
        *g = (Group){.strike = i, .key = calls[i], .title = i == STRIKE_STRAFE ? "Call-in" : "Bombs and call-in"};
        if (i == STRIKE_MISSILES) AddField(g, "bombs", "Bursts of 4 missiles", "", 1.0f, MAX_BURSTS, 1.0f, (float)g_strikes[i].bombs);
        else if (i != STRIKE_STRAFE) AddField(g, "bombs", "Bombs dropped", "", 1.0f, MAX_BOMBS, 1.0f, (float)g_strikes[i].bombs);
        AddField(g, "call_in", "Call-in time", "s", CALL_IN_LEAST, CALL_IN_MOST, 1.0f, g_strikes[i].call_in);
    }
    Load(hf, mod);
}

/* The explosions' rows are there, with the mod's own numbers in them. */
void SettingsRows(void)
{
    g_rows = 1;
    for (int i = 0; i < g_group_count; i++) g_groups[i].written = 0;
}

/* A strike's group of bomb count and call-in time. NULL: not added yet. */
static Group* CallGroup(int strike)
{
    for (int i = 0; i < g_group_count; i++) if (!g_groups[i].blast && g_groups[i].strike == strike && g_groups[i].f[g_groups[i].count - 1].key[0] == 'c') return &g_groups[i];
    return NULL;
}

float CallIn(int strike)
{
    const Group* g = CallGroup(strike);
    return g != NULL ? g->f[g->count - 1].value : g_strikes[strike].call_in;
}

/* This player's numbers, for a call about to go out. */
void SettingsCall(Call* call)
{
    Group* g = &g_groups[0];
    const Group* own = CallGroup((int)call->strike);
    call->bombs = call->strike == STRIKE_STRAFE ? 0 : own != NULL ? (uint32_t)(own->f[0].value + 0.5f) : (uint32_t)g_strikes[call->strike].bombs;
    call->length = call->duration = 0.0f;
    if (call->strike != STRIKE_STRAFE) return;
    call->length = g->used[0] = g->f[0].value;
    call->duration = g->used[1] = g->f[1].value;
}

/* Whether a call from another player can be flown. */
int SettingsSound(const Call* call)
{
    if (call->strike == STRIKE_STRAFE) return Within(&g_groups[0].f[0], call->length) && Within(&g_groups[0].f[1], call->duration);
    return call->bombs >= 1 && call->bombs <= (call->strike == STRIKE_MISSILES ? MAX_BURSTS : MAX_BOMBS);
}

/* The host's explosion, when this machine has joined one. 0: there is none, or it makes no sense. */
static int HostsOwn(const HfApi* hf, HfMod* mod, const Group* g, float v[FIELDS])
{
    float got[FIELDS] = {0};
    if (hf->share_get(mod, (uint64_t)g->strike, got, sizeof got) != sizeof got) return 0;
    for (int k = 0; k < g->count; k++) if (!Within(&g->f[k], got[k])) return 0;
    if (!Fits(g, got)) return 0;
    memcpy(v, got, sizeof got);
    return 1;
}

void SettingsTick(HfMod* mod, float dt)
{
    static float wait;
    static uint32_t version;
    const HfApi* hf = HF_API(mod);
    MenuTick(mod, dt);
    if ((wait -= dt) > 0.0f) return;
    wait = LOOK_EVERY;
    HfSession s = {sizeof s};
    hf->session(mod, &s);
    int changed = s.version != version;
    version = s.version;
    for (int i = 0; i < g_group_count; i++)
    {
        Group* g = &g_groups[i];
        float v[FIELDS] = {0};
        if (g->blast && g_rows)
        {
            for (int k = 0; k < g->count; k++) v[k] = g->f[k].value;
            const int first = g->count == FIELDS; /* a damage of its own comes before the radii */
            if (v[first] > v[first + 1]) v[first] = v[first + 1];
            if (changed || s.role != HF_SESSION_HOST) g->shared = 0;
            if (s.role == HF_SESSION_HOST && !g->shared)
            {
                g->shared = 1;
                if (hf->share_set(mod, (uint64_t)g->strike, v, sizeof v) != 0) hf->log(mod, "%s: its explosion was not shared: %s", g_strikes[g->strike].title, hf->last_log(mod));
            }
            if (s.role == HF_SESSION_JOINER) HostsOwn(hf, mod, g, v);
            if (!g->written || memcmp(v, g->used, sizeof v) != 0)
            {
                int k = 0;
                BlastValues b = {.damage = -1.0f};
                if (g->count == FIELDS) b.damage = v[k++];
                b.inner = v[k];
                b.outer = v[k + 1];
                b.shockwave = v[k + 2];
                StrikesBlast(mod, g->strike, &b);
                memcpy(g->used, v, sizeof v);
                g->written = 1;
            }
        }
    }
}
