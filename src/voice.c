/* The Buzzard pilot on the radio. The lines are the live game's own. HellForge's data specs cannot reach them (they are in an
 * archive beside the bundles HellForge reads), so the mod reads them itself, from the player's HELLDIVERS 2 in Steam, once as
 * the game starts. It only ever reads there. voicebank.c makes one sound bank of them, which goes to the game's sound engine
 * from memory. Without them the strikes work as ever, unspoken. */
#include "port.h"
#include "voicebank.h"
#ifdef _WIN32
#include <windows.h>
#undef near
#undef far
#endif

#define VOICE_ARCHIVE "7c221cf5b12213ac" /* the English voices', in the live game's data folder; the clips are in the .stream beside it */
#define VOICE_BANK "content/audio/us/Radio_Buzzard_Pilot_VO"
#define VOICE_CLIP "content/audio/us/%u"
/* The live pilot is heard over a radio channel (a Wwise bus) the older build does not have. The Eagle pilot's takes its place. */
#define PILOT_MIXER 0x0167059Bu
#define BUS_LIVE 0x069E69C4u
#define BUS_EAGLE_PILOT 0x6EBB0A06u
#define DEFAULT_OBJECT 0x4148u /* in the WwiseWorld: a game object (u32) heard everywhere. Unlike a unit's source it is posted on as it is */
#define SOUND_OK 1

typedef int (*BankLoad)(const void* bank, uint32_t size, uint32_t* id);
typedef uint64_t (*VoicePost)(void* world, uint32_t event, void* object, uint64_t flags);

/* Mission Control's lines for the Orbital Smoke Strike, whose copies the strikes are: "Launching smokescreen." and "Deploying
 * smokescreen.", two takes of each. VoiceTick has them stopped as they start. */
static const uint32_t kStockLines[] = {0x06121EB5u, 0x06121EB6u, 0x589E1C81u, 0x589E1C82u};
/* ... and their subtitles. */
static const uint32_t kStockTexts[] = {0x1D3A5089u, 0x13538021u};
#define GUI_API 0x3326308u /* in game.dll: the engine's calls, whose +0x10 names the list with the text lookup */
#define GUI_API_TEXT 0x3E8u
typedef const char* (*TextOf)(uint32_t id);
#define STOP 0 /* AkActionOnEventType_Stop */
#define EVERYWHERE (~0ull) /* on any game object */
#define CURVE_LINEAR 4

typedef int (*EventAction)(uint32_t event, int action, uint64_t object, int32_t fade, int curve, uint32_t playing);

static uint8_t* g_bank; /* the sound engine plays the lines from here, so it stays */
static uint32_t g_size;
static int g_ready;      /* 1: the lines can be played, -1: they cannot */

/* When a line is said, and what it needs. */
typedef enum { SAY_ARRIVE, SAY_ANSWER, SAY_DROP, SAY_HIT, SAY_LEAVE, SAY_BACK } Moment;
enum { AT_TERMINIDS = 1, AT_AUTOMATONS = 2, AT_ILLUMINATE = 4, AT_SIDE = 7, ONLY_BOMBS = 8, NOT_GUNS = 16 };
typedef struct Line { uint32_t event; float seconds; Moment moment; int needs; const char* words; } Line;
#include "lines.h"
#include "sides.h"
#define LINES (sizeof kLines / sizeof kLines[0])

#define ANSWERS_AFTER 0.6f  /* seconds after a call begins */
#define SPEAKS_BEFORE 1.0f  /* seconds before the first bomb leaves; */
#define SPEAKS_LATE 2.5f    /* no later than this after that, if he is still talking */
#define LOOKS_AFTER 1.5f    /* seconds after the last hit, to see what is left */
#define MISSILE_FLIGHT 5.0f
#define ARRIVES_AFTER 6.0f  /* seconds after landing */
#define PAUSE 0.4f          /* between two lines */
#define SIDE_WITHIN 500.0f
#define SEEN 128

/* A call from the pilot's side: what he has said, and which enemies stood where it is about to hit. */
typedef struct Pass { int on, answered, dropped, looked; Call call; uint32_t seen[SEEN], count; } Pass;
static Pass g_passes[8];
static uint8_t g_said[LINES];
static float g_talking;  /* seconds until the line on the radio is over */
static float g_arrives;  /* seconds until he reports in; 0: he has, or nobody has landed */
static int g_landed, g_called, g_leaves, g_back;
static uint32_t g_random = 0x5EAF00Du;

/* ---- where the live game is ------------------------------------------------------------------------------------- */
#ifdef _WIN32
#define PATH_SIZE 1024
typedef struct Found { FILE *main, *stream; } Found;

static FILE* OpenVoice(const wchar_t* library, const wchar_t* ending)
{
    wchar_t path[PATH_SIZE];
    int n = _snwprintf(path, PATH_SIZE, L"%ls\\steamapps\\common\\Helldivers 2\\data\\%hs%ls", library, VOICE_ARCHIVE, ending);
    return n > 0 && n < PATH_SIZE ? _wfopen(path, L"rb") : NULL;
}

static int Try(const wchar_t* library, Found* out)
{
    out->main = OpenVoice(library, L"");
    out->stream = out->main != NULL ? OpenVoice(library, L".stream") : NULL;
    if (out->stream != NULL) return 1;
    if (out->main != NULL) fclose(out->main);
    return 0;
}

/* The game's voice files, in Steam's own folder or in one of its other libraries. The folders are never logged. */
static int FindVoice(Found* out)
{
    wchar_t steam[PATH_SIZE], path[PATH_SIZE], library[PATH_SIZE];
    DWORD size = sizeof steam;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, NULL, steam, &size) != ERROR_SUCCESS)
    {
        size = sizeof steam;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath", RRF_RT_REG_SZ, NULL, steam, &size) != ERROR_SUCCESS) return 0;
    }
    if (Try(steam, out)) return 1;
    int n = _snwprintf(path, PATH_SIZE, L"%ls\\steamapps\\libraryfolders.vdf", steam);
    FILE* list = n > 0 && n < PATH_SIZE ? _wfopen(path, L"rb") : NULL;
    char line[PATH_SIZE], folder[PATH_SIZE];
    int found = 0;
    while (list != NULL && !found && fgets(line, sizeof line, list) != NULL)
    {
        if (!VoiceLibrary(line, folder, sizeof folder)) continue;
        if (MultiByteToWideChar(CP_UTF8, 0, folder, -1, library, PATH_SIZE) > 0) found = Try(library, out);
    }
    if (list != NULL) fclose(list);
    return found;
}

static uint8_t* Allocate(uint32_t size) { return VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }

/* The Wwise plugin's own call. It plays the clips from this memory and copies nothing. */
static BankLoad LoadCall(void)
{
    HMODULE wwise = GetModuleHandleW(L"wwise_pluginw64_release.dll");
    return wwise != NULL ? (BankLoad)(void*)GetProcAddress(wwise, "?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI@Z") : NULL;
}
/* Does to every sound an event has started what the action says. */
static EventAction ActionCall(void)
{
    HMODULE wwise = GetModuleHandleW(L"wwise_pluginw64_release.dll");
    return wwise != NULL ? (EventAction)(void*)GetProcAddress(wwise, "?ExecuteActionOnEvent@SoundEngine@AK@@YA?AW4AKRESULT@@IW4AkActionOnEventType@12@_KHW4AkCurveInterpolation@@I@Z") : NULL;
}
#else /* the tests */
typedef struct Found { FILE *main, *stream; } Found;
extern int TestVoice(FILE** main, FILE** stream);
extern uint8_t* TestAllocate(uint32_t size);
extern int TestLoad(const void* bank, uint32_t size, uint32_t* id);
static int FindVoice(Found* out) { return TestVoice(&out->main, &out->stream); }
static uint8_t* Allocate(uint32_t size) { return TestAllocate(size); }
static BankLoad LoadCall(void) { return TestLoad; }
extern int TestAction(uint32_t event, int action, uint64_t object, int32_t fade, int curve, uint32_t playing);
static EventAction ActionCall(void) { return TestAction; }
#endif

/* The folder in a "path" line of Steam's list of libraries: \t\t"path"\t\t"D:\\Games\\Steam". 0: it is another line. */
int VoiceLibrary(const char* line, char* out, size_t size)
{
    size_t n = 0;
    const char* p = strstr(line, "\"path\"");
    p = p != NULL ? strchr(p + 6, '"') : NULL;
    if (p == NULL) return 0;
    for (p++; *p != 0 && *p != '"' && n + 1 < size; p++)
    {
        if (*p == '\\' && p[1] != 0) p++;
        out[n++] = *p;
    }
    out[n] = 0;
    return *p == '"' && n > 0;
}

static uint64_t ClipName(uint32_t id, void* user)
{
    char name[64];
    snprintf(name, sizeof name, VOICE_CLIP, id);
    return ((const HfApi*)user)->resource_hash(name);
}

void VoiceRead(const HfApi* hf, HfMod* mod)
{
    Found file;
    uint32_t clips = 0;
    const char* why = "HELLDIVERS 2's English voices were not found in Steam";
    if (FindVoice(&file))
    {
        VoiceNames names = {.bank = hf->resource_hash(VOICE_BANK), .type_bank = hf->resource_hash("wwise_bank"), .type_clip = hf->resource_hash("wwise_stream"),
                            .clip = ClipName, .user = (void*)(uintptr_t)hf, .mixer = PILOT_MIXER, .bus_live = BUS_LIVE, .bus_here = BUS_EAGLE_PILOT};
        why = VoiceBankMake(file.main, file.stream, &names, Allocate, &g_bank, &g_size, &clips);
        fclose(file.main);
        fclose(file.stream);
    }
    if (why != NULL) { g_ready = -1; hf->log(mod, "pilot: silent (%s)", why); return; }
    hf->log(mod, "pilot: %u lines read from the live game, %u kB", clips, g_size / 1024);
}

/* Hands the lines to the sound engine, once the game is up and its own banks are loaded. */
static void Load(HfMod* mod)
{
    uint32_t id = 0;
    BankLoad load = LoadCall();
    int result = load != NULL ? load(g_bank, g_size, &id) : 0;
    g_ready = result == SOUND_OK ? 1 : -1;
    HF_API(mod)->log(mod, "pilot: %s (result %d, bank %08x)", g_ready == 1 ? "on the radio" : "silent, the sound engine did not take the lines", result, id);
}

static uint64_t Post(HfMod* mod, uint32_t event)
{
    HfWwiseApi* api = hf_global_WwiseApi(mod);
    HfGame* game = hf_global_Game(mod);
    if (api == NULL || api->post == NULL || game == NULL || game->wwise_world == NULL) return 0;
    uint32_t object = *(uint32_t*)((uint8_t*)game->wwise_world + DEFAULT_OBJECT);
    static uint32_t logged;
    if (object != logged) HF_API(mod)->log(mod, "pilot: speaks from sound object %08x", object);
    logged = object;
    return object != 0 ? ((VoicePost)api->post)(game->wwise_world, event, (void*)(uintptr_t)object, 0) : 0;
}

/* ---- what he says ------------------------------------------------------------------------------------------------ */
static uint32_t Random(uint32_t below)
{
    g_random ^= g_random << 13;
    g_random ^= g_random >> 17;
    g_random ^= g_random << 5;
    return g_random % below;
}

/* Whether a line suits a strike (-1: none) against that side (0: not known). */
static int Suits(const Line* l, Moment moment, int strike, int side)
{
    if (l->moment != moment || ((l->needs & AT_SIDE) != 0 && (l->needs & side) == 0)) return 0;
    int guns = strike >= 0 && g_strikes[strike].rounds != 0, missiles = strike >= 0 && g_strikes[strike].split != 0;
    return !((l->needs & ONLY_BOMBS) && (guns || missiles)) && !((l->needs & NOT_GUNS) && guns);
}

/* One of the lines for this moment, each once before any comes again. */
static int Say(HfMod* mod, Moment moment, int strike, int side)
{
    static const char* const kMoments[] = {"reports in", "answers", "drops", "after the hit", "leaves to rearm", "is back"};
    uint32_t fresh = 0, any = 0;
    if (g_ready != 1 || g_talking > 0.0f) return 0;
    for (size_t i = 0; i < LINES; i++) if (Suits(&kLines[i], moment, strike, side)) { any++; fresh += !g_said[i]; }
    if (any == 0) return 0;
    if (fresh == 0) for (size_t i = 0; i < LINES; i++) if (kLines[i].moment == moment) g_said[i] = 0;
    uint32_t pick = Random(fresh != 0 ? fresh : any);
    for (size_t i = 0; i < LINES; i++)
    {
        if (!Suits(&kLines[i], moment, strike, side) || g_said[i] || pick-- != 0) continue;
        uint64_t id = Post(mod, kLines[i].event);
        g_said[i] = 1;
        g_talking = kLines[i].seconds + PAUSE;
        HF_API(mod)->log(mod, "pilot %s: %08x \"%s\" (sound %llu, 0: not played)", kMoments[moment], kLines[i].event, kLines[i].words, (unsigned long long)id);
        return 1;
    }
    return 0;
}

static uint32_t Look(HfMod* mod, const float centre[3], float radius, HfFoundEntity* out, uint32_t most)
{
    const HfApi* hf = HF_API(mod);
    if (hf->size < offsetof(HfApi, find_entities) + sizeof hf->find_entities || hf->find_entities == NULL) return 0;
    HfEntityQuery q = {.size = sizeof q, .sides = HF_FIND_HOSTILE, .centre = {centre[0], centre[1], centre[2]}, .radius = radius};
    return hf->find_entities(mod, &q, out, most);
}

/* Whose the enemies around the beacon are, going by the nearest that is known. 0: none is. */
static int SideAt(HfMod* mod, const float at[3])
{
    HfFoundEntity found[64];
    uint32_t n = Look(mod, at, SIDE_WITHIN, found, 64);
    for (uint32_t i = 0; i < n; i++)
        for (size_t k = 0; k < sizeof kSides / sizeof kSides[0]; k++) if (kSides[k].resource == found[i].resource) return kSides[k].side;
    return 0;
}

/* When a call's first hit is due and when its last one is over, on its own clock. */
static void HitTimes(const Call* c, float* first, float* last)
{
    const Strike* s = &g_strikes[c->strike];
    *first = s->rounds != 0 ? s->release : s->land;
    *last = s->rounds != 0 ? s->release + StrafeOf(c).seconds + 1.0f : s->land + (float)(s->bombs - 1) * s->land_step + s->fuse + (s->split != 0 ? MISSILE_FLIGHT : 0.0f);
}

/* The ground a call covers, `wider` metres more to every side. */
static uint32_t Under(HfMod* mod, const Call* c, float wider, HfFoundEntity* out, uint32_t most)
{
    const Strike* s = &g_strikes[c->strike];
    float half = 0.5f * (s->rounds != 0 ? c->length : (float)(s->bombs - 1) * s->row), ahead = s->near + half;
    const float centre[3] = {c->beacon[0] + ahead * c->hx, c->beacon[1] + ahead * c->hy, c->beacon[2]};
    return Look(mod, centre, half + s->side + 25.0f + wider, out, most);
}

/* How many of the enemies seen there before are gone. */
static uint32_t Gone(HfMod* mod, const Pass* p)
{
    static HfFoundEntity found[4 * SEEN];
    uint32_t n = Under(mod, &p->call, 60.0f, found, 4 * SEEN), gone = p->count;
    if (n == 4 * SEEN) return 0; /* too many to tell */
    for (uint32_t i = 0; i < p->count; i++)
        for (uint32_t k = 0; k < n; k++) if (found[k].entity == p->seen[i]) { gone--; break; }
    return gone;
}

static void PassTick(HfMod* mod, Pass* p, float dt)
{
    const Strike* s = &g_strikes[p->call.strike];
    float first, last, speaks = s->release - SPEAKS_BEFORE;
    p->call.clock += dt;
    HitTimes(&p->call, &first, &last);
    if (!p->answered && p->call.clock > ANSWERS_AFTER + AFTER_START - s->call_in)
    {
        p->answered = 1;
        if (p->call.clock < speaks - 2.0f && (!g_called || Random(3) == 0)) Say(mod, SAY_ANSWER, (int)p->call.strike, 0);
        g_called = 1;
    }
    if (!p->dropped && p->call.clock >= speaks && (g_talking <= 0.0f || p->call.clock > speaks + SPEAKS_LATE))
    {
        p->dropped = 1;
        Say(mod, SAY_DROP, (int)p->call.strike, SideAt(mod, p->call.beacon));
    }
    if (!p->looked && p->call.clock >= first - 0.1f)
    {
        HfFoundEntity found[SEEN];
        p->looked = 1;
        p->count = Under(mod, &p->call, 0.0f, found, SEEN);
        for (uint32_t i = 0; i < p->count; i++) p->seen[i] = found[i].entity;
    }
    if (p->call.clock < last + LOOKS_AFTER || (g_talking > 0.0f && p->call.clock < last + LOOKS_AFTER + 2.0f)) return;
    uint32_t gone = Gone(mod, p);
    p->on = 0;
    HF_API(mod)->log(mod, "%s: %u of the %u enemies there are gone", s->title, gone, p->count);
    if (gone < (s->fuse != 0.0f ? 1u : 3u)) return;
    if (Random(3) != 0) HF_API(mod)->log(mod, "pilot: says nothing about it this time (he does one time in three)");
    else if (!Say(mod, SAY_HIT, (int)p->call.strike, 0)) HF_API(mod)->log(mod, "pilot: would have said something about it, but could not");
}

/* The game's own text for an id, in the language it is in ("": none). */
static const char* GameText(HfMod* mod, uint32_t id)
{
    const HfApi* hf = HF_API(mod);
    size_t size = 0;
    uintptr_t at = hf->module_base("game.dll", &size);
    if (at == 0 || hf->read(at + GUI_API, &at, 8) != 0 || at == 0 || hf->read(at + 0x10, &at, 8) != 0 || at == 0) return "";
    if (hf->read(at + GUI_API_TEXT, &at, 8) != 0 || at == 0) return "";
    const char* text = ((TextOf)at)(id);
    return text != NULL ? text : "";
}

/* The subtitles of those lines are blank while the lines are stopped, and the game's again after. */
static void HushSubtitles(HfMod* mod, int hush)
{
    enum { TEXTS = sizeof kStockTexts / sizeof kStockTexts[0] };
    static char own[TEXTS][256];
    static int asked, hushed;
    const HfApi* hf = HF_API(mod);
    if (hush == hushed || hf->size < offsetof(HfApi, set_text) + sizeof hf->set_text || hf->set_text == NULL) return;
    hushed = hush;
    for (size_t i = 0; i < TEXTS; i++)
    {
        if (!asked)
        {
            snprintf(own[i], sizeof own[i], "%s", GameText(mod, kStockTexts[i]));
            hf->log(mod, "Mission Control: the subtitle %08x is \"%s\"", kStockTexts[i], own[i]);
        }
        if (own[i][0] == 0) continue; /* could not be put back */
        /* a subtitle may begin with the times it is shown between */
        int done = hf->set_text(mod, kStockTexts[i], !hush ? own[i] : own[i][0] == '{' ? "{0.00->0.01} " : " ");
        if (!asked) hf->log(mod, "Mission Control: the subtitle %08x %s", kStockTexts[i], done == 0 ? "is blank" : "cannot be changed");
    }
    asked = 1;
}

static void StopStockLines(HfMod* mod)
{
    static EventAction act;
    static int asked;
    if (!asked) { asked = 1; act = ActionCall(); HF_API(mod)->log(mod, "Mission Control: the smoke strike's lines %s", act != NULL ? "are stopped" : "cannot be stopped"); }
    if (act == NULL) return;
    for (size_t i = 0; i < sizeof kStockLines / sizeof kStockLines[0]; i++) act(kStockLines[i], STOP, EVERYWHERE, 0, CURVE_LINEAR, 0);
}

/* A strike was called, by this player or another: everyone hears him. */
void VoiceStart(const Call* call)
{
    g_random ^= call->seed != 0 ? call->seed : 1u;
    if (g_random == 0) g_random = 1;
    for (size_t i = 0; i < sizeof g_passes / sizeof g_passes[0]; i++)
    {
        if (g_passes[i].on) continue;
        g_passes[i] = (Pass){.on = 1, .call = *call};
        return;
    }
}

void VoiceRearm(int back) { g_back = back; g_leaves = !back; }

/* This player is on the ground: for the first time in this mission, or on the ship, where he has nothing to report. */
void VoiceLanded(HfMod* mod)
{
    if (HF_API(mod)->game_state(mod) != HF_STATE_MISSION) return;
    if (!g_landed)
    {
        HfClock* clock = hf_global_Clock(mod); /* or he would report in with the same line every time the game is started */
        if (clock != NULL) g_random ^= (uint32_t)(clock->now ^ clock->now >> 32);
        if (g_random == 0) g_random = 1;
        HF_API(mod)->log(mod, "pilot: his dice start at %08x", g_random);
        g_arrives = ARRIVES_AFTER;
    }
    g_landed = 1;
}

void VoiceTick(HfMod* mod, float dt)
{
    const HfApi* hf = HF_API(mod);
    int flying = 0;
    if (g_ready == 0 && g_bank != NULL)
    {
        uint32_t state = hf->game_state(mod);
        if (state == HF_STATE_SHIP || state == HF_STATE_MISSION) Load(mod);
    }
    if (g_talking > 0.0f) g_talking -= dt;
    for (size_t i = 0; i < sizeof g_passes / sizeof g_passes[0]; i++)
    {
        if (g_passes[i].on) PassTick(mod, &g_passes[i], dt);
        flying |= g_passes[i].on;
    }
    /* A call is seen a second after its beacon starts, and Mission Control's line may come before that. So with a Buzzard strike aboard it is kept
     * quiet all along, unless someone brought a smoke strike it belongs to. */
    int hush = flying || (hf->game_state(mod) == HF_STATE_MISSION && RearmStrikes(mod) > 0 && !SmokeCarried(mod));
    if (hush) StopStockLines(mod);
    HushSubtitles(mod, hush);
    if (g_arrives > 0.0f && (g_arrives -= dt) <= 0.0f && !g_called && RearmStrikes(mod) > 0) Say(mod, SAY_ARRIVE, -1, 0);
    if (flying || g_talking > 0.0f) return; /* a rearm begins as the last call is made, before he has dropped it */
    if (g_leaves) { g_leaves = 0; Say(mod, SAY_LEAVE, -1, 0); }
    if (g_back) { g_back = 0; Say(mod, SAY_BACK, -1, 0); }
}

void VoiceClear(void)
{
    memset(g_passes, 0, sizeof g_passes);
    g_talking = g_arrives = 0.0f;
    g_landed = g_called = g_leaves = g_back = 0;
}
