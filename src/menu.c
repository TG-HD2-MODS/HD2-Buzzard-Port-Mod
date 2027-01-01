/* The settings in the Vanilla Plus Megapack's Mod Options Menu (its MODS tab). The pack's DLL gives other mods a C table,
 * `vpm_mom_api(1)`, in the megapacks that have it (0.2); with none loaded, every number stays as the mod has it. The menu
 * keeps what the player chose between games, and may only have read it some time after an option is registered, so each
 * one is looked at again and again, and taken whenever the menu's number changes. */
#include "settings.h"
#ifdef _WIN32
#include <windows.h>
#endif

#define OPTIONS_MAX (GROUPS_MAX * FIELDS)
#define TRY_EVERY 1.0f   /* seconds */
#define LOOK_EVERY 0.25f
#define TRY_FOR 120.0f   /* seconds after the first tick that a menu is waited for */

/* The pack's structures, 112 bytes and a table of 5 calls. */
typedef struct Spec
{
    const char* type;        /* "toggle", "choice" or "slider" */
    const char* label;
    const char* mod;         /* the category's name */
    const char* mod_id;
    const char* description;
    const char* const* choices;
    int32_t count;
    int32_t has_default;
    double def;
    int32_t has_min, has_max, has_step, pad;
    double min, max, step;
    int32_t flags, pad2;
} Spec;
_Static_assert(sizeof(Spec) == 112, "the pack's spec is 112 bytes");

typedef struct Api
{
    uint32_t version, size, spec_size, reserved;
    int (*register_option)(const char* id, const Spec* spec, const char** error);
    int (*get)(const char* id, double* value);
    int (*set)(const char* id, double value, const char** error);
    int (*on_change)(const char* id, void (*fn)(const char*, double, void*), void* user);
    int (*ready)(void);
} Api;

#ifdef _WIN32
static const Api* Find(void)
{
    HMODULE pack = GetModuleHandleW(L"vanilla_plus_megapack.dll");
    typedef const void* (*Get)(int);
    Get get = pack != NULL ? (Get)(void*)GetProcAddress(pack, "vpm_mom_api") : NULL;
    return get != NULL ? get(1) : NULL;
}
#else /* the tests */
extern const void* test_vpm_mom_api(void);
static const Api* Find(void) { return test_vpm_mom_api(); }
#endif

typedef struct Option
{
    char id[80], label[80];
    int group, field;
    int added;
    float seen; /* the menu's number when last looked at */
} Option;
static Option g_options[OPTIONS_MAX];
static int g_option_count;
static const Api* g_api;

static const char* const kShort[STRIKE_COUNT] = {"Mini-Nuke", "Napalm", "200kg", "Pursuit missiles", "Strafing run", "Smoke", "Gas", "500kg"};

static float Tidy(double v) { return (float)(round(v * 1000.0) / 1000.0); }

static void Collect(void)
{
    for (int g = 0; g < g_group_count; g++)
        for (int k = 0; k < g_groups[g].count; k++)
        {
            const Field* f = &g_groups[g].f[k];
            Option* o = &g_options[g_option_count++];
            o->group = g;
            o->field = k;
            o->seen = f->base;
            snprintf(o->id, sizeof o->id, "tg.buzzard_port/%s.%s", g_groups[g].key, f->key);
            snprintf(o->label, sizeof o->label, "%s: %s%s%s%s", kShort[g_groups[g].strike], f->title, f->unit[0] != 0 ? " (" : "", f->unit,
                     f->unit[0] != 0 ? ")" : "");
        }
}

/* One option for the menu. 0: refused, which the log says if it is not tried again. */
static int Add(HfMod* mod, Option* o, int last)
{
    const Group* g = &g_groups[o->group];
    const Field* f = &g->f[o->field];
    const int blast = g->blast;
    Spec spec;
    memset(&spec, 0, sizeof spec);
    spec.type = "slider";
    spec.label = o->label;
    spec.mod = blast ? "Buzzard explosions" : "Buzzard strikes";
    spec.mod_id = blast ? "tg.buzzard_port.explosions" : "tg.buzzard_port.strikes";
    spec.description = blast ? "In co-op, the host's count."
                     : !strcmp(f->key, "call_in") ? "From your next call. The fly-by sound is timed for the normal call-in, so a shorter one makes it late."
                     : "From your next call.";
    spec.has_default = spec.has_min = spec.has_max = spec.has_step = 1;
    spec.def = Tidy(f->base);
    spec.min = Tidy(f->least);
    spec.max = Tidy(f->most);
    spec.step = Tidy(f->step);
    const char* error = NULL;
    if (g_api->register_option(o->id, &spec, &error)) return 1;
    if (last) HF_API(mod)->log(mod, "menu: %s refused: %s", o->id, error != NULL ? error : "no reason given");
    return 0;
}

static void Look(HfMod* mod)
{
    for (int i = 0; i < g_option_count; i++)
    {
        Option* o = &g_options[i];
        Group* g = &g_groups[o->group];
        Field* f = &g->f[o->field];
        double now = 0.0;
        if (!o->added || !g_api->get(o->id, &now)) continue;
        const float v = Tidy(now);
        if (v == Tidy(o->seen) || !(v >= f->least && v <= f->most)) continue;
        o->seen = f->value = v;
        g->shared = 0;
        HF_API(mod)->log(mod, "menu: %s is %g", o->label, (double)v);
    }
}

/* The pack may not take options yet when its DLL is first seen, so those it refuses are offered again for a while. */
void MenuTick(HfMod* mod, float dt)
{
    static float wait, waited, until;
    static int done;
    if ((wait -= dt) > 0.0f) return;
    wait = g_api != NULL ? LOOK_EVERY : TRY_EVERY;
    if (g_api == NULL)
    {
        if (waited > TRY_FOR) return;
        waited += TRY_EVERY;
        const Api* api = Find();
        if (api == NULL || api->version != 1 || api->size < sizeof(Api) || api->spec_size != sizeof(Spec))
        {
            if (waited > TRY_FOR) HF_API(mod)->log(mod, "menu: no Vanilla Plus Megapack with a Mod Options Menu for other mods, so the mod's own numbers count");
            return;
        }
        g_api = api;
        Collect();
        wait = LOOK_EVERY;
    }
    if (!done && (until -= LOOK_EVERY) <= 0.0f)
    {
        until = TRY_EVERY;
        waited += TRY_EVERY;
        const int last = waited > TRY_FOR;
        int added = 0;
        for (int i = 0; i < g_option_count; i++) added += g_options[i].added || (g_options[i].added = Add(mod, &g_options[i], last));
        done = last || added == g_option_count;
        if (done) HF_API(mod)->log(mod, "menu: %d of %d settings are in the Mod Options Menu", added, g_option_count);
    }
    Look(mod);
}
