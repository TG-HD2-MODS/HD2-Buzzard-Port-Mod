/* What hellforge-data.json builds, by the names it gives them, and the names of the live game's own that the code uses. */
#pragma once
#define ASSET_PACKAGE "tg/buzzard_port/assets"
#define AIRCRAFT_UNIT "tg/buzzard_port/bomber"
#define GUN_LEFT_UNIT "tg/buzzard_port/gun_left"
#define GUN_RIGHT_UNIT "tg/buzzard_port/gun_right"
#define BOMB_UNIT 0x71E52F800636B336ull /* the vanilla bomb model, which the live mini-nuke wears too */
#define ICON_NUKE "tg/buzzard_port/icons/mini_nuke"
#define ICON_NAPALM "tg/buzzard_port/icons/napalm"
#define ICON_REARM "tg/buzzard_port/icons/rearm"

/* joints of the aircraft (the 32-bit ids of their names) */
#define JOINT_HATCH_LEFT 0x99ADA1F7u
#define JOINT_HATCH_RIGHT 0xAED856A1u
#define JOINT_GUN_LEFT 0x71C16B73u
#define JOINT_GUN_RIGHT 0xFBF861CDu

/* sound events: the aircraft's fly-by, and the mini-nuke's fall and landing */
#define SOUND_FLYBY_START 0x59F111B1u
#define SOUND_FLYBY_STOP 0x1CBA192Bu
#define SOUND_NUKE_FALLING 0x1BF7D148u
#define SOUND_NUKE_LANDED 0xF9C0B6D9u /* its name is not known; a 2 s clip, the length of the fuse, that stops the fall's */
