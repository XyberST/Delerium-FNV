# DeliriumFNV: notes for Claude

DeliriumFNV is an NVSE plugin that gives Fallout: New Vegas Euphoria-style active ragdolls, using the Delirium physics engine (https://github.com/YoucefNabil/delirium-physics, `skyrim` branch). It was ported from Skyrim Delirium (Nexus SSE mod 196333). The version is in `src/version.h` (log line and DLL properties). Current version: **0.55**.

## How to work with the user
- Be terse and direct. No preamble or padding. When corrected, acknowledge it and fix it; don't defend the old answer.
- Every time there is a build to test, give the download link: https://github.com/XyberST/Delerium-FNV/releases/download/latest/DeliriumFNV.zip
- When asking for a test against a particular enemy, give the console spawn command, for example `player.placeatme 00167ECC 3`.
- Use outside research often, and say whenever something the user could send would make the work faster (logs, crash logs, FalloutNV.exe, saves).
- Pushing straight to `main` is OK; the user agreed to it. Shootdodge (Max Payne style) is on the backburner.
- Never put tokens or credentials in files or commits. Use the user's own `gh`/git login.

## Build and release
- Pushing to `main` runs `.github/workflows/build.yml` (windows-latest). It:
  - clones the upstream engine (`skyrim` branch) and builds it for `i686-pc-windows-msvc`;
  - builds the plugin with CMake (Win32);
  - stages `Data/NVSE/Plugins/DeliriumFNV.dll` plus `Data/NVSE/Plugins/DeliriumFNV/` (the ini, `delirium_physics.dll` and data);
  - republishes the `latest` release. The whole run takes 1–4 minutes.
- To check a build is live: download the zip and `strings` the dll for "DeliriumFNV X loading".
- Engine changes need a patch that CI applies. The workflow builds upstream as-is; there is no patch step yet.
- Quick compile check without MSVC:
  `python3 -m ziglang c++ -target x86-windows-gnu -std=c++17 -O1 -D_CRT_SECURE_NO_WARNINGS -DNOMINMAX -Isrc -Wall -Wno-misleading-indentation -c src/X.cpp -o X.o`
- Offline coupling test:
  - build the engine on the host with `cargo build -p delirium-sdk --release`;
  - build the test library: `g++ -O2 -w -std=c++17 -shared -fPIC -Isrc src/couple.cpp tools/couple_capi.cpp -o couple.so`;
  - run `python3 tools/couple_test.py <libdelirium_physics.so> couple.so`.
- Other offline tests are in `tools/`: pick_test, findworld_test, creature_test, statics_test, ground_test, bones_test, drama_test, statics_check, world_test (collision world in slices, needs the host engine), weapon_test.

## Game facts (FalloutNV.exe 1.4.0.525)
- Havok unit = game units / 7. kUnit = 0.0142875 m per game unit.
- Life state is at actor+0x108: 0 alive, 1 dying, 2 dead, 3 unconscious, 6 essential-down.
- Vtables: Character 0x1086A6C; Creature 0x10870AC (ghouls, mutants, animals; hooked as `Creature[206]` in the ini).
- `ActorValueOwner` is at actor+0xA4 (Character 0x10869A4, Creature 0x1086FE4). Slot 3 = GetActorValue. AV 27–30 = limb condition.
- The game's ragdoll has 17 driven bodies. Rig parts 0 (pelvis), 9, 13 and 17 have no game body.
- Rig parts:
  - 0 pelvis
  - 1–3 left thigh, calf, foot; 4–6 right thigh, calf, foot
  - 7 spine, 8 spine1, 9 duplicate, 10 chest
  - 11 neck, 12 head
  - 13 left clavicle, 14–16 left upper arm, forearm, hand
  - 17 right clavicle, 18–20 right upper arm, forearm, hand
- Bones written on the NVSE MainGameLoop message do show over the animation on living NPCs.
- The NVSE console interface (kInterface_Console=1, v3) works for `RunScriptLine`.

## Architecture
- `src/main.cpp`: plugin load and reading the ini.
- `src/observe.cpp` (the big one): sessions per dying actor.
  - Start-up: `StartAgent`.
  - Reactions: timelines, headless, trip, knees, wall grab, crawl, throes.
  - Budget and runaway guard.
  - Living-NPC flinch, plus the disabled crippled-limb stagger.
- `src/couple.cpp`: "one body" coupling (v0.29 and later). Delirium pushes the game's ragdoll with limited strength and is pulled back toward it. When the two drift more than 35 cm apart for 0.3 s (at most once a second), the simulation is moved back with `Relocate`. Relocate moves the body 500 away, steps it, then moves it back, because the engine keeps old contacts.
- Other files:
  - `engine.cpp` / `engine_api.inc`: engine loader.
  - `rig.cpp`: bone map.
  - `statics.cpp`: reads the game's Havok static collision.
  - `ground.cpp`: ground meshes.
  - `pick.cpp`: rays.
  - `probe.cpp`: hooks.
  - `drama.h`: reaction strength.
  - `weapon.h`: how hard the killing weapon hits (1 and up = heavy hit).
- Settings, first one that has a value wins (`src/settings.h`): `Data\Config\DeliriumFNV.ini` (the player's, made at the first start, changed by the in-game menu), `data/DeliriumFNV_advanced.ini` (everything not in the menu), the menu's defaults.
  - `tools/make_mcm.py` is the one list of the menu's settings. After changing it, run it: it writes `data_mcm/DeliriumFNV.json` (the MCM Extender menu, installed in `Data/MCM`) and `src/settings.inc`. Do not put a menu setting in the advanced ini too.
  - Test: `tools/settings_test.cpp`.

## State and findings
- Working: deaths with stumble, heavy hit, trip, knees, wall grab, crawl and throes; headless deaths (a 0.25 s jerk, then limp); bullet speed and spin caps; the runaway guard (>40 m/s game body, or the sim >30 m/s or rising >8 m/s); the corpse guard (no re-death more than 2 s after death); a 4 ms averaged frame budget; player death; the living flinch.
- v0.41: creatures use the older direct drive (`[Drive] CoupleCreatures=0`), because coupling launched ghouls and super mutants and spread their arms. The user says they looked fine before v0.29. This has not been confirmed in game yet.
- v0.63 (not confirmed in game yet). `[Living] HoldWound` (menu, General): living people below `HoldWoundHealth` (0.5) of their health hunch and put a free hand on the wound, over the game's animation.
  - Sums in `src/wounds.h` (two-bone arm, palm onto the body, hunch, which hand is free), test `tools/wounds_test.cpp data/fnv_joints.txt [poses out]`. Game side: `HurtHit`, `HurtUndo`, `HurtRead`, `HurtTick` in observe.cpp.
  - Hand rule: weapon away or unarmed = either; one-handed out = the left, unless the hands are within 21 cm (27 to let go again); two-handed out or power armour = hunch only. Process +0x135 weapon out, +0x2EC current action (HighProcess only, xNVSE GameProcess.h): draw, holster, throw, block, stagger, reload, dodge, special idle, script animation and melee swings free the hand.
  - `HurtUndo` runs first every tick: bones still holding what we wrote get the animation's values back, or the turn would pile up on frames the game doesn't animate.
  - Health is AV 16 through ActorValueOwner, +12 current and +32 permanent: not seen in game before this. Log lines: "is badly hurt (health n%)", "holds the wound with the left hand".
- v0.62 (not confirmed in game yet), from the user's 1.5 hour v0.61 log (no errors): a start speed over 40 m/s without blast data is a bad kick, not a blast (83 m/s once, runaway guard caught it 10 m off); guns of power < 0.5 never count as heavy; the log says why a body does not stagger.
- v0.59's flames are confirmed: `effects\fxflamesmallsub02.dds` (shader 0005F9B6), seen on 5 bodies, none of 51 other effects taken for fire. The resistance read is -1 on it, so the texture name is what decides.
- v0.61 (confirmed in the log: 9 gunshots over 6 m/s not taken for a blast): a gunshot is never taken for a blast. `BalanceMaxSpeed` (6 m/s at the chest) also held for bullets, so a kill the game shoved a little faster skipped the stagger and flew off flailing: 12 of 20 gun kills in the v0.60 log (8 of them with a close-range shotgun, most 2.6-5.3 m away), 23 of 132 in v0.56's. For guns only HeavyKick decides now. Offline (stagger_test, game speed 6 and 7 m/s): up as long as at 4.2 m/s, moved 1.5 m; the old way 4.1 m.
- v0.60 (running direction triggers in the user's log). `[Reactions] RunDirection` (`src/rundir.h`, test `tools/rundir_test.cpp`): shot while running at the shooter = 30% of the run is left and no trip; running away = the run stays and only 30% of the bullet's extra shove. Guns only, 1.5 m/s and up, not for blasts or the player; from the side as before. Looking at the wound for longer was tried and left out: the engine already looks at a front wound for as long as the body has strength, its `shotHeadLookAtWound*Timer` do nothing without a shooter position (never given), and a `headLook` message after the relax changed nothing. In the stand-in the body faces +y; the crouch and hunch poses of stagger_test/hunch_test bend about y, so sideways (not fixed).
- v0.59 (not confirmed in game yet). Burning is read from the flames themselves (the user's idea), `src/flames.cpp`, test `tools/flames_test.cpp`: the game keeps magic hit effects in ProcessLists (0x11E0E80) + 0x60, each with the reference it is on.
  Fire = the effect is resisted by fire resistance, or a texture or model path has "fire" or "flame" in it. The old guess (three hits in 6 s) no longer counts for a body with no effect on it at all. Which shaders the user's game uses is in the log ("flames on it", "effects on it").
- v0.58 (not confirmed in game yet), from the user's 4 hour v0.56 log (192 ragdolls, no errors, 0.34 ms a frame).
  - Havok puts a slow ragdoll to sleep, and the velocity setters of the motion do not wake it: the game's pelvis stood at exactly the same height through up to 5 resyncs while the simulation went on (6 of 11 bodies with a resync). Now `GameWakeBody` calls `hkpEntity::activate` (0xC9C1D0), as the game's own setters do; only used if its call is found in 0x561800 and 0x631100. The log says "waking of sleeping bodies ready" and "woken N times".
  - Bighorners, mole rats and Mr. Handy have every "Bip01" bone and got a man's ragdoll. `HumanShape`: longest over shortest of the four limb ratios, 2.0 to 3.9 for animals, 1.07 to 1.27 for ghouls and super mutants; robots (creature type 6) are refused by type.
- v0.57 (not confirmed in game yet). In-game menu through MCM Extender (JSON only, no esp) and a small ini in `Data\Config`; the user asked for both "like modern mods". The format was read from the source of Stentorious/MCMExtender (v1.63) and its wiki.
  - `SettingsChanged` looks at the file's time and size twice a second and applies a change once it has settled, so no NVSE event is needed. `Enabled` works live, except that a game started with it off needs a restart.
  - The user's v0.56 log: no errors, 120 fps with a ragdoll running, plugin 0.1 to 0.5 ms a frame; `MakeWay` acted on two bodies (84 and 105 frames), both ended normally. A satchel charge at 3x explosion force threw a bystander 58 m; the runaway guard stopped one body whose legs were blown off (209.8 m/s).
- v0.56 (not confirmed in game yet). The user asked that active ragdolls no longer pass through NPCs and the player, cheaply, and with the ragdoll last in priority: the living always push it, it never blocks them.
  - `MakeWay` (couple.cpp, after `Couple`; also on the old drive through `PainOldDrive`): each living character within 3 m is an upright cylinder (a man 28 cm by 1.8 m, creatures from their base form's bounds at +0x24), and body parts inside it are given speed out of it. Nothing is written to the living. A part that does not give way (a wall behind it) is pressed less after 0.4 s, so the living walk through a pinned body.
  - `PassersTick` / `PassersFor` (observe.cpp): the game's actor list is read 5 times a second and only while a ragdoll runs; positions of those near one every frame. `[Drive] MakeWay=0` turns it off. Only while the session runs: a corpse at rest is the game's own again. Log line: "made way for living characters on N frames".
  - Offline: `tools/crowd_test.py`, 0 failed; 1.3 us a body a frame with 8 characters on it.
  - The user's v0.55 log (39 ragdolls, no errors): one Super Mutant Master, 36 units from the simulation on average, 5 resyncs, the right hand worst. One sample; watch it. The crash that came with it was in the game's loading of a dropped dynamite's destructible model, with no sign of this plugin.
- v0.55 (not confirmed in game yet). The user on v0.54: fine, mutants no longer jittery, but they "straighten up too much" and "dont really grab their wounds".
  - The log: the mutants' bodies 15 to 21 units from the simulation (people 4 to 7), hips rising 0.80 -> 1.00 m, and the joints on `Bip01 Spine2` turned 84 to 164 degrees from a man's, another angle at each kill: that bone's axes do not go with the trunk. Inferred, the real skeleton was not seen; the log now prints it ("skeleton:", "joints turned", "strayed").
  - `src/frames.h`: pelvis and spine directions from joint positions, every frame, for creatures with their own body (`s.trunk`; `[Drive] CreatureTrunk=0` = v0.54). `HoldUp` is 0.3 of a man's for them.
  - Offline (`tools/hunch_test.py`, a hunched mutant whose spine axes drift 80 degrees; seeds 1 and 51): lean 43 -> 24 deg and hand at the wound 54 to 57% before; 43 -> 33 to 37 deg and 98 to 100% now. The stand-in's gap was only 4.8 units, so not all of the 15 to 21 is explained.
- v0.54 (faces confirmed by the log: all 20 people, first drawn within 0.02 s, 0.002 ms a frame; the user: "its fine"). Death faces: `src/face.cpp`, ini `[Face]`, `tools/face_test.cpp` (made-up memory and a stand-in for the game's update).
  - Layout from public reverse-engineering headers (yvileapsis/yui-nvse, frakkin64/commonlibnv), offsets only: BSFaceGenNiNode+0xAC -> BSFaceGenAnimationData; layers of 15 expressions / 17 modifiers / 16 phonemes: speech 0x10/0x94/0xC8, animation 0x24/0x38/0x4C, shown 0x74/0xA8/0xDC; +0x18C must update, +0x18E dead.
  - The game copies a non-empty animation block to the shown one and redraws the head every frame it stays so; we empty it once the values were taken (after death; before that it stays, or blinks and lips would win). Life state 2 calls SetDead, which empties the layers and shuts the eyes: written again.
  - People only: not creatures, the player, knocked-down actors or headless bodies. Off when DeathFaceMorphs.dll (Randomized Death Faces; the DLL's name is a guess from its ini) is loaded.
  - Log: "face[n]" per body (sent / drawn / first after), "the game never drew it" with the flags to look at, "perf: faces".
- v0.53 (not confirmed in game yet). The user on v0.52: super mutants "look very stiff".
  - The log: thigh 1.41, shin 1.11, upper arm 1.34, forearm 1.38 of a man's, so no single size fits; bodies 11 to 12.5 units apart, balance lost after 0.1 to 0.5 s.
  - `CreatureFit` (observe.cpp) measures each joint in its parent part's frame and rebuilds the engine's body on that (`nm_build_remap`); `s.fit`, `s.anchor`, `s.body()`. Such creatures use the one-body coupling, pushed 0.77 as hard. `[Drive] CreatureBody=0` = v0.52. Creatures lacking spine bones (ghouls) keep the old drive.
  - Offline (`creature_test.py`, now with the mutant's real proportions; `creature_fit_test.py` checks the measuring): 2.7 units apart instead of 13.6, joints bend 2.14 instead of 1.67 rad/s standing. Jitter goes UP to a man's level (standing 0.065 against 0.018, curled up 0.050 against 0.025; a man 0.065 / 0.029). The early loss of balance was not reproduced offline.
  - Log: "creature bones next to a man's" ("most turned" by many degrees would mean the bones' axes differ from a man's).
  - Elias Turner: the user thinks it is a bug in the Long 15 mod, and accepts that. Nothing to do here.
- v0.52 (mutants stiff). The v0.51 log: super mutants (base 0003A147) still jittery.
  - Cause: their legs are 1.41 times a man's, and a man-sized simulation drove them; all 6 were pulled out of shape within 0.1 to 0.4 s. `BodySize` measures thigh, shin, upper arm and forearm against the player, and the result is multiplied into `rootW.S`, so everything in the root frame is in a man's metres (`s.size`; world distances need kUnit / s.size). `[Drive] CreatureSize=0` = as before.
  - Offline (`creature_test.py`, jitter standing / curled up): v0.51 0.064 / 0.020, sized 0.022 / 0.027, a man on the one-body drive 0.065 / 0.029. One-body on an unsized mutant 0.091 / 0.136, sized 0.094 / 0.040: probably why coupling launched creatures. If they still jitter, try `CoupleCreatures=1` next.
  - Log: "creature size", "trembling" (each kill), "corpse[n] ... kept moving after it was left to the game".
  - Elias Turner (ref 1C003A7E) comes from a mod at load index 1C. He was disabled or deleted 1.9 s after his second death, not by us: the plugin has no code that does that. The user was asked to try it with Enabled=0.
- v0.51 (mutant jitter not fixed by it). The v0.50 log: 81 kills, collision found in all; the user: "very good", but super mutant corpses jitter, and an NPC (Elias Turner) vanished once.
  - Jitter: creatures use the old drive, whose targets their bones cannot reach (about 20 units short), so it tugged at them until the session ran out. `DriveBodies` now learns that gap once the body is down, blends with the body's own speed, and lets go (`letGo`). Offline (`tools/creature_test.py`) corpse jitter fell from 0.042 to 0.003.
  - The vanished NPC could not be traced: the log had no names or positions. Now each kill logs the name, IDs and where the chest ended ("<-- FAR"), and `WatchTick` follows each corpse for 30 s ("corpse[n]: ... the game removed the actor / hidden / fell away").
- v0.50 (the user: "very good"). New offline test: `tools/end_test.py ENGINE COUPLE.so SEED collapse|headless|gut|creature`.
  - Missing floor: from about kill 13 of each log the collision world had 0 triangles. Very likely (not proven) the user had gone indoors: the actor's Havok world was only looked up through the pelvis, which has no body, so the outdoor world (0x11CA0D8) was used unchecked. `BodyWorld` now asks every bone, `UseWorld` selects that world before each step, and an empty world or one whose floor only a ray finds is refused and replaced by sampled ground. Log: "ray: bhkWorld X, hkpWorld Y", "no floor in the game's collision".
  - `shotRelax` is really sent now (a comment had swallowed it), `BalanceFallSeconds` 0.6. Offline, without it a body takes 5.8 s to go down once its strength is gone (median), with it 0.9 s.
  - Headless: up for 0.8 s, then limp over 0.3 s.
  - Gut shot (`GutPain`): `Clutch` pulls both hands to the belly, `RollToSide` turns a body on the floor onto its side, `A_CRAMP` repeats the foetal curl at changing strength. The engine's own shot reaction must be stopped first or it keeps the legs straight. The stand-in's hips are opened to 120 degrees for this test; the game's real hip limits are not known, so how far the knees come up in game is open.
  - Creatures: all three ever driven were knocked down by HeavyKick (9 to 17 m/s, light ragdolls). They are exempt now and stagger. Holding them up through Delirium's body made no difference offline, so it was left out.
  - `DetailedLog=0` hides the ray layers, bone names, body positions and flinches.
- v0.49 (the user: "seems alot better"). The v0.48 log: aim works (35 of 43 wounds), but 20 of 36 still lost their balance after 0.1-0.8 s with the lift at its maximum. Cause found and reproduced offline (`stagger_test.py` group m): many actors die crouched (pelvis 0.47-0.76 m up, 0.92 standing), and only the game's body was lifted, while Delirium's stayed down and dragged it back. The stand-in had only ever started from standing; ALWAYS test crouched starts too. Changes: `HoldUp` acts on both bodies and slows anything over 1 m/s (default 0.6); `BalanceSeconds` 2.5 -> 1.6, because bodies now last their whole time; let go of over 0.5 s; "stood for" logs the pelvis height at the start and the end.
- v0.48: half a fix. The v0.47 log disproved the jolt theory below: 29 of 34 staggers had no jolt and full strength, and 22 still "lost their balance" (most after 0.3-0.9 s). It also shows that the hit record is only written for some hits (3, all location 1), and that from kill 15 on the game ran at about 0.35 speed. Changes:
  - `HoldUp` (couple.cpp, ini [Drive] HoldUp): a staggering body is lifted when its knees give and turned back when it topples; off in the air, on its knees, and over the last 0.3 s. Why bodies are harder to hold up in the game than in the stand-in is NOT known; group k/l of stagger_test.py model it as 40% of the push and half the weight carried.
  - Between engine steps the target moves on at its last speed (it stood still before, which hurt at high frame rates and in slow motion).
  - `HitFromAim`: without a record, the wound is the part under the player's crosshair when the hit landed (camera at [0x11DEB7C]+0xAC, looks along its x axis). Log: "hit in the X (from your aim)". "stood for" also logs how much it was lifted.
- v0.47: did not fix it. The v0.46 log: nearly every stagger "lost its balance" after 0.2-0.6 s, and 19 of 22 located hits in all logs were a foot, hand, shin or forearm. Two changes:
  - `Couple` took any sideways jolt over 0.5 m/s for a wall and cut the muscles, the weight they carry included, to 10% (0.6 s to come back). In the stand-in one 0.8 m/s jolt at the start makes 84% fall within 1 s. A body still on its feet now keeps 85% and carries its whole weight; limp ones as before. That this is what happens in the game is likely, not proven: "stood for" now logs the number of jolts and the strength.
  - The hit location was guessed from the part that moved fastest. It now comes from CopyHitData (process vtable slot 477, hooked on the first tick so that it sits on top of JIP LN's hook): log lines "hit:" and "hit in the X (from the game | not known...)". HeadHitBalance 0.4 and LegHitBalance 0.7, because real head and leg hits are now recognised. BuildMs 3 (shorter limp time before the start).
- v0.46: no gameplay change. Defender flagged the v0.45 zip as Trojan:Script/Wacatac.H!ml (a machine-learning guess; most likely a false alarm, VirusTotal result still to come). Both DLLs now have version info, the engine commit, Rust and the actions are pinned in build.yml, the release lists SHA-256 sums, and pushes that only touch *.md or tools/ do not rebuild.
- v0.45 (not confirmed in game yet): HeavyKick 7 (4.5 knocked Li'l Devil kills straight down at 4.9-5.7 m/s); a staggering body's whole-body turn is held to 2.5 rad/s (`Calm`); BulletMaxSpeed holds for the final start speed (running speed and impulse scale used to come on top: 8.6 m/s for a man running at 4.7), or the running speed if that is higher. Every kill logs "stood for X of Y s (time was up | lost its balance)".
- `tools/stagger_test.py` was wrong before v0.45: it (and drama_test) handed CoupleCfg 11 of its 14 floats, the rest was random memory. It now also rolls the engine's dice per kill and uses a fresh process for each. Repeatable results: a kick of one part up to 12 m/s hardly matters; turning 3x as fast (2.5-7.5 rad/s) or starting above 3 m/s brings it down early. Earlier numbers from it are void.
- Open: in some kills the simulated body sinks up to 0.5 m below the real one before a resync.
- v0.44: the weapon no longer drives any physics; reactions are back to v0.41's (HeavyKick alone decides). The user called v0.43 a downgrade: "lose their balance way too fast, get launched way too far". Every gun of 40+ damage skipped the stagger and got a shove. Weapon data is still logged. Do not bring back a weapon knockdown or shove without running `tools/stagger_test.py` and asking the user.
- v0.43: the weapon of a hit was never read before this (72 ragdolls, no "hit data" line): the reader took ActorHitData +0xC for the hit location and refused values over 40, but it is the weapon's skill, and Guns is 41. Layout now from JIP LN NVSE (`src/hitdata.h`), with the process's last hit (+0x240) and the shooter's held weapon (+0x114) as fallbacks. HeavyDamage 40, HeavyPush 3.5; the living flinch follows the weapon too. In game: the stack scan and last hit almost never match ("hit data: none found"), the held weapon is what works.
- v0.42 (the hitch fix is confirmed by the user's log: 7-8 ms in slices of 2 ms, StartAgent under 1 ms, one 2.6 ms):
  - Start-up hitch: nearly all of it was building the engine's collision world (`nm_world_add_mesh` + `nm_world_add_floor` index the whole mesh twice). `WorldBuild` in `observe.cpp` now reads the statics in slices during the warm-up frames and adds tiles with `nm_world_set_mesh`, nearest first, `[Performance] BuildMs` per frame. The refresh around a moving body uses it too. The log line "collision world of N triangles built in N slices" shows the cost.
  - Weapon awareness (removed from the physics and the ini in v0.44). The log line "killed with weapon" shows what was read and the power. TESObjectWEAP: damage +0xA0 (u16), type +0xF4, projectiles +0x11E (u8); form type at +4 is 0x28.
- Dead ends:
  - Crippled-limb stagger on living NPCs (`[Living] Stagger=0`). The overlay stretched bodies and made weapons float. SetUnconscious doesn't put NPCs down in combat. The user scrapped it.
  - Matching Delirium's part radii to the game's. Offline it made wall separation worse (worst gap 21 cm went to 43 cm), because the game's torso capsules run sideways. Dropped.
- Known issues: occasional resyncs (separation) in some kills.

## Next ideas (the user hasn't picked yet)
1. Creature tuning, after the v0.50 test.
2. Bodies that end up below the real one (see Open).
