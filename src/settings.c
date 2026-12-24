/* What a player can change in the HellForge editor (F8), on a strike's own page: the strafing run's length and duration, and
 * each strike's explosion. The values are kept between games in a file of this mod's own, outside the mod's folder: a file in
 * there would count as a different mod in co-op. A strafing run's values are its thrower's and go with the call. The
 * explosions are the host's, in the mod's shared table. */
#include <stdlib.h>
#include "port.h"
#ifdef _WIN32
#include <windows.h>
#endif

#define FIELDS 4
#define LOOK_EVERY 0.25f /* seconds */

typedef struct Field { const char *key, *title, *unit; float least, most, step, base, value; } Field;
typedef struct Group
{
    int strike; /* whose page it is on */
    const char *key, *title;
    int count, blast; /* blast: an explosion's, else the strafing run's */
    Field f[FIELDS];
    uint64_t generation, revision; /* 0: not in the editor */
    int report;                    /* the editor is to be told what is in use */
    float used[FIELDS];
    int written, shared;
} Group;

static Group g_groups[1 + STRIKE_COUNT];
static int g_count, g_rows;

/* ---- the file ------------------------------------------------------------------------------------------------ */
#ifdef _WIN32
typedef wchar_t PathChar;
#define PATH_SIZE 400
static int Path(PathChar* out, const PathChar* file) /* never logged: it holds the player's Windows name */
{
    PathChar base[PATH_SIZE - 64];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, PATH_SIZE - 64);
    if (n == 0 || n >= PATH_SIZE - 64) return 0;
    _snwprintf(out, PATH_SIZE, L"%ls\\BuzzardPort", base);
    CreateDirectoryW(out, NULL);
    _snwprintf(out, PATH_SIZE, L"%ls\\BuzzardPort\\%ls", base, file);
    return 1;
}
#define FILE_NAME L"settings.txt"
#define FILE_NEW L"settings.new"
#define Open(path, how) _wfopen(path, L##how)
#define Replace(from, to) (MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING) != 0)
static const HfApi* ProviderApi(void)
{
    HMODULE loader = GetModuleHandleW(L"hellforge_modloader.dll");
    HfProviderApiExport get = loader != NULL ? (HfProviderApiExport)(void*)GetProcAddress(loader, HF_PROVIDER_API_EXPORT) : NULL;
    return get != NULL ? get() : NULL;
}
#else /* the tests */
typedef char PathChar;
#define PATH_SIZE 400
static int Path(PathChar* out, const PathChar* file)
{
    const char* base = getenv("LOCALAPPDATA");
    return base != NULL && snprintf(out, PATH_SIZE, "%s/%s", base, file) < PATH_SIZE;
}
#define FILE_NAME "settings.txt"
#define FILE_NEW "settings.new"
#define Open(path, how) fopen(path, how)
#define Replace(from, to) (rename(from, to) == 0)
extern const HfApi* hellforge_provider_api_v2(void);
static const HfApi* ProviderApi(void) { return hellforge_provider_api_v2(); }
#endif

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

static void Load(HfMod* mod)
{
    PathChar path[PATH_SIZE];
    FILE* file = Path(path, FILE_NAME) ? Open(path, "r") : NULL;
    char line[128], name[128];
    int n = 0;
    if (file == NULL) return;
    while (fgets(line, sizeof line, file) != NULL)
    {
        char* is = strchr(line, '=');
        if (is == NULL) continue;
        *is = 0;
        for (int i = 0; i < g_count; i++)
            for (int k = 0; k < g_groups[i].count; k++)
            {
                Field* f = &g_groups[i].f[k];
                snprintf(name, sizeof name, "%s.%s", g_groups[i].key, f->key);
                float v = strtof(is + 1, NULL);
                if (strcmp(name, line) || !Within(f, v)) continue;
                f->value = v;
                n++;
            }
    }
    fclose(file);
    for (int i = 0; i < g_count; i++)
    {
        Group* g = &g_groups[i];
        float v[FIELDS] = {0};
        for (int k = 0; k < g->count; k++) v[k] = g->f[k].value;
        if (!Fits(g, v)) for (int k = 0; k < g->count; k++) g->f[k].value = g->f[k].base;
    }
    HF_API(mod)->log(mod, "settings: %d changed by the player", n);
}

/* Only what differs from the mod's own is written, so a later build's better numbers reach everybody who left them alone. */
static int Save(void)
{
    PathChar path[PATH_SIZE], fresh[PATH_SIZE];
    FILE* file = Path(path, FILE_NAME) && Path(fresh, FILE_NEW) ? Open(fresh, "w") : NULL;
    if (file == NULL) return 0;
    int ok = 1;
    for (int i = 0; i < g_count; i++)
        for (int k = 0; k < g_groups[i].count; k++)
        {
            const Field* f = &g_groups[i].f[k];
            if (f->value != f->base) ok = fprintf(file, "%s.%s=%.9g\n", g_groups[i].key, f->key, (double)f->value) > 0 && ok;
        }
    return fclose(file) == 0 && ok && Replace(fresh, path);
}

/* ---- the editor ---------------------------------------------------------------------------------------------- */
static HfProviderValue Value(float v) { return (HfProviderValue){.type = HF_PROVIDER_F64, .flags = HF_PROVIDER_PRESENT, .data.f64 = round((double)v * 1000.0) / 1000.0}; }

/* APPLY was pressed: all of the group's changes are taken, or none. */
static int Apply(HfMod* mod, const HfProviderBatch* batch, HfProviderResult* result, void* user)
{
    Group* g = user;
    float v[FIELDS] = {0};
    for (int k = 0; k < g->count; k++) v[k] = g->f[k].value;
    for (uint32_t i = 0; i < batch->count; i++)
    {
        const HfProviderEdit* e = &batch->edits[i];
        int k = 0;
        while (k < g->count && strcmp(g->f[k].key, e->key)) k++;
        if (k == g->count || e->value.type != HF_PROVIDER_F64 || e->value.flags != HF_PROVIDER_PRESENT || !Within(&g->f[k], (float)e->value.data.f64))
        {
            snprintf(result->reason, sizeof result->reason, "out of range");
            return 0;
        }
        v[k] = (float)e->value.data.f64;
    }
    if (!Fits(g, v))
    {
        snprintf(result->reason, sizeof result->reason, "the full damage radius cannot be larger than the outer radius");
        return 0;
    }
    for (int k = 0; k < g->count; k++) g->f[k].value = v[k];
    g->revision = batch->revision + 1;
    g->shared = 0;
    g->report = g->blast; /* a strafing run's are in use from the next call on */
    result->effect = g->blast ? HF_PROVIDER_EFFECT_NOW : HF_PROVIDER_EFFECT_NEXT_USE;
    result->persistence = Save() ? HF_PROVIDER_PERSIST_SAVED : HF_PROVIDER_PERSIST_FAILED;
    HF_API(mod)->log(mod, "%s: %s set to %g %g %g %g%s", g_strikes[g->strike].title, g->title, (double)v[0], (double)v[1], (double)v[2], (double)v[3],
                     result->persistence == HF_PROVIDER_PERSIST_SAVED ? "" : ", but not saved");
    return 1;
}

static void Report(HfMod* mod, Group* g)
{
    HfProviderEdit now[FIELDS];
    memset(now, 0, sizeof now);
    for (int k = 0; k < g->count; k++)
    {
        snprintf(now[k].key, sizeof now[k].key, "%s", g->f[k].key);
        now[k].value = Value(g->used[k]);
    }
    if (g->generation == 0 || HF_API(mod)->provider_report(mod, g->generation, g->revision, (uint32_t)g->count, now)) g->report = 0;
}

static void Register(const HfApi* hf, HfMod* mod, Group* g)
{
    HfProviderField fields[FIELDS];
    HfProviderDef def;
    memset(fields, 0, sizeof fields);
    memset(&def, 0, sizeof def);
    for (int k = 0; k < g->count; k++)
    {
        const Field* f = &g->f[k];
        HfProviderField* out = &fields[k];
        out->size = sizeof *out;
        out->type = HF_PROVIDER_F64;
        out->flags = HF_PROVIDER_EDITABLE | HF_PROVIDER_BOUNDED;
        snprintf(out->key, sizeof out->key, "%s", f->key);
        snprintf(out->title, sizeof out->title, "%s", f->title);
        snprintf(out->unit, sizeof out->unit, "%s", f->unit);
        out->minimum = Value(f->least);
        out->maximum = Value(f->most);
        out->step = Value(f->step);
        out->default_value = Value(f->base);
        out->configured = Value(f->value);
    }
    def.size = sizeof def;
    def.field_count = (uint32_t)g->count;
    snprintf(def.key, sizeof def.key, "%s", g->key);
    snprintf(def.title, sizeof def.title, "%s", g->title);
    def.fields = fields;
    def.apply = Apply;
    def.user = g;
    def.target_kind = HF_PROVIDER_TARGET_EDITOR_PAGE;
    snprintf(def.target_category, sizeof def.target_category, "offensive");
    snprintf(def.target_page, sizeof def.target_page, "mod/%s", g_strikes[g->strike].name);
    g->revision = 1;
    g->generation = hf->provider_register(mod, &def);
    if (g->generation == 0) hf->log(mod, "%s: %s is not in the editor: %s", g_strikes[g->strike].title, g->title, hf->last_log(mod));
}

/* ---- the values ---------------------------------------------------------------------------------------------- */
static void AddField(Group* g, const char* key, const char* title, const char* unit, float least, float most, float step, float base)
{
    g->f[g->count++] = (Field){key, title, unit, least, most, step, base, base};
}

/* After the strikes: a group goes on the page of a stratagem that is there. */
void SettingsAdd(const HfApi* hf, HfMod* mod)
{
    static const char* const keys[STRIKE_COUNT] = {"mini_nuke_blast", "napalm_blast", "200kg_blast", "missile_blast", "round_blast", "smoke_blast", "gas_blast", "500kg_blast"};
    Group* run = &g_groups[g_count++];
    *run = (Group){.strike = STRIKE_STRAFE, .key = "strafing_run", .title = "Strafing run"};
    AddField(run, "length", "Length", "m", STRAFE_LENGTH_LEAST, STRAFE_LENGTH_MOST, 5.0f, STRAFE_LENGTH);
    AddField(run, "duration", "Attack duration", "s", STRAFE_SECONDS_LEAST, STRAFE_SECONDS_MOST, 0.1f, STRAFE_SECONDS);
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        BlastValues b;
        if (!StrikesBlastBase(i, &b)) continue;
        Group* g = &g_groups[g_count++];
        *g = (Group){.strike = i, .key = keys[i], .title = i == STRIKE_STRAFE ? "Round burst" : "Explosion", .blast = 1};
        if (b.percent) AddField(g, "damage", "Damage, of the Eagle's", "%", 0.0f, 1000.0f, 5.0f, b.damage);
        else if (b.damage >= 0.0f) AddField(g, "damage", "Damage", "", 0.0f, 100000.0f, 10.0f, b.damage);
        AddField(g, "inner_radius", "Full damage radius", "m", 0.0f, 100.0f, 0.5f, b.inner);
        AddField(g, "outer_radius", "Outer radius", "m", 0.0f, 100.0f, 0.5f, b.outer);
        AddField(g, "shockwave_radius", "Shockwave radius", "m", 0.0f, 150.0f, 0.5f, b.shockwave);
    }
    Load(mod);
    if (hf->size < offsetof(HfApi, provider_report) + sizeof hf->provider_report || ProviderApi() != hf)
    {
        hf->log(mod, "settings: this HellForge's editor takes no fields from mods");
        return;
    }
    for (int i = 0; i < g_count; i++) if (g_strikes[g_groups[i].strike].type != 0) Register(hf, mod, &g_groups[i]);
}

/* The explosions' rows are there, with the mod's own numbers in them. */
void SettingsRows(void)
{
    g_rows = 1;
    for (int i = 0; i < g_count; i++) g_groups[i].written = 0;
}

/* This player's strafing run, for a call about to go out. */
void SettingsCall(Call* call)
{
    Group* g = &g_groups[0];
    call->length = call->duration = 0.0f;
    if (call->strike != STRIKE_STRAFE) return;
    call->length = g->used[0] = g->f[0].value;
    call->duration = g->used[1] = g->f[1].value;
    g->report = 1;
}

/* Whether a call from another player holds a run that can be flown. */
int SettingsSound(const Call* call)
{
    return call->strike != STRIKE_STRAFE || (Within(&g_groups[0].f[0], call->length) && Within(&g_groups[0].f[1], call->duration));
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
    if ((wait -= dt) > 0.0f) return;
    wait = LOOK_EVERY;
    HfSession s = {sizeof s};
    hf->session(mod, &s);
    int changed = s.version != version;
    version = s.version;
    for (int i = 0; i < g_count; i++)
    {
        Group* g = &g_groups[i];
        float v[FIELDS] = {0};
        if (g->blast && g_rows)
        {
            for (int k = 0; k < g->count; k++) v[k] = g->f[k].value;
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
                g->written = g->report = 1;
            }
        }
        if (g->report) Report(mod, g);
    }
}
