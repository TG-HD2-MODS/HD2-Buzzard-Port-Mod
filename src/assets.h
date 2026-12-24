/* What hellforge-data.json builds, by the names it gives them, and the names of the live game's own that the code uses. */
#pragma once
#define ASSET_PACKAGE "tg/buzzard_port/assets"
#define AIRCRAFT_UNIT "tg/buzzard_port/bomber"
#define GUN_LEFT_UNIT "tg/buzzard_port/gun_left"
#define GUN_RIGHT_UNIT "tg/buzzard_port/gun_right"
#define BOMB_UNIT 0x71E52F800636B336ull /* the vanilla bomb model, which the live mini-nuke wears too */
#define MISSILE_UNIT 0xFFB0F21DCC7B5E15ull /* the W.A.S.P. launcher's missile, which the live strike's is */
/* effects the live packages hold, by role; the older build has the missiles' */
#define CASE_BURST 0x7D10920778917072ull      /* the live strike's package holds it, and it fits a case of missiles bursting */
#define CASE_BURST_DARK 0x7F2CD213CA53EFBCull /* the Orbital Airburst Strike's, whose smoke is darker */
#define MISSILE_TRAIL 0xBF87A56B321EFDC8ull
#define ROUND_BLAST 0xB19F9D0328B5756Cull   /* where a strafing round hits */
#define ENGINE_GLOW "tg/buzzard_port/engine_glow" /* the live aircraft's, made to last: the original ends after 6 s */
#define ICON_NUKE "tg/buzzard_port/icons/mini_nuke"
#define ICON_NAPALM "tg/buzzard_port/icons/napalm"
#define ICON_BOMBS "tg/buzzard_port/icons/bombing_run_200kg"
#define ICON_MISSILES "tg/buzzard_port/icons/pursuit_missiles"
#define ICON_STRAFE "tg/buzzard_port/icons/strafing_run"
#define ICON_SMOKE "tg/buzzard_port/icons/smoke"
#define ICON_GAS "tg/buzzard_port/icons/gas"
#define ICON_500KG ICON_BOMBS /* the live game has the same drawing for both */
#define ICON_REARM "tg/buzzard_port/icons/rearm"

/* joints of the aircraft (the 32-bit ids of their names) */
#define JOINT_HATCH_LEFT 0x99ADA1F7u
#define JOINT_HATCH_RIGHT 0xAED856A1u
#define JOINT_GUN_LEFT 0x71C16B73u
#define JOINT_GUN_RIGHT 0xFBF861CDu
#define JOINT_ENGINE_LEFT 0x6726427Fu
#define JOINT_ENGINE_RIGHT 0xA7C000D2u
#define JOINT_ENGINE_LEFT_OUTER 0xEC3B1136u
#define JOINT_ENGINE_RIGHT_OUTER 0x9CAFDB7Bu

/* sound events: the aircraft's fly-by (loudest 11 s in), the mini-nuke's fall (4.2 s in) and landing, and the napalm bombs coming in
 * (9.2 s in) */
#define SOUND_FLYBY_START 0x59F111B1u
#define SOUND_FLYBY_STOP 0x1CBA192Bu
#define SOUND_NUKE_FALLING 0x1BF7D148u
#define SOUND_NUKE_LANDED 0xF9C0B6D9u /* a 2 s clip that stops the fall's */
#define SOUND_NAPALM_INCOMING 0xB7F3AE72u
#define SOUND_NAPALM_BLAST 0xE38A8494u /* stops the incoming one by itself */
/* the 200kg bombs coming in (loudest 9 s in), its stop, and one bomb going off */
#define SOUND_BOMBS_INCOMING 0x41426E3Du
#define SOUND_BOMBS_INCOMING_STOP 0x740020BFu
#define SOUND_BOMB_BLAST 0x8EFA0608u
/* the pursuit missiles' fly-by, which has the launch in it (6.7 s in); the launch as heard from the target (3.5 s in) and the missiles
 * coming in after it; its stop; the case opening; and one missile's hit */
#define SOUND_MISSILES_FLYBY_START 0xB4873BF1u
#define SOUND_MISSILES_FLYBY_STOP 0x09BC616Bu
#define SOUND_MISSILES_INCOMING 0x009943FDu
#define SOUND_MISSILES_INCOMING_STOP 0x91383E7Fu
#define SOUND_MISSILES_OPEN 0x58A2A4DCu
#define SOUND_MISSILE_BLAST 0x950AF674u
/* the strafing run's fly-by, which has the guns in it (7.1 s in, for 1.33 s), and one round's hit */
#define SOUND_STRAFE_FLYBY_START 0x4DDEC21Eu
#define SOUND_STRAFE_FLYBY_STOP 0xC21BE7BEu
#define SOUND_ROUND_BLAST 0x4C78D029u
