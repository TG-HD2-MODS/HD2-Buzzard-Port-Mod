/* What settings.c keeps and menu.c shows. */
#pragma once
#include "port.h"

#define FIELDS 4
#define GROUPS_MAX (1 + 2 * STRIKE_COUNT)

typedef struct Field { const char *key, *title, *unit; float least, most, step, base, value; } Field;
typedef struct Group
{
    int strike; /* whose it is */
    const char *key, *title;
    int count, blast; /* blast: an explosion's, else the strafing run's or a strike's bombs and call-in */
    Field f[FIELDS];
    uint64_t generation, revision; /* the editor's. 0: not in the editor */
    int report;         /* the editor is to be told what is in use */
    float used[FIELDS]; /* what is in use: a joined player's are the host's */
    int written, shared;
} Group;
extern Group g_groups[GROUPS_MAX];
extern int g_group_count;

/* menu.c */
void MenuTick(HfMod* mod, float dt);
