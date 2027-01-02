// Phase 2a: when an NPC dies, read its skeleton and run a Delirium body beside the game's own ragdoll, logging both.
// Changes nothing in the game. Called from the probe thunks (OnHit, any thread) and from the main loop (Tick, game thread).
#pragma once
#include "engine.h"
#include <cstdint>
enum ProbeRole { kRoleNone = 0, kRoleDamage = 1, kRoleMotionType = 2, kRolePick = 3, kRoleWorld = 4, kRolePush = 5, kRoleImpulse = 6, kRoleHit = 7 };
void ObserveInit(EngineApi* api, void* fitBuild, const char* dir);   // fitBuild may be null (engine missing)
void ObserveOnHit(int role, uint32_t thisPtr, const uint32_t* stack);
void ObserveTick();
void ObserveReset();   // end every session (save load, new game, exit to menu)
void ObserveSetRequireDead(bool on);   // true: only take over actors whose life state is dying/dead
void ObserveSetDrive(bool on);                                          // false: only watch, never write to the game
void ObserveSetLimits(int maxActors, float simSeconds, float holdSeconds);
// World collision: sample the ground around each corpse with the game's ray cast and give Delirium that surface. Off by default.
// Tuning: VelocityScale multiplies the speed inherited from the game's own ragdoll (1 = as the game did it); ShotHealth is how much
// "health" the dying body is given (lower = collapses faster).
// KeyframeGameBodies=1 switches the game's own ragdoll bodies to keyframed so they follow the pose we write (loot, bullets and the crosshair then hit the visible body).
// SkipDismembered=1 leaves actors with cut-off limbs entirely to the game.
void ObserveSetBodies(bool keyframeGameBodies, bool skipDismembered);
// ReleaseAtRest=1: when the Delirium body comes to rest, the game's bodies are switched back to simulated so the corpse can be grabbed like a vanilla one.
void ObserveSetRelease(bool on, float restSpeed, unsigned restFrames);   // a corpse counts as at rest after restFrames frames with every part slower than restSpeed (m/s)
void ObserveSetTuning(float velocityScale, float shotHealth);
void ObserveSetWorld(bool collision, bool calibrate, uint32_t filter, float cell, int half);

// DriveGameBodies=1: Delirium's pose is applied as velocities to the game's own bodies instead of writing bones. gain scales the correction, maxSpeed is in m/s.
void ObserveSetDriveBodies(bool on, float gain, float maxSpeed, float angularGain);

// BalanceWhenDying: a dying body that was not thrown hard and still has its head tries to stay on its feet (engine 'health' = healthWhileBalancing, about 'seconds' before it gives up).
// DismemberedGetDelirium: kills with a cut-off limb are driven too (the cut-off parts are left to the game).
void ObserveSetBalance(bool on, float health, float seconds, float maxSpeed, bool dismemberedOk);
// BalanceFallSeconds: how long the body takes to go limp once its strength runs out; BalanceSteps: how many stumbling steps it may take; BalanceVelocityScale: how much of the kill's motion a balancing body inherits; push: use the engine's standard shot push.
void ObserveSetBalanceMore(float fallSeconds, int steps, float velocityScale, bool push);
// HitLocationAware: the part of the body the kill hit is found from which part the game kicked hardest (at least minKick m/s relative to the rest) and given to the engine's shot reaction.
// The multipliers scale how long a body hit there keeps fighting (0 = collapses at once).
void ObserveSetHitLocation(bool on, float minKick, float head, float torso, float pelvis, float leg, float arm);

// Everything below is read from the settings (settings.h) and can be changed live (the in-game menu, or ReloadKey).
struct ExtraCfg {
	// drive: how the game's own bodies are pulled toward Delirium's pose
	float drama = 1.5f; float headlessSeconds = 0.8f, headlessChance = 0.6f, throesChance = 0.65f, throesSeconds = 2.5f; bool shotEach = true; float smallScale = 0.75f, stumbleSpeed = 1.8f;   // strength of the death reactions; a headless body stays up for a moment; struggling on the floor; every further bullet makes the engine react; creatures smaller than this are left to the game
	bool detailLog = false, creatureSize = true, creatureBody = true, creatureTrunk = true;
	bool enabled = true; bool wakeBodies = true; float humanShape = 1.6f; bool makeWay = true; bool coupling = true; bool coupleCreatures = false; float couplePush = 18.0f, couplePushAngular = 60.0f, coupleBack = 0.12f, coupleGive = 0.1f, coupleCalm = 0.2f, holdUp = 0.6f; bool aimHit = true;   // one body: the game's ragdoll is pushed, never overwritten (see couple.h); false = the old drive
	float driveTau = 0.06f;              // time constant of the pull, seconds (bigger = softer)
	float driveSoftAbove = 60.0f;        // mean distance (game units) above which the pull is softened
	float driveMaxCatchUp = 50.0f;       // never ask a body to close more than this many units at once
	float driveMaxAngular = 10.0f;       // rad/s
	float fallFeed = 1.0f;               // share of the falling speed above 4 m/s given to the bodies directly, so they keep up in a long fall (0 = off)
	float driveGiveUpDistance = 220.0f;  // mean distance at which the corpse is left to the game
	float driveGiveUpSeconds = 0.5f;     // ... but not before this much simulated time
	// timing
	float restSeconds = 0.5f;            // calm for this long (after the body has fallen) = at rest
	float restMinSeconds = 1.5f;         // never earlier than this
	float hiddenScale = 0.2f;            // a bone scaled below this fraction counts as cut off
	// performance
	float buildMs = 3.0f;                // time per frame for reading the collision around a new ragdoll and handing it to the engine, all ragdolls together (0 = all at once)
	float simRate = 60.0f;               // engine steps per second at most (0 = every frame)
	float maxDistance = 4000.0f;         // game units; corpses farther from the player are left to the game (0 = no limit)
	float minFps = 25.0f;                // below this frame rate new corpses are left to the game (0 = off)
	bool profile = true;                 // log what each corpse cost
	bool playerFallback = true;          // start the player from the life state when no kill burst was seen (experimental: the game may be tearing the body down)
	bool knockAgony = true, knockOutAgony = true;   // a knocked-down actor keeps writhing, pedalling and curling on the floor until the game gets it up (knocked out too, unless KnockOutAgony=0)
	float knockAgonySeconds = 3.0f, knockAgonyPause = 0.5f;   // length of one writhing spell, limp pause between spells
	bool creatures = true;               // actors of the Creature class (ghouls, mutants, ...) may get Delirium
	bool largeActors = true;             // actors much bigger than a human (super mutants) may get Delirium: the rig was made for a human skeleton
	float largeScale = 1.2f;             // leg bone length relative to the player's above which an actor counts as large
	float impulseAll = 1.0f, impulseBullet = 1.0f, impulseMelee = 1.0f, impulseExplosion = 1.0f, impulseKnock = 1.0f, impulseOther = 1.0f;   // multipliers on the motion the game gives a body when it dies or is knocked down
	float tripSpeed = 3.0f, tripChance = 0.8f, heavyKick = 7.0f, kneesChance = 0.25f, grabChance = 0.6f, grabReach = 0.9f, crawlChance = 0.15f;   // tumbling forward when shot running; a hard-hitting shot knocks the body off its feet; dropping to the knees; reaching for a wall; crawling
	bool staggerOverlay = false; float staggerDown = 1.2f;   // the old way (a pose laid over the animation) instead of a real ragdoll; how long it stays down after the stagger
	bool crippleStagger = false; float staggerSeconds = 1.5f, staggerPush = 0.4f; int maxStaggers = 3;   // a crippled limb: a short Delirium stumble on the visible body, blended back into the animation
	bool flinch = true; float flinchDegrees = 22.0f, flinchSeconds = 0.7f, flinchRange = 3000.0f;   // living NPCs: the upper body is knocked back by a hit and springs back (a physics layer on top of the animation)
	bool holdWound = true; float holdHealth = 0.5f, hunchDegrees = 18.0f;   // living people below this share of their health: a free hand on the wound, and a hunched back
	bool fetalAgony = true, holdGut = true;      // knocked-down / unconscious actors curl up, kick their legs and hold their gut
	bool drown = true; float drownDepth = 0.9f, drownSeconds = 6.0f, drownBuoyancy = 0.92f, drownDrag = 2.0f;   // actors that die in water: depth of the feet below the surface (m), struggle time, how much of gravity the water cancels, drag
	bool shotReact = true; float shotRapidWindow = 0.35f, shotExtend = 1.5f, shotMaxExtend = 4.0f, shotShorten = 0.35f, shotPush = 12.0f;   // shooting an actor that is dying on its feet
	bool tapImpulses = true; float tapFeed = 1.0f, tapMin = 0.05f;   // impulses the game applies to a Delirium body (bullets, other mods) are fed into the simulation
	bool resync = true; float resyncMean = 25.0f, resyncMax = 60.0f, resyncGap = 0.25f, resyncKeep = 0.75f; int resyncGiveUp = 14;   // when the game's bodies are held back (a wall), the simulation is moved to where they really are
	bool realCollision = true; float realRadius = 5.0f; int realMaxTris = 20000;   // read the game's own collision (walls, stairs, railings, terrain) around the body instead of sampling the floor with rays
	bool groundFollow = true; float groundFollowDist = 0.45f;   // the ground mesh is rebuilt around the body as it moves (stairs, slopes)
	float impulsePlayer = 1.0f, maxLaunchSpeed = 35.0f, blastSpeed = 14.0f, bulletMaxSpeed = 6.0f, maxSpin = 4.0f;   // the player's own kill impulse multiplier; no body part leaves faster than this (m/s); without weapon data a kill faster than blastSpeed counts as a blast
	bool deathFallback = true, playerDeathCam = true;   // actors that die without a damage event (console kill, script, poison) start from the life state; a first-person player death switches to the third-person camera
	float resyncMin = 12.0f;                     // the worst-body test of the resync only counts when the mean error is at least this
	float explosionForce = 3.0f, explosionForceAngular = 1.0f, projectileForce = 1.0f, bodyBuoyancy = 1.0f, limbBuoyancy = 1.0f, grabStrength = 1.0f;   // multipliers on the game's own settings (explosion force linear/angular, impulse of a bullet on a body, water buoyancy of body/limbs, grab strength)
	bool runDirection = true;                    // shot while running: at the shooter = stopped, away = runs on (rundir.h)
	float momentum = 1.0f;                       // a running actor keeps its running speed when it ragdolls (0 = off)
	float shotShake = 5.0f;                      // each shot of rapid fire on a dying, standing actor twists its chest alternately (kg m/s, 0 = off)
	bool hitData = true;                 // read the game's hit data (hit location, weapon) when an actor is damaged
	char fireWeapons[160] = "";          // FormIDs (hex, comma separated) of weapons whose hits set an actor on fire; the log lists the weapon of every hit
	char shockWeapons[160] = "";         // FormIDs of weapons whose hits electrocute
	bool unconscious = true;             // actors the game has knocked unconscious (life state 3) get Delirium like knocked-out ones
	float unconsciousAgonySeconds = 6.0f; // how long an unconscious actor keeps writhing before it lies limp and is handed back
	bool stagger = true;                 // a shot actor staggers away from whoever shot it (direction taken from the attacker's position)
	bool woundAgony = true;              // the agony depends on where the actor was hit: curl up for a gut shot, pedal with the good leg for a leg shot
	bool lod = true;                     // far ragdolls are stepped at a lower rate
	float lodNear = 900.0f, lodMid = 2200.0f, lodRateMid = 30.0f, lodRateFar = 20.0f;   // game units, steps per second
	float frameBudgetMs = 2.5f;          // plugin time per frame it aims for; over it the step rates drop and new ragdolls are left to the game (0 = no limit)
	float floorHalfMesh = 12.0f, floorHalfFlat = 20.0f;   // half size (metres) of the safety floor under the ground mesh / of the flat floor used without a mesh; the engine builds it from 2 triangles per square metre, so 100 cost ~30 ms
	bool knockdown = true;               // living actors knocked down by the game (explosion blast, knocked out) get Delirium until the game starts getting them up
	bool playerDeath = true;              // the player's own death ragdoll gets Delirium too (needs the PlayerCharacter[206] slot probe)
	// reactions
	bool burnByFlames = true; bool burn = true, shock = true, explosion = true, gutCurl = true, fall = true, dumpNodes = true, burnByDamageTicks = true;
	float burnBalanceSeconds = 1.2f, burnFlailSeconds = 4.0f; int dotTicks = 3; float dotWindow = 6.0f;
	float shockBalanceSeconds = 0.6f, shockSeconds = 2.5f;
	float explosionSeconds = 1.6f, explosionRollChance = 0.3f, explosionWritheChance = 0.3f;
	float gutCurlChance = 0.9f, gutCurlSeconds = 5.0f;
	float fallMinHeight = 100.0f, fallCatchChance = 0.5f;
	float flailStiffness = 12.0f, flailAmplitude = 1.3f, flailPeriod = 0.8f;
	char burnKeywords[96] = "";           // node-name fragments (comma separated) that mark a burning actor; empty = off until DumpNodes has shown what the game attaches
	char shockKeywords[96] = "";          // same, for an electrocuted actor
};
void ObserveSetExtra(const ExtraCfg& c);
// ReloadKey: virtual-key code; pressing it while the game is in front calls fn (0 = no hot key).
void ObserveSetReloadHook(void (*fn)(), int vk);

#include "nvse_min.h"
extern NVSEConsoleInterface* g_console;
