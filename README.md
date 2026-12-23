# Buzzard, Official Port (Build 2)

Build 2. Testing: the aircraft comes in from behind you, and the strikes follow a recording of the live game.

Targets HellForge 0.6.0-nightly.20261221 (SDK 17 or newer; game build 25480438).

The live game's Buzzard stratagems on HellForge's older game build: Mini-Nuke Strike, Napalm Barrage and Rearm. The aircraft,
its guns, its engine glow, its sounds and its textures are read from your own up to date HELLDIVERS 2 in Steam when HellForge builds the mod, so none of
them are in this repository. It is a separate mod from Buzzard Bomber, and both can be installed at once.

## Install

1. Extract the folder into `Documents\HellForge\mods\` so you have `mods\buzzard-port\hellforge-mod.json`.
2. HELLDIVERS 2 must be installed in Steam and up to date: HellForge reads the Buzzard's files from it.
3. Open the launcher's Mods page and build it (or press PLAY, which builds source mods first).
4. In the loadout, open the stratagem list: the "Buzzard" heading holds the strikes. Rearm is offered in the mission once a strike has been used.

## The stratagems

| | Code | Call-in | Uses | Cooldown |
|---|---|---|---|---|
| Mini-Nuke Strike | up left down down up up | 10 s | 1 | 45 s |
| Napalm Barrage | up left left right down down | 11 s | 2 | 45 s |
| Buzzard Rearm | up left down right up up | at once | unlimited | 300 s |

These are a ship's with no upgrades. `SHIP_UPGRADES` in `src/port.h` gives the upgraded ones: one more use of each strike, a Mini-Nuke
cooldown of 22.5 s and a rearm of 240 s.

- **Mini-Nuke Strike:** one bomb. It hits for 2,000, sticks in the ground, and goes off 0.7 seconds later, as the countdown ends, for 10,000 damage out to 17 m, falling away to 25 m, with a shockwave to 45 m.
- **Napalm Barrage:** 25 bombs in three columns 14 m apart, from 10 m before the beacon to 25 m past it, along the line from you. Each hits for 1,500 and bursts for 250 out to 1.6 m, falling away to 8 m, and sets fires.
- **Buzzard Rearm:** gives every strike its uses back. It begins by itself when all of them are used up.

## What is the live game's and what is not

- **Published numbers:** codes, call-in times, uses, cooldowns, damage, armour penetration, radii, bomb speeds and the number of bombs.
- **Measured from a recording of the live game:** the way in from behind the thrower, the aircraft's height (170 m for the Mini-Nuke, 200 m for the Barrage) and speed (170 and 110 m/s), where and when each bomb leaves it and lands, and the mini-nuke's 0.7 second fuse. These are close, not exact.
- **Bombs:** the model is the one the live strikes use. It is drawn at 1.5 times its size, which is how it looks in the recording.
- **Aircraft's paint:** the live game's material does not load in the older build. A material of the older build takes its place, with the Buzzard's own textures and the same values in all 35 settings they share. The live one has 10 more.
- **Explosions:** the napalm and the mini-nuke play the effects the live strikes' packages hold, which the older build has too.
- **Sounds:** the live fly-by, the napalm coming in and going off, and the mini-nuke's fall and landing. The mini-nuke's explosion sounds like the older build's Portable Hellbomb.
- **Pilot voice lines** are not in: HellForge cannot read the file they are in.

## Known limits

- The build edits the live game's two Buzzard sound files at fixed places, and copies its models. If a game update changes those files, HellForge refuses to build the mod until `hellforge-data.json` is brought up to date. It was made from Steam build 27243501.
- Only solo play is worked out in full. In co-op each player's machine is told of a strike and the host's drops the bombs, which has not been tried with two players.
- Raw game data in the spec means HellForge's mod sync asks friends to trust the mod.

## To-do list

- [ ] Buzzard voicelines

## Building and tests

`tests/run.sh <HellForge>/native/mod-sdk` compiles the code with warnings as errors and runs it against a stand-in for HellForge and the game: both
strikes, the rearm, a joined player and a mission that ends in the middle of a strike. `tools/make_doors.py` writes the bay doors' animation.
