/* The strikes. Each has rows of its own, copied from the closest vanilla ones for their look. The Mini-Nuke's and the Napalm
 * Barrage's are then given the live game's published numbers, and the other three's those that are going round for them (their
 * stratagems are in the live game's files, but not yet in play). What neither gives stays as the vanilla row has it. */
#include "port.h"

#if SHIP_UPGRADES
#define NUKE_USES 2u
#define NUKE_COOLDOWN 22.5f
#define NAPALM_USES 3u
#define OTHER_USES 3u
#define STRAFE_USES 4u
#define SMOKE_USES 4u
#define GAS_USES 3u
#define BIG_USES 2u
#else
#define NUKE_USES 1u
#define NUKE_COOLDOWN 45.0f
#define NAPALM_USES 2u
#define OTHER_USES 2u
#define STRAFE_USES 3u
#define SMOKE_USES 3u
#define GAS_USES 2u
#define BIG_USES 1u
#endif

/* How long a mini-nuke lies in the ground, and how high above its target a bomb's damage starts down the line the bomb is
 * drawn on. The game's own bomb is much faster than what is seen falling, so it is fired late and lands with it. */
#define NUKE_FUSE 0.7f
#define BIG_FUSE 0.8f /* the 500kg bombs', as the Eagle's has it */
#define FIRE_HEIGHT 100.0f

/* Vanilla rows the bombs copy, by projectile type. */
#define BOMB_EAGLE_NAPALM 141u
#define BOMB_EAGLE_500KG 239u
#define BOMB_EAGLE_AIRSTRIKE 170u
#define BOMB_EAGLE_SMOKE 130u
#define BOMB_EAGLE_GAS 188u
#define ROUND_EMANCIPATOR 261u /* the EXO-49's autocannon: the AC-8's has shrapnel */
#define ROCKET_SENTRY HF_PROJECTILE_AMLS4X_ROCKET_SENTRY

/* The guns' muzzles on the aircraft, in metres right, forward and up. They are fixed: the aircraft points its nose. */
#define MUZZLE_SIDE 0.737f
#define MUZZLE_AHEAD 0.302f
#define MUZZLE_UP (-0.454f)

/* The missiles' cases, as a recording of the live game shows them: one burst after another in a line from the beacon on. */
#define CASES 12
#define CASE_EVERY 0.22f    /* seconds between two bursts */
#define CASE_FALLS 1.35f    /* seconds a case falls for */
#define CASE_OPEN 100.0f    /* metres above the beacon it bursts at */
#define CASE_LEAN 0.5f      /* radians off straight down its missiles leave at */
/* A missile that finds no enemy flies on, away from the thrower: metres past its case's burst, and out to the side it left on, that it lands. */
#define GLIDE_AHEAD 60.0f
#define GLIDE_ASIDE 14.0f

/* The strafing run's burst. */
#define STRAFE_EVERY 0.02f /* seconds between two rounds: two guns, each 1,500 a minute */
#define FIRST_AT 3.0f  /* metres past the beacon the first bomb or round comes down: a rise in the ground can catch it that much early */
#define DIVE 38.0f  /* metres the aircraft comes down as it fires, and the most it does in a second */
#define LEAD_LEAST 130.0f /* metres ahead of the aircraft the last round comes down at least, so that it never fires straight down */

/* The fly-by sounds start with the call, which is seen this long into the countdown (main.c), and hold the launch and the guns. */
#define HEARD_FROM 1.05f
#define LAUNCH (-10.0f + HEARD_FROM + 6.7f)
#define GUNS (-9.0f + HEARD_FROM + 7.1f)

/* The first two's flight and pattern are measured from a recording of the live game, by the aircraft's wingspan and the distance the
 * beacon showed. The others fly the same way, with patterns of this mod's own. The bombs of each strike that drops many lie as far
 * apart as leaves no gap between their blasts; the recording had the napalm's closer together along the line. */
Strike g_strikes[STRIKE_COUNT] = {
    [STRIKE_NUKE] = {.title = "Buzzard Mini-Nuke Strike", .uses = NUKE_USES, .cooldown = NUKE_COOLDOWN, .call_in = 10.0f, .linger = 1.0f,
                     .height = 170.0f, .speed = 170.0f, .over = -2.0f, .bombs = 1, .release = -2.07f, .release_step = 0.15f,
                     .land = -NUKE_FUSE, .land_step = 0.25f, .near = 0.0f, .row = 25.0f, .fuse = NUKE_FUSE,
                     .flyby = SOUND_FLYBY_START, .flyby_stop = SOUND_FLYBY_STOP, .incoming = SOUND_NUKE_FALLING, .incoming_at = -NUKE_FUSE - 4.2f},
    [STRIKE_NAPALM] = {.title = "Buzzard Napalm Barrage", .uses = NAPALM_USES, .cooldown = 45.0f, .call_in = 11.0f, .linger = 2.5f,
                       .height = 200.0f, .speed = 110.0f, .over = -0.3f, .bombs = 25, .release = -3.2f, .release_step = 0.03f,
                       .land = -0.55f, .land_step = 0.0625f, .near = FIRST_AT, .row = 2.4f, .side = 14.0f,
                       .flyby = SOUND_FLYBY_START, .flyby_stop = SOUND_FLYBY_STOP, .incoming = SOUND_NAPALM_INCOMING, .incoming_at = -11.0f},
    [STRIKE_BOMBS] = {.title = "Buzzard 200kg Bombing Run", .uses = OTHER_USES, .cooldown = 45.0f, .call_in = 11.0f, .linger = 2.5f,
                      .height = 200.0f, .speed = 110.0f, .over = -0.3f, .bombs = 25, .release = -3.2f, .release_step = 0.03f,
                      .land = -0.55f, .land_step = 0.0625f, .near = FIRST_AT, .row = 3.75f, .side = 18.0f,
                      .flyby = SOUND_FLYBY_START, .flyby_stop = SOUND_FLYBY_STOP, .incoming = SOUND_BOMBS_INCOMING,
                      .incoming_stop = SOUND_BOMBS_INCOMING_STOP, .incoming_at = -0.55f - 9.0f},
    /* The first case leaves as the launch is heard in the fly-by. */
    [STRIKE_MISSILES] = {.title = "Buzzard Pursuit Missile Strike", .uses = OTHER_USES, .cooldown = 45.0f, .call_in = 10.0f, .linger = 2.5f,
                         .height = 200.0f, .speed = 110.0f, .over = LAUNCH + 1.0f, .bombs = CASES, .split = 4, .open = CASE_OPEN, .release = LAUNCH,
                         .release_step = CASE_EVERY, .land = LAUNCH + CASE_FALLS, .land_step = CASE_EVERY, .near = FIRST_AT,
                         .row = 110.0f * CASE_EVERY, .flyby = SOUND_MISSILES_FLYBY_START, .flyby_stop = SOUND_MISSILES_FLYBY_STOP,
                         .incoming = SOUND_MISSILES_INCOMING, .incoming_stop = SOUND_MISSILES_INCOMING_STOP, .incoming_at = LAUNCH - 3.5f},
    /* its height is the one it opens fire at: it dives while it does (FlightAt) */
    [STRIKE_STRAFE] = {.title = "Buzzard Heavy Strafing Run", .uses = STRAFE_USES, .cooldown = 45.0f, .call_in = 9.0f, .linger = 2.5f,
                       .height = 140.0f, .speed = 100.0f, .over = GUNS + 2.35f, .rounds = (int)(STRAFE_SECONDS / STRAFE_EVERY + 0.5f), .release = GUNS,
                       .release_step = STRAFE_EVERY, .near = FIRST_AT,
                       .flyby = SOUND_STRAFE_FLYBY_START, .flyby_stop = SOUND_STRAFE_FLYBY_STOP},
    /* 12 bombs in the time the Napalm Barrage's 25 take */
    [STRIKE_SMOKE] = {.title = "Buzzard Smoke Barrage", .uses = SMOKE_USES, .cooldown = 45.0f, .call_in = 11.0f, .linger = 2.5f,
                      .height = 200.0f, .speed = 110.0f, .over = -0.3f, .bombs = 12, .release = -3.2f, .release_step = 0.06f,
                      .land = -0.55f, .land_step = 0.13f, .near = FIRST_AT, .row = 4.5f, .side = 21.0f,
                      .flyby = SOUND_FLYBY_START, .flyby_stop = SOUND_FLYBY_STOP, .incoming = SOUND_BOMBS_INCOMING,
                      .incoming_stop = SOUND_BOMBS_INCOMING_STOP, .incoming_at = -0.55f - 9.0f},
    [STRIKE_GAS] = {.title = "Buzzard Gas Barrage", .uses = GAS_USES, .cooldown = 45.0f, .call_in = 11.0f, .linger = 2.5f,
                    .height = 200.0f, .speed = 110.0f, .over = -0.3f, .bombs = 12, .release = -3.2f, .release_step = 0.06f,
                    .land = -0.55f, .land_step = 0.13f, .near = FIRST_AT, .row = 4.5f, .side = 21.0f,
                    .flyby = SOUND_FLYBY_START, .flyby_stop = SOUND_FLYBY_STOP, .incoming = SOUND_BOMBS_INCOMING,
                    .incoming_stop = SOUND_BOMBS_INCOMING_STOP, .incoming_at = -0.55f - 9.0f},
    /* the first blast comes as the countdown ends */
    [STRIKE_500KG] = {.title = "Buzzard 500kg Bombing Run", .uses = BIG_USES, .cooldown = 45.0f, .call_in = 11.0f, .linger = 2.5f,
                      .height = 200.0f, .speed = 110.0f, .over = -0.3f, .bombs = 6, .release = -3.2f, .release_step = 0.12f,
                      .land = -BIG_FUSE, .land_step = 0.25f, .fuse = BIG_FUSE, .near = FIRST_AT, .row = 13.5f, .side = 27.0f,
                      .flyby = SOUND_FLYBY_START, .flyby_stop = SOUND_FLYBY_STOP, .incoming = SOUND_BOMBS_INCOMING,
                      .incoming_stop = SOUND_BOMBS_INCOMING_STOP, .incoming_at = -BIG_FUSE - 9.0f},
};

static const Round kRounds[STRIKE_COUNT] = {
    [STRIKE_NUKE] = {500.0f, 5.0f, 0.5f, 50.0f, 500.0f},
    [STRIKE_NAPALM] = {1000.0f, 1.0f, 0.5f, 25.0f, 500.0f},
    [STRIKE_BOMBS] = {1000.0f, 1.0f, 0.5f, 25.0f, 500.0f},
    [STRIKE_MISSILES] = {100.0f, 0.0f, 0.0f, 25.0f, 500.0f},
    [STRIKE_STRAFE] = {900.0f, 1.0f, 0.3f, 30.0f, 400.0f},
    [STRIKE_SMOKE] = {1000.0f, 1.0f, 0.5f, 25.0f, 500.0f},
    [STRIKE_GAS] = {1000.0f, 1.0f, 0.5f, 25.0f, 500.0f},
    [STRIKE_500KG] = {500.0f, 5.0f, 0.5f, 50.0f, 500.0f},
};

#define AS_COPIED (-1)
/* The live game's damage. AS_COPIED: all of it is the vanilla row's. ap: a bomb's by the angle it hits at; an explosion's for its inner, outer and shockwave rings, with
 * the fourth value left as the copied row has it (-1). */
typedef struct DamageSpec
{
    const char* name;
    uint32_t base;
    int32_t damage;
    int ap[4];
    uint32_t demolition, stagger, push;
    struct { uint32_t type; float strength; } status[2];
    uint32_t id;
} DamageSpec;
enum { D_NUKE_HIT, D_NUKE_IMPACT, D_NUKE_BLAST, D_NAPALM_HIT, D_NAPALM_BLAST, D_BOMB_HIT, D_BOMB_BLAST, D_MISSILE_HIT, D_MISSILE_BLAST, D_ROUND_HIT,
       D_ROUND_BLAST, D_CLOUD_HIT, D_BIG_HIT, D_BIG_BLAST, D_COUNT };
static DamageSpec g_damage[D_COUNT] = {
    [D_NUKE_HIT] = {"tg/buzzard_port/mini_nuke_hit", HF_DAMAGE_EAGLE_500KG_BOMB, 2000, {7, 7, 7, 0}, 50, 20, 15, {{0, 0}}, 0},
    [D_NUKE_IMPACT] = {"tg/buzzard_port/mini_nuke_impact", HF_DAMAGE_EAGLE_500KG_BOMB_AND_1_OTHER, 100, {3, 2, 3, -1}, 40, 10, 40, {{0, 0}}, 0},
    [D_NUKE_BLAST] = {"tg/buzzard_port/mini_nuke_blast", HF_DAMAGE_B100_PORTABLE_HELLBOMB_AND_3_OTHERS, 10000, {10, 9, 10, -1}, 60, 50, 100, {{0, 0}}, 0},
    [D_NAPALM_HIT] = {"tg/buzzard_port/napalm_hit", HF_DAMAGE_EAGLE_AIRSTRIKE_AND_4_OTHERS, 1500, {7, 7, 7, 7}, 40, 20, 15, {{0, 0}}, 0},
    [D_NAPALM_BLAST] = {"tg/buzzard_port/napalm_blast", HF_DAMAGE_EAGLE_NAPALM_AIRSTRIKE_AND_2_OTHERS, 250, {3, 2, 3, -1}, 30, 50, 40,
                        {{HF_STATUS_FIRE, 100.0f}, {HF_STATUS_BURNING_HEAVY, 50.0f}}, 0},
    [D_BOMB_HIT] = {"tg/buzzard_port/200kg_hit", HF_DAMAGE_EAGLE_AIRSTRIKE_AND_4_OTHERS, 2000, {7, 7, 7, 0}, 50, 20, 15, {{0, 0}}, 0},
    [D_BOMB_BLAST] = {"tg/buzzard_port/200kg_blast", HF_DAMAGE_EAGLE_AIRSTRIKE_PAYLOAD_IMPACT, 1500, {6, 5, 6, -1}, 50, 50, 40, {{0, 0}}, 0},
    [D_MISSILE_HIT] = {"tg/buzzard_port/missile_hit", HF_DAMAGE_STAX3_W_A_S_P_LAUNCHER_AND_1_OTHER, 200, {6, 6, 6, 0}, 30, 35, 25, {{0, 0}}, 0},
    [D_MISSILE_BLAST] = {"tg/buzzard_port/missile_blast", HF_DAMAGE_STAX3_W_A_S_P_LAUNCHER_FUNCTION_IMPACT, 600, {3, 2, 3, -1}, 30, 25, 50, {{0, 0}}, 0},
    [D_ROUND_HIT] = {"tg/buzzard_port/round_hit", HF_DAMAGE_EXO49_EMANCIPATOR_EXOSUIT_LEFT_GUN_AND_1_OTHER, 450, {5, 5, 5, 0}, 30, 30, 10, {{0, 0}}, 0},
    [D_ROUND_BLAST] = {"tg/buzzard_port/round_blast", HF_DAMAGE_EXO49_EMANCIPATOR_EXOSUIT_ATTACH_TURRET_L_IMPACT, 150, {3, 2, 3, -1}, 40, 40, 40, {{0, 0}}, 0},
    /* not known for the live ones: these are the Eagles' */
    [D_CLOUD_HIT] = {"tg/buzzard_port/smoke_gas_hit", HF_DAMAGE_EAGLE_AIRSTRIKE_AND_4_OTHERS, 1500, {7, 7, 7, 7}, 40, 20, 15, {{0, 0}}, 0},
    [D_BIG_HIT] = {"tg/buzzard_port/500kg_hit", HF_DAMAGE_EAGLE_500KG_BOMB, 2000, {7, 7, 7, 7}, 50, 20, 15, {{0, 0}}, 0},
    /* a row of its own, so that a change in the editor leaves the Eagle's alone */
    [D_BIG_BLAST] = {.name = "tg/buzzard_port/500kg_blast", .base = HF_DAMAGE_EAGLE_500KG_BOMB_AND_1_OTHER_453, .damage = AS_COPIED},
};

typedef struct BlastSpec
{
    const char* name;
    uint32_t base;
    int damage; /* AS_COPIED: the vanilla row's, as are radii of 0 */
    float inner, outer, shockwave;
    uint32_t fire; /* fire_template; 0 leaves the copied row's */
    uint32_t type;
    uint32_t sound; /* the live game's sound event for it; 0 leaves the copied row's */
    uint64_t looks; /* the effect the copied row is known to have, 0: not known */
    uint64_t effect; /* the live game's effect for it, if the older build has none like it */
} BlastSpec;
enum { B_NUKE_IMPACT, B_NUKE_BLAST, B_NAPALM, B_BOMB, B_MISSILE, B_ROUND, B_SMOKE, B_GAS, B_BIG_IMPACT, B_BIG_BLAST, B_COUNT };
static BlastSpec g_blasts[B_COUNT] = {
    [B_NUKE_IMPACT] = {"tg/buzzard_port/mini_nuke_impact", HF_EXPLOSION_EAGLE_500KG_BOMB_PAYLOAD_IMPACT, D_NUKE_IMPACT, 1.0f, 3.0f, 6.0f, 0, 0},
    /* the live strike's package holds the Portable Hellbomb's effect, and its blast has the same numbers */
    [B_NUKE_BLAST] = {"tg/buzzard_port/mini_nuke_blast", HF_EXPLOSION_B100_PORTABLE_HELLBOMB_BEHAVIOR, D_NUKE_BLAST, 17.0f, 25.0f, 45.0f, 0, 0},
    /* The live barrage's package holds the SEAF napalm shell's effect, not the Eagle's. That shell's sounds are in a package
     * HellForge does not load, so the live barrage's own is played (BombLanded). */
    [B_NAPALM] = {"tg/buzzard_port/napalm_blast", HF_EXPLOSION_SEAF_GUN_NAPALM_SHELL_IMPACT, D_NAPALM_BLAST, 1.6f, 8.0f, 10.0f, 4, 0},
    /* the live strike's effect is the Eagle Airstrike's, but for the names of three materials */
    [B_BOMB] = {.name = "tg/buzzard_port/200kg_blast", .base = HF_EXPLOSION_EAGLE_AIRSTRIKE_PAYLOAD_IMPACT, .damage = D_BOMB_BLAST, .inner = 5.3f, .outer = 16.0f, .shockwave = 20.0f,
                .sound = SOUND_BOMB_BLAST, .looks = 0x89B5505E263B09EDull},
    /* the live strike's missile and its effects are the W.A.S.P. launcher's */
    [B_MISSILE] = {.name = "tg/buzzard_port/missile_blast", .base = HF_EXPLOSION_STAX3_W_A_S_P_LAUNCHER_IMPACT, .damage = D_MISSILE_BLAST, .inner = 2.5f, .outer = 5.0f, .shockwave = 7.0f,
                   .sound = SOUND_MISSILE_BLAST, .looks = 0x74CEB90B77ECB16Cull},
    [B_ROUND] = {.name = "tg/buzzard_port/round_blast", .base = HF_EXPLOSION_EXO49_EMANCIPATOR_EXOSUIT_ATTACH_TURRET_L_IMPACT, .damage = D_ROUND_BLAST,
                 .inner = 2.0f, .outer = 4.0f, .shockwave = 5.5f, .sound = SOUND_ROUND_BLAST, .effect = ROUND_BLAST},
    /* the live packages hold the effects of the Eagles' own blasts, clouds and all */
    [B_SMOKE] = {.name = "tg/buzzard_port/smoke_blast", .base = HF_EXPLOSION_EAGLE_SMOKE_STRIKE_PAYLOAD_IMPACT, .damage = AS_COPIED},
    [B_GAS] = {.name = "tg/buzzard_port/gas_blast", .base = HF_EXPLOSION_EAGLE_GAS_AIRSTRIKE_PAYLOAD_IMPACT, .damage = AS_COPIED, .inner = 1.0f, .outer = 12.0f, .shockwave = 15.0f},
    [B_BIG_IMPACT] = {.name = "tg/buzzard_port/500kg_impact", .base = HF_EXPLOSION_EAGLE_500KG_BOMB_PAYLOAD_IMPACT, .damage = AS_COPIED},
    [B_BIG_BLAST] = {.name = "tg/buzzard_port/500kg_blast", .base = HF_EXPLOSION_EAGLE_500KG_BOMB_PAYLOAD_EXPIRY, .damage = D_BIG_BLAST, .inner = 10.0f, .outer = 25.0f, .shockwave = 35.0f},
};

/* ---- rows ---------------------------------------------------------------------------------------------------- */
static uint32_t AddBomb(const HfApi* hf, HfMod* mod, const char* name, uint32_t base, int damage, int blast)
{
    HfProjectile p = {sizeof p};
    p.base = base;
    p.name = name;
    p.damage = g_damage[damage].id;
    p.impact_explosion = p.expiry_explosion = g_blasts[blast].type;
    return hf->add_projectile(mod, &p);
}

static uint32_t AddStratagem(const HfApi* hf, HfMod* mod, StrikeId id, const char* name, const char* description, const char* code,
                             const char* icon, uint32_t traits, uint32_t heading)
{
    /* The beacon calls in an invisible trigger box: the bombs and the aircraft are the mod's. */
    static const uint64_t quiet[1] = {EMPTY_BOX};
    const Strike* st = &g_strikes[id];
    HfStratagem s = {sizeof s};
    s.base = HF_STRATAGEM_ORBITAL_SMOKE_STRIKE;
    s.name = name;
    s.title = st->title;
    s.description = description;
    s.code = code;
    s.icon = icon;
    s.cooldown = st->cooldown;
    s.uses = (int32_t)st->uses;
    s.payload = quiet;
    s.payload_count = 1;
    s.category = HF_CATEGORY_OFFENSIVE;
    s.beam = HF_BEAM_RED;
    s.flags = traits;
    s.selection_category = heading;
    s.selection_order = (int32_t)id;
    return hf->add_stratagem(mod, &s);
}

/* How many of the strikes were added. */
int StrikesAdd(const HfApi* hf, HfMod* mod, uint32_t heading)
{
    for (int i = 0; i < D_COUNT; i++)
    {
        HfDamage d = {sizeof d, g_damage[i].base, g_damage[i].name, 1.0f};
        g_damage[i].id = hf->add_damage(mod, &d);
        if (g_damage[i].id == 0) { hf->log(mod, "%s: not added: %s", g_damage[i].name, hf->last_log(mod)); return 0; }
    }
    for (int i = 0; i < B_COUNT; i++)
    {
        BlastSpec* b = &g_blasts[i];
        HfExplosion e = {sizeof e};
        e.base = b->base;
        e.name = b->name;
        e.damage = b->damage == AS_COPIED ? 0 : g_damage[b->damage].id;
        e.inner_radius = b->inner;
        e.outer_radius = b->outer;
        e.shockwave_radius = b->shockwave;
        b->type = hf->add_explosion(mod, &e);
        if (b->type == 0) hf->log(mod, "%s: not added: %s", b->name, hf->last_log(mod));
    }
    static const struct
    {
        const char* bomb;
        uint32_t base;
        int hit, impact, blast;
        const char *name, *description, *code, *icon;
        uint32_t traits;
    } adds[STRIKE_COUNT] = {
        [STRIKE_NUKE] = {"tg/buzzard_port/mini_nuke_bomb", BOMB_EAGLE_500KG, D_NUKE_HIT, B_NUKE_IMPACT, B_NUKE_BLAST, "tg/buzzard_port/mini_nuke_strike",
            "The Buzzard will drop a single mini-nuke, obliterating almost any target close to impact. Extremely effective.", "ULDDUU",
            ICON_NUKE, HF_TRAIT_EXPLOSIVE | HF_TRAIT_ANTI_TANK},
        [STRIKE_NAPALM] = {"tg/buzzard_port/napalm_bomb", BOMB_EAGLE_NAPALM, D_NAPALM_HIT, B_NAPALM, B_NAPALM, "tg/buzzard_port/napalm_barrage",
            "The Buzzard will drop napalm bombs, creating a massive carpet of fire to halt the enemy.", "ULLRDD",
            ICON_NAPALM, HF_TRAIT_EXPLOSIVE | HF_TRAIT_FIRE},
        [STRIKE_BOMBS] = {"tg/buzzard_port/200kg_bomb", BOMB_EAGLE_AIRSTRIKE, D_BOMB_HIT, B_BOMB, B_BOMB, "tg/buzzard_port/200kg_bombing_run",
            "The Buzzard will drop multiple 200kg bombs, creating a wide carpet of explosions.", "ULRRDD",
            ICON_BOMBS, HF_TRAIT_EXPLOSIVE},
        [STRIKE_MISSILES] = {"tg/buzzard_port/pursuit_missile", ROCKET_SENTRY, D_MISSILE_HIT, B_MISSILE, B_MISSILE, "tg/buzzard_port/pursuit_missile_strike",
            "The Buzzard will drop a barrage of pursuit missiles that automatically disperse and home in on individual targets near the beacon.",
            "ULLDUR", ICON_MISSILES, HF_TRAIT_EXPLOSIVE | HF_TRAIT_ANTI_TANK},
        [STRIKE_STRAFE] = {"tg/buzzard_port/strafing_round", ROUND_EMANCIPATOR, D_ROUND_HIT, B_ROUND, B_ROUND, "tg/buzzard_port/heavy_strafing_run",
            "The Buzzard will perform a heavy strafing run, sweeping the target area with high-caliber autocannon fire.", "ULRLUD",
            ICON_STRAFE, HF_TRAIT_EXPLOSIVE | HF_TRAIT_ARMOR_PIERCING},
        [STRIKE_SMOKE] = {"tg/buzzard_port/smoke_bomb", BOMB_EAGLE_SMOKE, D_CLOUD_HIT, B_SMOKE, B_SMOKE, "tg/buzzard_port/smoke_barrage",
            "The Buzzard will drop smoke bombs, creating a wide screen that hides you from the enemy.", "ULRUDD",
            ICON_SMOKE, HF_TRAIT_EXPLOSIVE},
        [STRIKE_GAS] = {"tg/buzzard_port/gas_bomb", BOMB_EAGLE_GAS, D_CLOUD_HIT, B_GAS, B_GAS, "tg/buzzard_port/gas_barrage",
            "The Buzzard will drop gas bombs, covering a wide area in caustic gas.", "ULRDLU",
            ICON_GAS, HF_TRAIT_EXPLOSIVE | HF_TRAIT_GAS},
        [STRIKE_500KG] = {"tg/buzzard_port/500kg_bomb", BOMB_EAGLE_500KG, D_BIG_HIT, B_BIG_IMPACT, B_BIG_BLAST, "tg/buzzard_port/500kg_bombing_run",
            "The Buzzard will drop a string of 500kg bombs, destroying anything close to them.", "ULRDDD",
            ICON_500KG, HF_TRAIT_EXPLOSIVE | HF_TRAIT_ANTI_TANK},
    };
    int added = 0;
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        Strike* st = &g_strikes[i];
        st->name = adds[i].name;
        st->impact = g_blasts[adds[i].impact].type;
        st->blast = g_blasts[adds[i].blast].type;
        st->bomb = AddBomb(hf, mod, adds[i].bomb, adds[i].base, adds[i].hit, adds[i].impact);
        if (st->bomb != 0 && st->impact != 0 && st->blast != 0)
            st->type = AddStratagem(hf, mod, (StrikeId)i, adds[i].name, adds[i].description, adds[i].code, adds[i].icon, adds[i].traits, heading);
        added += st->type != 0;
        hf->log(mod, "%s: stratagem %u, bomb %u, impact %u, blast %u (0: not added)", st->title, st->type, st->bomb, st->impact, st->blast);
    }
    return added;
}

/* A blast's effect and sound event are at these places of its row, which HellForge does not name. They are only written once a row
 * is seen to hold the very effect it is known to have. */
#define BLAST_EFFECT 0x38
#define BLAST_SOUND 0x40
static void LiveBlasts(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    uint8_t* rows[B_COUNT] = {0};
    int known = 0;
    for (int i = 0; i < B_COUNT; i++)
    {
        uint64_t effect;
        uint32_t sound;
        if (g_blasts[i].type != 0) rows[i] = (uint8_t*)hf->explosion_row(g_blasts[i].type);
        if (rows[i] == NULL) continue;
        memcpy(&effect, rows[i] + BLAST_EFFECT, sizeof effect);
        memcpy(&sound, rows[i] + BLAST_SOUND, sizeof sound);
        known |= g_blasts[i].looks != 0 && effect == g_blasts[i].looks;
        hf->log(mod, "%s: effect %016llx, sound %08x", g_blasts[i].name, (unsigned long long)effect, sound);
    }
    hf->log(mod, known ? "the live game's blast sounds are used" : "the rows' effects are not where they were expected: the older build's blast sounds stay");
    for (int i = 0; known && i < B_COUNT; i++)
    {
        if (rows[i] == NULL) continue;
        if (g_blasts[i].sound != 0) memcpy(rows[i] + BLAST_SOUND, &g_blasts[i].sound, sizeof g_blasts[i].sound);
        if (g_blasts[i].effect != 0) memcpy(rows[i] + BLAST_EFFECT, &g_blasts[i].effect, sizeof g_blasts[i].effect);
    }
}

/* The live missiles' trail takes the place of the copied rocket's: one of two places in its row holds that. */
static void MissileTrail(HfMod* mod, uint8_t* row)
{
    const uint64_t trail = MISSILE_TRAIL;
    uint64_t first, second;
    memcpy(&first, row + 0x60, sizeof first);
    memcpy(&second, row + 0x70, sizeof second);
    memcpy(row + (first != 0 && second == 0 ? 0x60 : 0x70), &trail, sizeof trail);
    HF_API(mod)->log(mod, "missile: the copied rocket's trails were %016llx %016llx", (unsigned long long)first, (unsigned long long)second);
}

static int32_t g_big_damage[2]; /* the 500kg's blast as the vanilla row has it */

/* The live game's numbers, written over the copies once the rows exist. What each copy held is logged. */
void StrikesRows(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    for (int i = 0; i < D_COUNT; i++)
    {
        const DamageSpec* s = &g_damage[i];
        HfDamageInfo* d = (HfDamageInfo*)hf->damage_row(s->id);
        if (d == NULL) { hf->log(mod, "%s: no damage row", s->name); continue; }
        hf->log(mod, "%s: copied damage %d/%d, penetration %u %u %u %u, demolition %u, stagger %u, push %u, status %u x%.1f, %u x%.1f", s->name,
                d->standard_damage, d->durable_damage, d->armor_penetration[0], d->armor_penetration[1], d->armor_penetration[2],
                d->armor_penetration[3], d->demolition, d->stagger, d->push_force, d->status_1_type, (double)d->status_1_strength,
                d->status_2_type, (double)d->status_2_strength);
        if (s->damage == AS_COPIED)
        {
            if (i == D_BIG_BLAST && g_big_damage[0] == 0) { g_big_damage[0] = d->standard_damage; g_big_damage[1] = d->durable_damage; }
            continue;
        }
        d->standard_damage = d->durable_damage = s->damage;
        for (int k = 0; k < 4; k++) if (s->ap[k] >= 0) d->armor_penetration[k] = (uint32_t)s->ap[k];
        d->demolition = s->demolition;
        d->stagger = s->stagger;
        d->push_force = s->push;
        d->status_1_type = s->status[0].type;
        d->status_1_strength = s->status[0].strength;
        d->status_2_type = s->status[1].type;
        d->status_2_strength = s->status[1].strength;
        d->status_3_type = d->status_4_type = 0;
        d->status_3_strength = d->status_4_strength = 0.0f;
        const HfDamageInfo* now = (const HfDamageInfo*)hf->damage_row(s->id);
        hf->log(mod, "%s: now %d/%d, penetration %u %u %u %u, demolition %u", s->name, now->standard_damage, now->durable_damage, now->armor_penetration[0],
                now->armor_penetration[1], now->armor_penetration[2], now->armor_penetration[3], now->demolition);
    }
    for (int i = 0; i < B_COUNT; i++)
    {
        const BlastSpec* s = &g_blasts[i];
        HfExplosionSettings* e = s->type != 0 ? (HfExplosionSettings*)hf->explosion_row(s->type) : NULL;
        if (e == NULL) { hf->log(mod, "%s: no explosion row", s->name); continue; }
        if (s->fire != 0) EXPLOSION_FIRE(e) = s->fire;
        hf->log(mod, "%s: radii %.1f/%.1f/%.1f, damage row %u, fire %u, shrapnel %u", s->name, (double)e->inner_radius, (double)e->outer_radius,
                (double)e->shockwave_radius, e->damage, EXPLOSION_FIRE(e), e->shrapnel_count);
    }
    LiveBlasts(mod);
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        HfProjectileSettings* p = g_strikes[i].bomb != 0 ? (HfProjectileSettings*)hf->projectile_row(g_strikes[i].bomb) : NULL;
        if (p == NULL) { hf->log(mod, "%s: no bomb row", g_strikes[i].title); continue; }
        hf->log(mod, "%s: copied bomb %.0f mm, %.0f m/s, %.0f g, drag %.2f, gravity %.2f, lives %.1f s, arms after %.0f m, ricochets %u, effects %016llx %016llx",
                g_strikes[i].title, (double)PROJECTILE_CALIBRE(p), (double)p->velocity, (double)p->mass, (double)p->drag, (double)p->gravity,
                (double)p->lifetime, (double)p->arming_distance, p->ricochets, (unsigned long long)p->spawn_effect, (unsigned long long)p->flight_effect);
        const Round* r = &kRounds[i];
        p->pellet_count = 1;
        PROJECTILE_CALIBRE(p) = r->calibre;
        p->velocity = r->speed;
        p->mass = r->mass;
        p->drag = r->drag;
        p->gravity = r->gravity;
        p->penetration_slowdown = 0.25f;
        p->arming_distance = 0.0f;
        p->ricochets = 0;
        p->lifetime = 10.0f;
        p->lifetime_variance = 0.0f;
        p->expiry_explosion = 0; /* the mini-nuke's fuse is this mod's (StrikesTick) */
        if (i != STRIKE_MISSILES) continue;
        p->lifetime = 6.0f;
        p->expiry_explosion = p->impact_explosion;
        MissileTrail(mod, (uint8_t*)p);
    }
    SettingsRows();
}

/* The explosion of each strike that a player can change. The smoke's deals no damage and its cloud has a size of its own. */
static const BlastSpec* MainBlast(int strike)
{
    static const int of[STRIKE_COUNT] = {B_NUKE_BLAST, B_NAPALM, B_BOMB, B_MISSILE, B_ROUND, -1, B_GAS, B_BIG_BLAST};
    return of[strike] < 0 ? NULL : &g_blasts[of[strike]];
}

int StrikesBlastBase(int strike, BlastValues* out)
{
    const BlastSpec* b = MainBlast(strike);
    if (b == NULL) return 0;
    *out = (BlastValues){.damage = -1.0f, .inner = b->inner, .outer = b->outer, .shockwave = b->shockwave};
    if (b->damage == AS_COPIED) return 1;
    out->percent = g_damage[b->damage].damage == AS_COPIED;
    out->damage = out->percent ? 100.0f : (float)g_damage[b->damage].damage;
    return 1;
}

void StrikesBlast(HfMod* mod, int strike, const BlastValues* v)
{
    const HfApi* hf = HF_API(mod);
    const BlastSpec* b = MainBlast(strike);
    HfExplosionSettings* e = b != NULL && b->type != 0 ? (HfExplosionSettings*)hf->explosion_row(b->type) : NULL;
    if (e == NULL) return;
    e->inner_radius = v->inner;
    e->outer_radius = v->outer;
    e->shockwave_radius = v->shockwave;
    HfDamageInfo* d = b->damage != AS_COPIED && v->damage >= 0.0f ? (HfDamageInfo*)hf->damage_row(g_damage[b->damage].id) : NULL;
    if (d != NULL && g_damage[b->damage].damage != AS_COPIED) d->standard_damage = d->durable_damage = (int32_t)(v->damage + 0.5f);
    else if (d != NULL)
    {
        d->standard_damage = (int32_t)((float)g_big_damage[0] * v->damage / 100.0f + 0.5f);
        d->durable_damage = (int32_t)((float)g_big_damage[1] * v->damage / 100.0f + 0.5f);
    }
    hf->log(mod, "%s: explosion %.1f/%.1f/%.1f m, damage %d/%d (-1: not its own)", g_strikes[strike].title, (double)e->inner_radius, (double)e->outer_radius,
            (double)e->shockwave_radius, d != NULL ? d->standard_damage : -1, d != NULL ? d->durable_damage : -1);
}

/* How a stratagem arrives, by the Eagle Airstrike's row. An orbital makes the Super Destroyer take up its position first, and anti-air leaves it
 * alone; an Eagle comes at once and is blocked. So the strikes are of the Eagles' kind for all but the two calls that would do an
 * Eagle's work for them: sending the jet, and using up Eagle Rearm (main.c). As a beacon of that kind lands the game plans the way of the jet
 * in the row's payload, and crashes if that is no jet: so they have the Eagle's there, which never comes, and the empty box only for the call that
 * would send it. */
typedef struct Kind { uint32_t delivery, origin; uint64_t payload[1]; } Kind;
static Kind g_eagle, g_orbital = {.payload = {EMPTY_BOX}}; /* the orbital: as the row was copied */
static int g_kinds;             /* 1: both are known. -1: no Eagle's row was found, so they stay orbitals */
#define ROW_LINE 0xE4           /* what Mission Control says as it is called: the Eagles have 0 */

/* One of the game's own rows. 0: it does not read. */
static int StockRow(HfMod* mod, uint32_t type, HfStratagemSettings* out)
{
    const HfApi* hf = HF_API(mod);
    size_t size = 0;
    const uintptr_t game = hf->module_base("game.dll", &size);
    uintptr_t at = 0;
    if (game == 0 || type == 0 || type >= 150 || hf->read(game + ROW_LIST + type * 8u, &at, 8) != 0 || at == 0) return 0;
    return hf->read(at, out, sizeof *out) == 0 && out->type == type;
}

int IsEagle(HfMod* mod, uint32_t type)
{
    HfStratagemSettings row;
    return StockRow(mod, type, &row) && row.delivery == 0 && row.linked_type == HF_STRATAGEM_EAGLE_REARM;
}

static void EagleKind(HfMod* mod, const HfStratagemSettings* mine)
{
    const HfApi* hf = HF_API(mod);
    HfStratagemSettings eagle = {0};
    uint64_t jet = 0;
    if (!IsEagle(mod, HF_STRATAGEM_EAGLE_AIRSTRIKE) || !StockRow(mod, HF_STRATAGEM_EAGLE_AIRSTRIKE, &eagle) || eagle.payload_count == 0 || eagle.payload == 0
        || hf->read((uintptr_t)eagle.payload, &jet, sizeof jet) != 0 || jet == 0 || jet == EMPTY_BOX || mine->delivery != 1)
    {
        g_kinds = -1;
        hf->log(mod, "the Eagle's row or its jet was not found (type %u, kind %u; a strike's kind %u): the strikes come as orbitals", eagle.type, eagle.delivery, mine->delivery);
        return;
    }
    g_kinds = 1;
    g_eagle = (Kind){eagle.delivery, eagle.origin_type, {jet}};
    g_orbital.delivery = mine->delivery;
    g_orbital.origin = mine->origin_type;
    hf->log(mod, "the strikes are of the Eagles' kind: %u from %u, in place of %u from %u; the jet is %016llx, its row's traits %08x", g_eagle.delivery, g_eagle.origin,
            g_orbital.delivery, g_orbital.origin, (unsigned long long)jet, eagle.traits);
}

static volatile int g_held; /* a call to the game that must see orbitals is under way */

static HfStratagemSettings* KindRow(HfMod* mod, uint32_t type)
{
    return g_kinds == 1 && StrikeOf(type) != NULL ? (HfStratagemSettings*)HF_API(mod)->stratagem_row(type) : NULL;
}

/* The kind changes while the payload is a jet: an Eagle's kind is never seen with the box. */
int StrikeAsOrbital(HfMod* mod, uint32_t type)
{
    HfStratagemSettings* row = KindRow(mod, type);
    if (row == NULL || row->delivery != g_eagle.delivery) return 0;
    g_held = 1;
    row->delivery = g_orbital.delivery;
    row->origin_type = g_orbital.origin;
    row->payload = (uint64_t)(uintptr_t)g_orbital.payload;
    return 1;
}

void StrikeAsEagle(HfMod* mod, uint32_t type)
{
    HfStratagemSettings* row = KindRow(mod, type);
    if (row != NULL)
    {
        row->payload = (uint64_t)(uintptr_t)g_eagle.payload;
        row->payload_count = 1;
        row->origin_type = g_eagle.origin;
        row->delivery = g_eagle.delivery;
    }
    g_held = 0;
}

/* The countdown, the time the beacon stays and how it arrives, on the stratagem rows. They appear when a mission loads and are made anew for
 * each, so this looks every tick. */
static void BeaconRows(HfMod* mod)
{
    const HfApi* hf = HF_API(mod);
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        const Strike* s = &g_strikes[i];
        HfStratagemSettings* row = s->type != 0 ? (HfStratagemSettings*)hf->stratagem_row(s->type) : NULL;
        if (row == NULL) continue;
        if (g_kinds == 0 && CallsSeen()) EagleKind(mod, row);
        if (g_kinds == 1 && !g_held && row->delivery != g_eagle.delivery)
        {
            uint32_t line;
            memcpy(&line, (uint8_t*)row + ROW_LINE, sizeof line);
            if (i == 0) hf->log(mod, "%s: kind %u from %u, line %08x", s->title, row->delivery, row->origin_type, line);
            memset((uint8_t*)row + ROW_LINE, 0, sizeof line);
            StrikeAsEagle(mod, s->type);
        }
        const float call_in = CallIn(i);
        if (row->call_in_time == call_in) continue;
        hf->log(mod, "%s: beacon %.1f s and %.1f s after it, now %.1f s", s->title, (double)row->call_in_time, (double)row->linger, (double)call_in);
        row->call_in_time = call_in;
        row->linger = s->linger;
    }
}

/* ---- packages ------------------------------------------------------------------------------------------------ */
/* What holds the effects the copied rows play. */
static const uint64_t kPackages[] = {
    0xDE456F55554ABB56ull, /* Eagle Napalm Airstrike */
    0x9BC33B7058A2BD5Aull, /* Eagle 500kg Bomb */
    0x23BB68BD2E366FDFull, /* Eagle Smoke Strike */
    0xD2CEBF1FEDB86A19ull, /* Eagle Gas Airstrike */
    0x346D785D6CA13FF4ull, /* the Portable Hellbomb */
    0x1E33CC1600FF38F3ull, /* Eagle Airstrike */
    0x5795E99A988D10B7ull, /* the W.A.S.P. launcher: also a case of missiles bursting */
    0x530BB611A14B6CE3ull, /* the Spear: the missiles' trail */
    0xE72D3E9B05C3DB0Bull, /* the EXO-49's autocannon and its blast */
    0x54DC633A67BAA93Dull,
};
#define PACKAGES (sizeof kPackages / sizeof kPackages[0])

static int g_own_loaded; /* this mod's own, which holds what the rounds' blast shows */

static void HoldPackages(HfMod* mod, float dt)
{
    static float clock = 1.0f;
    static int state[PACKAGES + 1];
    const HfApi* hf = HF_API(mod);
    const char* own = ASSET_PACKAGE;
    clock += dt;
    if (clock < 1.0f) return;
    clock = 0.0f;
    for (size_t i = 0; i < PACKAGES + (own != NULL); i++)
    {
        if (state[i] == HF_PACKAGE_RESIDENT) continue;
        int r = hf->load_package(mod, i < PACKAGES ? kPackages[i] : hf->resource_hash(own));
        if (r != state[i])
            hf->log(mod, "package %016llx: %s", (unsigned long long)(i < PACKAGES ? kPackages[i] : hf->resource_hash(own)),
                    r == HF_PACKAGE_RESIDENT ? "loaded" : r == HF_PACKAGE_LOADING ? "loading" : hf->last_log(mod));
        state[i] = r;
        if (i == PACKAGES) g_own_loaded = r == HF_PACKAGE_RESIDENT;
    }
}

/* ---- bombs --------------------------------------------------------------------------------------------------- */
typedef struct Sortie { int active, next; Call call; } Sortie; /* the call's clock runs on in it */
static Sortie g_sorties[8];
typedef struct Fuse { int active; uint32_t strike; float t, at[3]; } Fuse; /* a bomb lying in the ground */
static Fuse g_fuses[64];
static struct { int on, strike; float t, expected, at[3]; } g_check[STRIKE_COUNT]; /* where a call's first bomb is due, for the log */

void StrikesClear(void)
{
    memset(g_sorties, 0, sizeof g_sorties);
    memset(g_fuses, 0, sizeof g_fuses);
    memset(g_check, 0, sizeof g_check);
}

void StrikesStart(HfMod* mod, const Call* call)
{
    for (size_t i = 0; i < sizeof g_sorties / sizeof g_sorties[0]; i++)
    {
        if (g_sorties[i].active) continue;
        g_sorties[i] = (Sortie){.active = 1, .call = *call};
        return;
    }
    HF_API(mod)->log(mod, "%s: eight strikes are under way, so this one is dropped", g_strikes[call->strike].title);
}

/* -1 to 1, the same for the same bomb of the same call */
static float Scatter(uint32_t seed, uint32_t n)
{
    uint32_t h = (seed ^ (n * 0x9E3779B9u)) * 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFu) / 32767.5f - 1.0f;
}

/* Where and when one bomb (or case of missiles) of a call leaves the aircraft and lands. The columns come middle, right, left, so the first
 * lands ahead of the beacon. */
void BombFall(const Call* c, int n, Fall* out)
{
    const Strike* s = &g_strikes[c->strike];
    float i = (float)n, jitter = s->side > 0.0f ? 1.0f : 0.0f;
    float along = s->near + i * s->row + jitter * Scatter(c->seed, (uint32_t)n);
    float right = s->side * (float)(n % 3 == 0 ? 0 : 3 - 2 * (n % 3)) + jitter * Scatter(c->seed, (uint32_t)n + 100u);
    out->release = s->release + i * s->release_step;
    out->land = s->land + i * s->land_step;
    float bay = s->speed * (out->release - s->over);
    for (int k = 0; k < 2; k++)
    {
        const float h[2] = {c->hx, c->hy}, side[2] = {c->hy, -c->hx};
        out->to[k] = c->beacon[k] + along * h[k] + right * side[k];
        out->from[k] = c->beacon[k] + bay * h[k];
    }
    out->to[2] = c->beacon[2] + s->open;
    out->from[2] = c->beacon[2] + s->height;
}

/* A call's strafing run. The guns keep their rate, so firing for longer is more rounds, and a longer line spreads them out. It
 * comes down as far as it can without diving steeper than a run of one second does. If it would fly over its last targets
 * before it is done, all of its flight comes later. */
Strafe StrafeOf(const Call* c)
{
    const Strike* s = &g_strikes[STRIKE_STRAFE];
    Strafe out = {.rounds = (int)(c->duration / STRAFE_EVERY + 0.5f), .seconds = c->duration, .drop = DIVE * (c->duration < 1.0f ? c->duration : 1.0f)};
    out.row = c->length / (float)out.rounds;
    float last = s->near + c->length - s->speed * (s->release + c->duration - s->over);
    out.over = s->over + (last < LEAD_LEAST ? (LEAD_LEAST - last) / s->speed : 0.0f);
    return out;
}

float OverAt(const Call* c) { return g_strikes[c->strike].rounds != 0 ? StrafeOf(c).over : g_strikes[c->strike].over; }

/* The aircraft's height above the beacon and its climb on a strafing run, `t` seconds after it opens fire. It comes in level,
 * dives at an even rate while it fires, and pulls up. */
static void DiveAt(const Strike* s, const Strafe* run, float t, float* height, float* climb)
{
    const float ease = 1.6f, fall = -run->drop / run->seconds, rise = 30.0f, end = s->height - run->drop;
    if (t < 0.0f)
    {
        float u = t < -ease ? 0.0f : 1.0f + t / ease; /* how far into the push over it is */
        *climb = fall * u;
        *height = s->height - 0.5f * fall * ease * (1.0f - u * u); /* it comes in this much higher */
    }
    else if (t < run->seconds) { *climb = fall; *height = s->height + fall * t; }
    else
    {
        float after = t - run->seconds, u = after < ease ? after : ease;
        *climb = fall + (rise - fall) * u / ease;
        *height = end + fall * u + 0.5f * (rise - fall) * u * u / ease + rise * (after - u);
    }
}

/* The aircraft flies level over the beacon. On a strafing run its nose follows its path, and the place its rounds are to hit
 * while it fires. */
void FlightAt(const Call* c, float clock, Flight* out)
{
    const Strike* s = &g_strikes[c->strike];
    const Strafe run = s->rounds != 0 ? StrafeOf(c) : (Strafe){.over = s->over};
    float d = s->speed * (clock - run.over), height = s->height, climb = 0.0f; /* d: metres past the beacon */
    if (s->rounds != 0) DiveAt(s, &run, clock - s->release, &height, &climb);
    out->at[0] = c->beacon[0] + d * c->hx;
    out->at[1] = c->beacon[1] + d * c->hy;
    out->at[2] = c->beacon[2] + height + BAY_DROP;
    float ahead = 1.0f, up = climb / s->speed;
    if (s->rounds != 0)
    {
        float t = clock - s->release, turn = 0.6f; /* seconds it takes to bring the nose on, and to let it go */
        float on = t < 0.0f ? 1.0f + t / turn : t < run.seconds ? 1.0f : 1.0f - (t - run.seconds) / turn;
        float at = t < 0.0f ? 0.0f : t < run.seconds ? t : run.seconds;
        float lead = s->near + run.row * at / s->release_step - s->speed * (s->release + at - run.over);
        float drop, unused;
        DiveAt(s, &run, at, &drop, &unused);
        on = on < 0.0f ? 0.0f : on * on * (3.0f - 2.0f * on);
        up += on * (-(drop + BAY_DROP) / lead - up);
    }
    float length = sqrtf(ahead * ahead + up * up);
    out->forward[0] = c->hx * ahead / length;
    out->forward[1] = c->hy * ahead / length;
    out->forward[2] = up / length;
}

/* Works out how to fire a bomb's damage down its line: from where, which way, and how long it takes. 0: no arc. */
static int FireLine(uint32_t strike, const Fall* f, float from[3], float dir[3], float* seconds)
{
    float part = FIRE_HEIGHT / (f->from[2] - f->to[2]), arc[2];
    for (int k = 0; k < 3; k++) from[k] = f->to[k] + (f->from[k] - f->to[k]) * part;
    float fx = f->to[0] - from[0], fy = f->to[1] - from[1], flat = sqrtf(fx * fx + fy * fy);
    int ok = ArcAim(&kRounds[strike], flat, FIRE_HEIGHT, arc, seconds);
    if (flat < 0.01f) flat = 0.01f;
    dir[0] = fx / flat * arc[0];
    dir[1] = fy / flat * arc[0];
    dir[2] = arc[1];
    return ok;
}

/* A call's first bomb or round is on its way: where and when it is due is checked against its blast. */
static void Expect(HfMod* mod, const Sortie* s, int answer, const float at[3], float seconds)
{
    g_check[s->call.strike].on = 1;
    g_check[s->call.strike].t = 0.0f;
    g_check[s->call.strike].expected = seconds;
    memcpy(g_check[s->call.strike].at, at, sizeof g_check[0].at);
    HF_API(mod)->log(mod, "%s: the first answered %d, due at %.1f %.1f %.1f in %.2f s, clock %.2f", g_strikes[s->call.strike].title, answer, (double)at[0],
                     (double)at[1], (double)at[2], (double)seconds, (double)s->call.clock);
}

/* 0: it is not time for this bomb yet, or packages are still loading and it is tried again. */
static int DropBomb(HfMod* mod, const Sortie* s)
{
    const HfApi* hf = HF_API(mod);
    const Strike* st = &g_strikes[s->call.strike];
    Fall f;
    float from[3], dir[3], seconds = 0.0f;
    BombFall(&s->call, s->next, &f);
    if (s->call.clock < f.land - 1.0f) return 0; /* the arc is only worked out when it may be needed */
    int ok = FireLine(s->call.strike, &f, from, dir, &seconds);
    if (s->call.clock < f.land - seconds) return 0;
    if (!ok) hf->log(mod, "%s: bomb %d has no arc to its target", st->title, s->next);
    int r = hf->spawn_projectile(mod, st->bomb, from, dir);
    if (r == HF_ACT_WAITING) return 0;
    if (s->next == 0) Expect(mod, s, r, f.to, seconds);
    if (r == 0) hf->log(mod, "%s: bomb %d refused: %s", st->title, s->next, hf->last_log(mod));
    return 1;
}

/* A falling case bursts: its missiles go down and out to all sides, and missiles.c steers them. Each has a place on the ground
 * further along the line, for when it finds no enemy. 0: not yet, or tried again. */
static int LetOut(HfMod* mod, const Sortie* s)
{
    const HfApi* hf = HF_API(mod);
    const Strike* st = &g_strikes[s->call.strike];
    int from_case = s->next / st->split, which = s->next % st->split;
    Fall f;
    BombFall(&s->call, from_case, &f);
    if (s->call.clock < f.land) return 0;
    float off = CASE_LEAN + 0.1f * Scatter(s->call.seed, (uint32_t)s->next + 200u);
    float turn = 6.2831853f * (float)which / (float)st->split + 1.6f * Scatter(s->call.seed, (uint32_t)from_case + 300u);
    const float dir[3] = {sinf(off) * cosf(turn), sinf(off) * sinf(turn), -cosf(off)};
    const float from[3] = {f.to[0] + dir[0], f.to[1] + dir[1], f.to[2] + dir[2]};
    const float ground[3] = {f.to[0] + GLIDE_AHEAD * s->call.hx + GLIDE_ASIDE * cosf(turn), f.to[1] + GLIDE_AHEAD * s->call.hy + GLIDE_ASIDE * sinf(turn), s->call.beacon[2]};
    int r = hf->spawn_projectile(mod, st->bomb, from, dir);
    if (r == HF_ACT_WAITING) return 0;
    if (r != 0) MissileLaunched(ground);
    if (s->next == 0) hf->log(mod, "%s: first missile answered %d at clock %.2f", st->title, r, (double)s->call.clock);
    if (r == 0) hf->log(mod, "%s: missile %d refused: %s", st->title, s->next, hf->last_log(mod));
    return 1;
}

/* A round leaves one of the two guns, by turns, for its place on the ground. 0: not yet, or tried again. */
static int FireRound(HfMod* mod, const Sortie* s)
{
    const HfApi* hf = HF_API(mod);
    const Strike* st = &g_strikes[s->call.strike];
    if (!g_own_loaded) return 0;
    float n = (float)s->next, when = st->release + n * st->release_step, arc[2], seconds = 0.0f;
    if (s->call.clock < when) return 0;
    Flight f;
    FlightAt(&s->call, when, &f);
    const float side[2] = {s->call.hy, -s->call.hx}, gun = s->next % 2 == 0 ? MUZZLE_SIDE : -MUZZLE_SIDE;
    float flat = sqrtf(f.forward[0] * f.forward[0] + f.forward[1] * f.forward[1]);
    float along = st->near + n * StrafeOf(&s->call).row + 1.5f * Scatter(s->call.seed, (uint32_t)s->next), across = gun + 2.5f * Scatter(s->call.seed, (uint32_t)s->next + 100u);
    const float up[3] = {-f.forward[2] * s->call.hx, -f.forward[2] * s->call.hy, flat};
    float from[3], to[3] = {s->call.beacon[0] + along * s->call.hx + across * side[0], s->call.beacon[1] + along * s->call.hy + across * side[1], s->call.beacon[2]};
    for (int k = 0; k < 3; k++) from[k] = f.at[k] + MUZZLE_AHEAD * f.forward[k] + MUZZLE_UP * up[k] + (k < 2 ? gun * side[k] : 0.0f);
    float x = to[0] - from[0], y = to[1] - from[1], lead = sqrtf(x * x + y * y);
    if (!ArcAim(&kRounds[STRIKE_STRAFE], lead, from[2] - to[2], arc, &seconds)) hf->log(mod, "%s: round %d has no arc to its target", st->title, s->next);
    const float dir[3] = {x / lead * arc[0], y / lead * arc[0], arc[1]};
    int r = hf->spawn_projectile(mod, st->bomb, from, dir);
    if (r == HF_ACT_WAITING) return 0;
    if (s->next == 0) Expect(mod, s, r, to, seconds);
    if (r == 0) hf->log(mod, "%s: round %d refused: %s", st->title, s->next, hf->last_log(mod));
    return 1;
}

/* How many projectiles a strike sends down, and the next of them. */
static int Shots(const Call* c)
{
    const Strike* s = &g_strikes[c->strike];
    return s->rounds != 0 ? StrafeOf(c).rounds : (int)c->bombs * (s->split != 0 ? s->split : 1);
}
static int Next(HfMod* mod, const Sortie* s)
{
    const Strike* st = &g_strikes[s->call.strike];
    return st->rounds != 0 ? FireRound(mod, s) : st->split != 0 ? LetOut(mod, s) : DropBomb(mod, s);
}

/* A bomb with a fuse goes off. 0: try again. */
static int Detonate(HfMod* mod, const Fuse* f)
{
    const HfApi* hf = HF_API(mod);
    int r = hf->spawn_explosion(mod, g_strikes[f->strike].blast, f->at);
    if (r == HF_ACT_WAITING) return 0;
    if (r != 0) hf->log(mod, "%s: went off (%d)", g_strikes[f->strike].title, r);
    else hf->log(mod, "%s: the blast was refused: %s", g_strikes[f->strike].title, hf->last_log(mod));
    return 1;
}

/* A bomb with a fuse is in the ground. A joined player's machine sees it lie there; the host's sets it off. */
static void LightFuse(HfMod* mod, uint32_t strike, const float at[3])
{
    static const float down[3] = {0.0f, 0.0f, -1.0f};
    for (size_t i = 0; IsHost(mod) && i < sizeof g_fuses / sizeof g_fuses[0]; i++)
    {
        if (g_fuses[i].active) continue;
        g_fuses[i] = (Fuse){1, strike, g_strikes[strike].fuse, {at[0], at[1], at[2]}};
        break;
    }
    BombLies(mod, strike, at, down, g_strikes[strike].fuse);
}

/* An explosion was asked for: the impact of a bomb with a fuse lights it, and a call's first bomb is checked against its aim. */
void StrikesExplosion(HfMod* mod, const HfExplosionEvent* e)
{
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        if (g_strikes[i].impact == 0 || e->type != g_strikes[i].impact) continue;
        if (g_check[i].on)
        {
            g_check[i].on = 0;
            HF_API(mod)->log(mod, "%s: the first landed after %.2f s (due in %.2f), off by %.1f %.1f %.1f m", g_strikes[i].title, (double)g_check[i].t,
                             (double)g_check[i].expected, (double)(e->position[0] - g_check[i].at[0]), (double)(e->position[1] - g_check[i].at[1]),
                             (double)(e->position[2] - g_check[i].at[2]));
        }
        BombLanded(mod, (uint32_t)i, e->position);
        if (g_strikes[i].fuse > 0.0f) LightFuse(mod, (uint32_t)i, e->position);
    }
}

void StrikesTick(HfMod* mod, float dt)
{
    HoldPackages(mod, dt);
    BeaconRows(mod);
    for (int i = 0; i < STRIKE_COUNT; i++)
    {
        if (!g_check[i].on) continue;
        g_check[i].t += dt;
        if (g_check[i].t < g_check[i].expected + 3.0f) continue;
        g_check[i].on = 0;
        HF_API(mod)->log(mod, "%s: the first's impact was never seen", g_strikes[i].title);
        if (g_strikes[i].fuse > 0.0f) LightFuse(mod, (uint32_t)i, g_check[i].at); /* so the strike is never a dud */
    }
    for (size_t i = 0; i < sizeof g_fuses / sizeof g_fuses[0]; i++)
    {
        if (!g_fuses[i].active || (g_fuses[i].t -= dt) > 0.0f) continue;
        if (Detonate(mod, &g_fuses[i])) g_fuses[i].active = 0;
    }
    for (size_t i = 0; i < sizeof g_sorties / sizeof g_sorties[0]; i++)
    {
        Sortie* s = &g_sorties[i];
        if (!s->active) continue;
        const Strike* st = &g_strikes[s->call.strike];
        s->call.clock += dt;
        while (s->next < Shots(&s->call) && Next(mod, s)) s->next++;
        if (s->next >= Shots(&s->call)) s->active = 0;
        else if (s->call.clock > 30.0f)
        {
            HF_API(mod)->log(mod, "%s: given up after 30 s, its packages never loaded", st->title);
            s->active = 0;
        }
    }
}
