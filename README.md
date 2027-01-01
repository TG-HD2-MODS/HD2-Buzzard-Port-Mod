# Buzzard 0.5.0 Port (Version 1.1)

**Requires HellForge 0.5.0**, the stable release (mod SDK 20, game build 25480438). For HellForge 0.6.0-nightly.20261221 or newer, use Buzzard Port from this repository's `main` branch instead.

Version 1.1. It does what Buzzard Port Version 1.1 for the nightly does. Its settings are now in the Vanilla Plus Megapack's Mod Options Menu or in a `.settings.txt` file, and the F7 screen is gone. Tested in the game on HellForge 0.5.0, solo: Pursuit Missile Strike, Heavy Strafing Run, Mini-Nuke Strike, Napalm Barrage, 200kg Bombing Run, Buzzard Rearm and (with Version 1.1) the settings menu. The 500kg, Smoke and Gas strikes are tested in the game on the nightly version only.

The live game's Buzzard stratagems on HellForge's older game build: Mini-Nuke Strike, Napalm Barrage, 200kg
Bombing Run, Pursuit Missile Strike, Heavy Strafing Run, Smoke Barrage, Gas Barrage, 500kg Bombing Run and Rearm. The aircraft,
its guns, its engine glow, its sounds and its textures are read from your own up to date HELLDIVERS 2 in Steam when HellForge builds the mod, and its
pilot's voice as the game starts, so none of them are in this repository. It takes the place of Buzzard Port: they share an id, so install one of the two.

## Install

1. Extract the folder into `Documents\HellForge\mods\` so you have `mods\buzzard-port\hellforge-mod.json`.
2. HELLDIVERS 2 must be installed in Steam and up to date: HellForge reads the Buzzard's files from it.
3. Open the launcher's Mods page and build it (or press PLAY, which builds source mods first).
4. In the loadout, open the stratagem list: the "Buzzard" heading holds the strikes. Rearm is offered in the mission once a strike has been used.

## The stratagems

| | Code | Call-in | Uses | Cooldown |
|---|---|---|---|---|
| Mini-Nuke Strike | up left down down up up | 10 s | 1 | 45 s |
| Napalm Barrage† | up left left right down down | 11 s | 2 | 45 s |
| 200kg Bombing Run* | up left right right down down | 11 s | 2 | 45 s |
| Pursuit Missile Strike* | up left left down up right | 10 s | 2 | 45 s |
| Heavy Strafing Run* | up left right left up down | 9 s | 3 | 45 s |
| Smoke Barrage** | up left right up down down | 11 s | 3 | 45 s |
| Gas Barrage** | up left right down left up | 11 s | 2 | 45 s |
| 500kg Bombing Run** | up left right down down down | 11 s | 1 | 45 s |
| Buzzard Rearm | up left down right up up | at once | unlimited | 300 s |

Of these, only the Mini-Nuke Strike can be played in the live game now.

† This one was available in the live game, but is not any more. Its code, times and numbers are the published ones.

\* These three are in the live game's files but not yet in play, so their codes and call-in times are not known. Those here are this mod's own.

\*\* The live game's files hold unfinished versions of these three, with no name, text or, for smoke and gas, icon. Their uses and number of bombs are from the community's list; names, texts, codes and call-in times are this mod's own.

Some missions make call-in times longer or shorter. Every strike follows the countdown the mission really has.

These are a ship's with no upgrades. `SHIP_UPGRADES` in `src/port.h` gives the upgraded ones: one more use of each strike, a Mini-Nuke
cooldown of 22.5 s and a rearm of 240 s.

- **Mini-Nuke Strike:** one bomb. It hits for 2,000, sticks in the ground, and goes off 0.7 seconds later, as the countdown ends, for 10,000 damage out to 17 m, falling away to 25 m, with a shockwave to 45 m.
- **Napalm Barrage:** 25 bombs in three columns 14 m apart, from the beacon to 61 m past it, along the line from you. Each hits for 1,500 and bursts for 250 out to 1.6 m, falling away to 8 m, and sets fires.
- **200kg Bombing Run:** 25 bombs in three columns 18 m apart, from the beacon to 93 m past it. Each hits for 2,000 and bursts for 1,500 out to 5.3 m, falling away to 16 m, with a shockwave to 20 m.
- **Pursuit Missile Strike:** 12 cases, which burst one after another 100 m up, in a line that starts at the beacon and runs 270 m past it. Each lets out 4 missiles, 48 in all. They turn to the enemies within 60 m of the beacon and of that line, shared out among them. With no enemy there they fly on: each fans out, winds its way forward and dives, so that they land in a line from about 50 m to 340 m past the beacon. Each hits for 200 and bursts for 600 out to 2.5 m, falling away to 5 m.
- **Heavy Strafing Run:** the aircraft dives and fires 50 autocannon rounds from its two guns in one second, along a line from the beacon to 80 m past it (both can be changed, see below). Each hits for 450 and bursts for 150 out to 2 m, falling away to 4 m.
- **Smoke Barrage:** 12 smoke bombs in three columns 21 m apart, from the beacon to 53 m past it. Each leaves the Eagle Smoke Strike's cloud.
- **Gas Barrage:** 12 gas bombs over the same ground. Each leaves the Eagle Gas Airstrike's cloud.
- **500kg Bombing Run:** 6 bombs in three columns 27 m apart, from the beacon to 71 m past it. Each hits for 2,000, sticks in the ground and goes off 0.8 seconds later with the Eagle 500kg's blast. The first goes off as the countdown ends.
- **Buzzard Rearm:** gives every strike its uses back. It begins by itself when all of them are used up.

They are called as the Eagle's are:

- **No repositioning:** the Super Destroyer does not have to take up its position first, on any map.
- **Anti-air blocks them:** while a working Anti-Air Emplacement has you in its range, 150 m, the strikes can't be called, and the stratagem says "Obstructed by Anti-Air". Destroy it or call from outside its range. It does not shoot the Buzzard down.
- **One at a time:** using a strike puts your other Buzzard strikes on the same cooldown.

## The pilot

The live game's Buzzard pilot talks to you over the radio, in his own voice:

| When | What he does |
|---|---|
| A few seconds after you land, if you brought a Buzzard strike | reports in |
| You call a strike: the first of a mission, then about one in three | answers |
| A second before the first bomb, missile or round leaves | says something about it. Some lines are only for Terminids, Automatons or the Illuminate |
| After a hit that killed (three enemies, or one for the Mini-Nuke and the 500kg), about one time in three | is pleased with it |
| The Buzzard leaves to rearm, and is back | tells you so |

- He says each line once before he repeats any. In co-op everyone hears him answer and drop; the rest is for each player's own Buzzard.
- He goes out on the Eagle pilot's radio channel, so the game's voice volume counts for him too.
- He speaks English, whatever the game's language. There are no subtitles.
- Mission Control's "Launching smokescreen" and "Deploying smokescreen" are kept quiet, and their subtitles blank, while you carry a Buzzard strike, since the strikes are copies of the Orbital Smoke Strike. If anyone in the mission brought a smoke strike of the game's own, only while a Buzzard strike is under way.
- If HELLDIVERS 2 is not found in Steam he stays silent and the strikes work as ever. The mod's log says which line was said and what its words are.

## Change them

**The in-game options are part of the mod's support for the Vanilla Plus Megapack.** Without the megapack, change the numbers in `.settings.txt` in the mod's folder: delete the `#` in front of a line, type your number, save and start the game again. A new version of the mod replaces that file, so keep a copy of your changes.

### In the game

**Needs the [Vanilla Plus Megapack for HellForge 0.5.0](https://www.nexusmods.com/helldivers2/mods/19228) 0.2** (tested with 0.2.8), switched on beside this mod. Open the game's options and its MODS tab: "Buzzard strikes" and "Buzzard explosions" hold the settings. The megapack is not needed to play: without it the numbers are this mod's, or those you set in `.settings.txt`. HellForge's own Vanilla Plus and megapack 0.1.1 have no way for other mods to add settings.

| Strike | Group | Fields |
|---|---|---|
| Heavy Strafing Run | Strafing run | Length (20 to 300 m, 80 at first), Attack duration (0.5 to 3 s, 1 at first) |
| Every strike but the strafing run | Bombs and call-in | Bombs dropped (1 to 50), Call-in time (5 to 60 s). The Pursuit Missile Strike has bursts of 4 missiles in place of bombs (1 to 16). |
| Heavy Strafing Run | Call-in | Call-in time (5 to 60 s) |
| Every strike but smoke | Explosion (Round burst on the strafing run) | Damage, full damage radius, outer radius, shockwave radius. The gas has no damage field, and the 500kg's is a percentage of the Eagle's. |

- The strafing run's guns keep their rate of fire, so firing for longer means more rounds (50 a second), and a longer line spreads them further apart. The gun sound is a recording of one second, however long the run is.
- A strafing run's changes count from your next call. An explosion's count at once. A bigger explosion reaches further but looks the same.
- More bombs make a longer line, at the same distance between them; more mini-nukes land 25 m apart.
- With a call-in time longer than its own, the aircraft still arrives as it usually does, near the end. With a shorter one the fly-by sound comes late, as it cannot start before the call.
- The menu keeps them for your next games, and a number you have changed there counts over the file. The mod writes no file of its own. Settings made with Version 1.0's F7 screen are not carried over, and its folder in `userdata\environment\Local\BuzzardPort` can be deleted.
- A full damage radius larger than the outer radius counts as the outer radius.
- In co-op the number of bombs and the call-in time are the caller's.
- In co-op a strafing run flies as the player who called it has set it, and the explosions are the host's.

## What is the live game's and what is not

- **The Mini-Nuke's and the Barrage's published numbers:** codes, call-in times, uses, cooldowns, damage, armour penetration, radii, bomb speeds and the number of bombs.
- **The other three's numbers:** uses, cooldowns, damage, armour penetration, demolition, radii and the number of bombs, cases and rounds are from the community's list of the live game's stats.
- **Measured from a recording of the live game:** the way in from behind the thrower, the aircraft's height (170 m for the Mini-Nuke, 200 m for the Barrage) and speed (170 and 110 m/s), where and when each bomb leaves it and lands, and the mini-nuke's 0.7 second fuse. These are close, not exact. The Barrage's bombs are the exception: they land further apart along the line than in the recording.
- **The other three, from the live game's files:** names, descriptions, icons, the missile's model, their fly-by, incoming, gun and blast sounds, and the strafing rounds' blast. The older build already has the 200kg bomb's blast (it is the Eagle Airstrike's) and the missile's (the W.A.S.P. launcher's). When the launch, the guns and the bombs come is taken from their sounds.
- **The Pursuit Missile Strike's look, from a recording of the live game:** the line of bursts, the time between them, and about 4 missiles from each. How far the line runs and how high it bursts are estimates. The burst itself is an effect from the live strike's package.
- **The other three, filled in by this mod:** their codes and call-in times, the bombing run's and the strafing run's pattern, the strafing dive, and how the missiles steer. The missile's model is 12 cm long, so it is drawn 8 times its size.
- **Smoke, gas and 500kg, from the live game's files:** the bombs' model and the blasts' effects, which are the Eagles' and in the older build too, and the 500kg's icon, which is the 200kg's. Their damage, clouds and blast sounds are the Eagles' as they are, and their pattern is this mod's. The smoke and gas icons are drawn for this mod, after the others.
- **Bombs:** the model is the one the live strikes use. It is drawn at 1.5 times its size, which is how it looks in the recording.
- **Aircraft's paint:** the live game's material does not load in the older build. A material of the older build takes its place, with the Buzzard's own textures and the same values in all 35 settings they share. The live one has 10 more.
- **Explosions:** the napalm and the mini-nuke play the effects the live strikes' packages hold, which the older build has too.
- **Sounds:** the live fly-by, the napalm coming in and going off, and the mini-nuke's fall and landing. The mini-nuke's explosion sounds like the older build's Portable Hellbomb.
- **The pilot's lines** are the live game's: 129 of his 151. Which line is for which moment is read from its words, as the live game's own list is encrypted. The other 22 are about being shot at or coming back repaired, and nothing shoots this Buzzard down. They go out on the Eagle pilot's radio channel, since the older build does not have the Buzzard's.

## Known limits

- Only solo play is worked out in full. In co-op each player's machine is told of a strike and the host's drops the bombs, which has not been tried with two players.
- The missiles are steered, and enemies found, effects shown and subtitles changed, through the game's memory, at places known for game build 25480438 only.
- Raw game data in the spec means HellForge's mod sync asks friends to trust the mod.

## To-do list

Nothing for now.

## Building and tests

`tests/run.sh <HellForge>/native/mod-sdk` compiles the code with warnings as errors and runs it against a stand-in for HellForge and the game: every
strike, the pilot's lines from a voice archive of its own making, the rearm, the shared cooldown, the settings menu, missions with longer and shorter countdowns, a joined player and a mission that ends in the middle of a strike. `tests/voice_check.c` checks the pilot's lines against the live game's own files. `tools/make_doors.py` writes the bay doors' animation.
