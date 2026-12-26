/* What settings.c keeps and panel.c shows. */
#pragma once
#include "port.h"

#define FIELDS 4
#define GROUPS_MAX (1 + STRIKE_COUNT)

typedef struct Field { const char *key, *title, *unit; float least, most, step, base, value; } Field;
typedef struct Group
{
    int strike; /* whose it is */
    const char *key, *title;
    int count, blast; /* blast: an explosion's, else the strafing run's */
    Field f[FIELDS];
    float used[FIELDS]; /* what is in use: a joined player's are the host's */
    int written, shared;
} Group;
extern Group g_groups[GROUPS_MAX];
extern int g_group_count;

typedef struct SettingsAsk
{
    uint8_t changed[GROUPS_MAX];
    float v[GROUPS_MAX][FIELDS];
    int taken;
    char answer[160];
} SettingsAsk;
int SettingsAskNow(const SettingsAsk* ask); /* 0: the last one is not answered yet */
int SettingsAnswer(SettingsAsk* out);       /* 1: here it is */
const char* SettingsWrong(const Group* g, const float v[FIELDS]); /* NULL: these can be used */

/* panel.c */
void PanelAdd(const HfApi* hf, HfMod* mod);
