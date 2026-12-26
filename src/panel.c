/* The screen the strikes are changed on: F7 opens and closes it. The strikes are on the left, and what can be changed of the one picked is
 * on the right. Nothing counts until APPLY. HellForge draws it on a thread of its own, so changes are handed to the tick (settings.c). */
#include <stdlib.h>
#include "settings.h"

/* Windows' numbers for the keys */
enum { KEY_BACK = 0x08, KEY_TAB = 0x09, KEY_ENTER = 0x0D, KEY_LEFT = 0x25, KEY_UP, KEY_RIGHT, KEY_DOWN, KEY_DELETE = 0x2E, KEY_F7 = 0x76, KEY_F9 = 0x78 };

#define WIDE 1160.0f
#define HIGH 740.0f
#define LEFT_WIDE 340.0f
#define ROW 62.0f
#define YELLOW HF_RGBA(255, 232, 0, 255)
#define WHITE HF_RGBA(240, 240, 240, 255)
#define GREY HF_RGBA(150, 154, 160, 255)
#define NONE HF_RGBA(0, 0, 0, 0)
#define BOX HF_RGBA(36, 40, 46, 255)
#define BOX_OVER HF_RGBA(58, 64, 72, 255)
#define EDGE HF_RGBA(90, 96, 104, 255)

static float g_v[GROUPS_MAX][FIELDS]; /* as they stand on the screen */
static int g_strike, g_group = -1, g_field; /* picked; g_group -1: no field is */
static char g_typed[16];              /* the number being typed, "": none */
static char g_says[160];
static int g_waiting;                 /* APPLY was pressed */
static float g_held;                  /* seconds a - or + has been held */

static float Tidy(double v) { return (float)(round(v * 1000.0) / 1000.0); }
static int Changed(int g) { for (int k = 0; k < g_groups[g].count; k++) if (g_v[g][k] != g_groups[g].f[k].value) return 1; return 0; }
static void Reread(void) { for (int g = 0; g < g_group_count; g++) for (int k = 0; k < g_groups[g].count; k++) g_v[g][k] = g_groups[g].f[k].value; }

static void Set(int g, int k, double v)
{
    const Field* f = &g_groups[g].f[k];
    g_v[g][k] = Tidy(v < (double)f->least ? (double)f->least : v > (double)f->most ? (double)f->most : v);
    g_says[0] = 0;
}

/* What was typed becomes the field's value. */
static void Take(void)
{
    if (g_typed[0] != 0 && g_group >= 0)
    {
        const Field* f = &g_groups[g_group].f[g_field];
        char* end;
        const double v = strtod(g_typed, &end);
        if (end != g_typed && *end == 0 && v >= (double)f->least && v <= (double)f->most) Set(g_group, g_field, v);
        else snprintf(g_says, sizeof g_says, "%s goes from %g to %g.", f->title, (double)f->least, (double)f->most);
    }
    g_typed[0] = 0;
}

static void Pick(int g, int k) { Take(); g_group = g; g_field = k; }

static void Apply(void)
{
    static SettingsAsk ask;
    int any = 0;
    Take();
    if (g_says[0] != 0) return;
    memset(&ask, 0, sizeof ask);
    for (int g = 0; g < g_group_count; g++) any |= ask.changed[g] = (uint8_t)Changed(g);
    if (!any) { snprintf(g_says, sizeof g_says, "Nothing is changed."); return; }
    memcpy(ask.v, g_v, sizeof g_v);
    if (SettingsAskNow(&ask)) g_waiting = 1;
}

/* The strike picked goes back to the mod's own numbers. */
static void Defaults(void)
{
    g_typed[0] = 0;
    for (int g = 0; g < g_group_count; g++)
        if (g_groups[g].strike == g_strike) for (int k = 0; k < g_groups[g].count; k++) Set(g, k, (double)g_groups[g].f[k].base);
}

/* To the next field of the strike, or the one before. */
static void Walk(int by)
{
    int g = g_group, k = g_field;
    Take();
    for (int left = GROUPS_MAX * FIELDS; left > 0; left--)
    {
        k += by;
        if (g < 0 || k < 0 || k >= g_groups[g].count)
        {
            g = g < 0 ? (by > 0 ? 0 : g_group_count - 1) : (g + by + g_group_count) % g_group_count;
            k = by > 0 ? 0 : g_groups[g].count - 1;
        }
        if (g_groups[g].strike == g_strike && k >= 0) { g_group = g; g_field = k; return; }
    }
}

static void Key(uint32_t key)
{
    const size_t n = strlen(g_typed);
    const int digit = key >= '0' && key <= '9' ? (int)(key - '0') : key >= 0x60 && key <= 0x69 ? (int)(key - 0x60) : -1;
    if (key == KEY_F9) Apply();
    else if (key == KEY_UP || key == KEY_DOWN || key == KEY_TAB) Walk(key == KEY_UP ? -1 : 1);
    else if (g_group < 0) return;
    else if (key == KEY_ENTER) Take();
    else if (key == KEY_LEFT || key == KEY_RIGHT)
    {
        Take();
        Set(g_group, g_field, (double)g_v[g_group][g_field] + (key == KEY_LEFT ? -1.0 : 1.0) * (double)g_groups[g_group].f[g_field].step);
    }
    else if (key == KEY_DELETE) { g_typed[0] = 0; Set(g_group, g_field, (double)g_groups[g_group].f[g_field].base); }
    else if (key == KEY_BACK && n > 0) g_typed[n - 1] = 0;
    else if (n + 1 < sizeof g_typed && (digit >= 0 || ((key == 0x6E || key == 0xBE || key == 0xBC) && strchr(g_typed, '.') == NULL)))
    {
        g_typed[n] = digit >= 0 ? (char)('0' + digit) : '.';
        g_typed[n + 1] = 0;
        g_says[0] = 0;
    }
}

static int Over(const HfInput* in, float x0, float y0, float x1, float y1) { return in->x >= x0 && in->x < x1 && in->y >= y0 && in->y < y1; }

/* A button. 1: it was pressed. */
static int Button(const HfDraw* d, const HfInput* in, float x0, float y0, float x1, float y1, const char* text, float size, HfColour fill, HfColour colour)
{
    const int over = Over(in, x0, y0, x1, y1);
    d->rect(x0, y0, x1, y1, over && fill == BOX ? BOX_OVER : fill, over ? WHITE : EDGE, 2);
    d->text((x0 + x1) / 2, (y0 + y1) / 2, text, size, HF_FACE_TITLE, HF_ALIGN_CENTRE, colour);
    return over && (in->pressed & HF_MOUSE_LEFT) != 0;
}

/* - and +: one step as it is pressed, and more while it is held. */
static double Steps(const HfInput* in, float x0, float y0, float x1, float y1, int pressed, float dt)
{
    if (pressed) { g_held = 0.0f; return 1.0; }
    if (!(in->down & HF_MOUSE_LEFT) || !Over(in, x0, y0, x1, y1)) return 0.0;
    const float before = g_held;
    g_held += dt;
    return g_held < 0.4f ? 0.0 : floor((double)(g_held - 0.4f) / 0.05) - floor((double)fmaxf(before - 0.4f, 0.0f) / 0.05);
}

static void DrawField(const HfDraw* d, const HfInput* in, float dt, int g, int k, float x, float y, float right)
{
    const Field* f = &g_groups[g].f[k];
    const int picked = g_group == g && g_field == k, changed = g_v[g][k] != f->value;
    const float a = right - 330, b = a + 48, c = right - 48, middle = y + 22;
    char text[128];
    d->text(x, y + 14, f->title, 20, HF_FACE_BODY, HF_ALIGN_LEFT, changed ? YELLOW : WHITE);
    snprintf(text, sizeof text, "%g to %g%s%s, %g at first", (double)f->least, (double)f->most, f->unit[0] != 0 ? " " : "", f->unit, (double)f->base);
    d->text(x, y + 38, text, 14, HF_FACE_BODY, HF_ALIGN_LEFT, GREY);
    if (g_groups[g].used[k] != f->value && (g_groups[g].blast ? g_groups[g].written : 0))
    {
        snprintf(text, sizeof text, "the host's: %g", (double)g_groups[g].used[k]);
        d->text(a - 14, middle, text, 14, HF_FACE_BODY, HF_ALIGN_RIGHT, YELLOW);
    }
    const double down = Steps(in, a, y, b, y + 44, Button(d, in, a, y, b, y + 44, "-", 24, BOX, WHITE), dt);
    const double up = Steps(in, c, y, right, y + 44, Button(d, in, c, y, right, y + 44, "+", 24, BOX, WHITE), dt);
    if (down != 0.0 || up != 0.0) { Pick(g, k); Set(g, k, (double)g_v[g][k] + (up - down) * (double)f->step); }
    d->rect(b, y, c, y + 44, BOX, picked ? YELLOW : EDGE, 2);
    if (Over(in, b, y, c, y + 44))
    {
        if (in->pressed & HF_MOUSE_LEFT) Pick(g, k);
        if (in->wheel != 0.0f) { Pick(g, k); Set(g, k, (double)g_v[g][k] + (in->wheel > 0.0f ? 1.0 : -1.0) * (double)f->step); }
    }
    if (g_group == g && g_field == k && g_typed[0] != 0) snprintf(text, sizeof text, "%s_", g_typed);
    else snprintf(text, sizeof text, "%g%s%s", (double)g_v[g][k], f->unit[0] != 0 ? " " : "", f->unit);
    d->text((b + c) / 2, middle, text, 20, HF_FACE_TITLE, HF_ALIGN_CENTRE, changed || picked ? YELLOW : WHITE);
}

static void DrawStrikes(const HfDraw* d, const HfInput* in, float x, float y)
{
    for (int i = 0; i < STRIKE_COUNT; i++, y += 56)
    {
        const int over = Over(in, x, y, x + LEFT_WIDE - 40, y + 48);
        int changed = 0;
        for (int g = 0; g < g_group_count; g++) changed |= g_groups[g].strike == i && Changed(g);
        if (over && (in->pressed & HF_MOUSE_LEFT)) { Take(); g_strike = i; g_group = -1; }
        d->rect(x, y, x + LEFT_WIDE - 40, y + 48, over || g_strike == i ? BOX_OVER : BOX, g_strike == i ? YELLOW : NONE, 2);
        d->text(x + 16, y + 24, g_strikes[i].title, 18, HF_FACE_TITLE, HF_ALIGN_LEFT, g_strike == i ? YELLOW : WHITE);
        if (changed) d->circle(x + LEFT_WIDE - 60, y + 24, 5, YELLOW, NONE, 0);
    }
}

static int Draw(void* user, const HfDraw* d, const HfInput* in, float dt)
{
    static SettingsAsk answer;
    (void)user;
    if (in->closing) return 0;
    if (g_waiting && SettingsAnswer(&answer))
    {
        g_waiting = 0;
        snprintf(g_says, sizeof g_says, "%s", answer.answer);
    }
    for (uint32_t i = 0; i < in->key_count && i < 16; i++) Key(in->keys[i]);
    const float x = (d->width - WIDE) / 2, y = (d->height - HIGH) / 2, side = x + LEFT_WIDE + 10, right = x + WIDE - 32;
    d->rect(x, y, x + WIDE, y + HIGH, HF_RGBA(14, 16, 19, 244), EDGE, 2);
    d->rect(x, y, x + WIDE, y + 6, YELLOW, NONE, 0);
    d->text(x + 32, y + 44, "BUZZARD STRIKES", 32, HF_FACE_TITLE, HF_ALIGN_LEFT, YELLOW);
    d->text(right, y + 44, "F7 or Esc closes this", 16, HF_FACE_BODY, HF_ALIGN_RIGHT, GREY);
    DrawStrikes(d, in, x + 32, y + 88);
    float at = y + 88;
    int any = 0;
    for (int g = 0; g < g_group_count; g++)
    {
        if (g_groups[g].strike != g_strike) continue;
        any = 1;
        d->text(side, at + 10, g_groups[g].title, 20, HF_FACE_TITLE, HF_ALIGN_LEFT, YELLOW);
        d->text(right, at + 10, g_groups[g].blast ? "in co-op, the host's count" : "from your next call", 14, HF_FACE_BODY, HF_ALIGN_RIGHT, GREY);
        at += 34;
        for (int k = 0; k < g_groups[g].count; k++, at += ROW) DrawField(d, in, dt, g, k, side, at, right);
        at += 14;
    }
    if (!any) d->text(side, at + 10, "There is nothing to change on this one.", 18, HF_FACE_BODY, HF_ALIGN_LEFT, GREY);
    const float low = y + HIGH - 76;
    const char* hint = "Click a number and type, or use the arrow keys. Delete puts the first number back.";
    d->text(x + 32, y + HIGH - 104, g_waiting ? "Applying..." : g_says[0] != 0 ? g_says : hint, 16, HF_FACE_BODY, HF_ALIGN_LEFT, g_says[0] != 0 ? YELLOW : GREY);
    if (Button(d, in, right - 220, low, right, low + 48, "APPLY (F9)", 20, YELLOW, HF_RGBA(14, 16, 19, 255))) Apply();
    if (Button(d, in, right - 480, low, right - 236, low + 48, "FIRST NUMBERS", 18, BOX, WHITE)) Defaults();
    return 1;
}

static void Opened(void* user, int open)
{
    static SettingsAsk late;
    (void)user;
    if (!open) return;
    if (SettingsAnswer(&late)) g_waiting = 0;
    g_typed[0] = g_says[0] = 0;
    g_group = -1;
    Reread();
}

void PanelAdd(const HfApi* hf, HfMod* mod)
{
    const HfScreen screen = {.size = sizeof screen, .name = "Buzzard strikes", .key = KEY_F7, .flags = HF_SCREEN_MODAL, .draw = Draw, .opened = Opened};
    Reread();
    if (hf->add_screen(mod, &screen) == 0) hf->log(mod, "settings: the screen on F7 was not added: %s", hf->last_log(mod));
}
