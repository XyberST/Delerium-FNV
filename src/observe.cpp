#include <cmath>
#include <cctype>
#include <string>
#include <vector>
#include "observe.h"
#include "settings.h"
#include "actor.h"
#include "rig.h"
#include "mathx.h"
#include "ingame.h"
#include "pick.h"
#include "ground.h"
#include "statics.h"
#include "couple.h"
#include "face.h"
#include "rundir.h"
#include "wounds.h"
#include "flames.h"
#include "frames.h"
#include "drama.h"
#include "weapon.h"
#include "hitdata.h"
#include "probe.h"
#include "log.h"
#include "script.h"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <array>
#include <string>
#include <vector>

static const float kUnit = 0.0142875f;                        // metres per game unit
static EngineApi* g_api; static NmBuild* g_fit; static Rig g_rig;
static bool g_enabled, g_drive = true, g_requireDead = true;
static int g_maxActors = 4; static float g_simSeconds = 8, g_holdSeconds = 300;
static bool g_balance = true, g_dismemberedOk = true; static float g_balanceHealth = 120.0f, g_balanceSeconds = 2.0f, g_balanceMaxSpeed = 6.0f, g_balanceFall = 1.0f, g_balanceVelScale = 0.5f; static int g_balanceSteps = 8; static bool g_balancePush = true;
static bool g_calibDone = false;
static ExtraCfg g_x; static std::vector<std::string> g_burnKw, g_shockKw; static void (*g_reloadFn)() = nullptr; static int g_reloadVk = 0; static float g_fps = 0;
static double NowMs() { static double inv = 0; LARGE_INTEGER c; if (!inv) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); inv = 1000.0 / (double)f.QuadPart; } QueryPerformanceCounter(&c); return (double)c.QuadPart * inv; }
static std::vector<std::string> Split(const char* csv) { std::vector<std::string> r; std::string cur; for (const char* p = csv; ; p++) { if (*p == ',' || !*p) { if (!cur.empty()) r.push_back(cur); cur.clear(); if (!*p) break; } else if (*p != ' ') cur += (char)tolower((unsigned char)*p); } return r; }
static std::vector<uint32_t> g_fireW, g_shockW;
static std::vector<uint32_t> HexList(const char* csv) { std::vector<uint32_t> r; for (const std::string& t : Split(csv)) { char* e = nullptr; const unsigned long v = strtoul(t.c_str(), &e, 16); if (e != t.c_str() && v) r.push_back((uint32_t)v); } return r; }
static bool g_gsDirty = true;   // the game settings are (re)applied: after an ini reload and after a load
void ObserveSetExtra(const ExtraCfg& c) { g_gsDirty = true; g_x = c; g_burnKw = Split(c.burnKeywords); g_shockKw = Split(c.shockKeywords); g_fireW = HexList(c.fireWeapons); g_shockW = HexList(c.shockWeapons); }
void ObserveSetReloadHook(void (*fn)(), int vk) { g_reloadFn = fn; g_reloadVk = vk; }
static bool g_hitLoc = true; static float g_hitMin = 1.0f, g_mulHead = 0.0f, g_mulTorso = 1.0f, g_mulPelvis = 0.8f, g_mulLeg = 0.4f, g_mulArm = 1.3f;
static bool g_driveBodies = true; static float g_driveGain = 1.0f, g_driveMax = 8.0f, g_driveAngGain = 0.4f;
static bool g_realTrusted = false; static int g_realUpsideDown = 0;   // the game's collision has given a floor the right way up at least once; floors seen from below (a sign the reader is wrong)
static bool g_groundTrusted = false;                              // the chosen ray layer has seen a real floor in this run, so a ray that finds nothing means a drop, not a wrong layer
static bool g_worldCollision, g_calibrate, g_groundAuto, g_groundReady = true, g_release = true; static unsigned g_calibTries; static float g_restSpeed = 1.5f; static unsigned g_restFrames = 30; static uint32_t g_groundFilter = 0x011F0025; static float g_groundCell = 0.35f; static int g_groundHalf = 10;
static float g_velScale = 1.0f, g_shotHealth = 1.0f; static bool g_keyframe = true, g_skipDismembered = true;
static int g_started;                                         // sessions begun this run (verbose logging for the first few only)

void ObserveSetDrive(bool on) { g_drive = on; }
void ObserveSetRequireDead(bool on) { g_requireDead = on; }
void ObserveSetDriveBodies(bool on, float gain, float maxSpeed, float angGain) { g_driveBodies = on; g_driveGain = gain; g_driveMax = maxSpeed; g_driveAngGain = angGain; }
void ObserveSetBalance(bool on, float health, float seconds, float maxSpeed, bool dismemberedOk) { g_balance = on; g_balanceHealth = health; g_balanceSeconds = seconds; g_balanceMaxSpeed = maxSpeed; g_dismemberedOk = dismemberedOk; }
void ObserveSetBalanceMore(float fallSeconds, int steps, float velocityScale, bool push) { g_balanceFall = fallSeconds; g_balanceSteps = steps; g_balanceVelScale = velocityScale; g_balancePush = push; }
void ObserveSetHitLocation(bool on, float minKick, float head, float torso, float pelvis, float leg, float arm) { g_hitLoc = on; g_hitMin = minKick; g_mulHead = head; g_mulTorso = torso; g_mulPelvis = pelvis; g_mulLeg = leg; g_mulArm = arm; }
void ObserveSetRelease(bool on, float restSpeed, unsigned restFrames) { g_release = on; g_restSpeed = restSpeed; g_restFrames = restFrames; }
void ObserveSetBodies(bool keyframeGameBodies, bool skipDismembered) { g_keyframe = keyframeGameBodies; g_skipDismembered = skipDismembered; }
void ObserveSetTuning(float velocityScale, float shotHealth) { g_velScale = std::max(0.0f, std::min(velocityScale, 4.0f)); g_shotHealth = std::max(0.1f, shotHealth); }
// an auto-chosen ground layer survives a live reload
void ObserveSetWorld(bool collision, bool calibrate, uint32_t filter, float cell, int half) { g_groundTrusted = false; g_worldCollision = collision; g_calibrate = calibrate; g_groundAuto = filter == 0; if (filter) { g_groundReady = true; g_groundFilter = filter; } else if (!g_calibDone) { g_groundReady = false; g_groundFilter = 0x011F0025; } g_groundCell = std::max(0.15f, cell); g_groundHalf = std::max(2, std::min(half, 16)); }
void ObserveSetLimits(int maxActors, float simSeconds, float holdSeconds) { g_maxActors = std::max(1, std::min(maxActors, 8)); g_simSeconds = simSeconds; g_holdSeconds = holdSeconds; }
void ObserveInit(EngineApi* api, void* fit, const char* dir) {
	g_api = api; g_fit = (NmBuild*)fit; g_enabled = true;
	std::string rp = std::string(dir) + "\\fnv_character_rig.txt";
	if (RigLoad(g_rig, rp)) Log("observe: rig loaded (21 parts)"); else Log("observe: rig %s NOT loaded; nothing will be driven", rp.c_str());
}

// ---- death detection (runs inside the probe thunks: tiny and lock-free) ----
static volatile LONG g_dmgActor[64], g_dmgTick[64], g_dmgN, g_dmgAtk[64]; static float g_dmgRay[64][6];      // and, for a hit by the player, where the camera was and which way it looked (all 0 = not known)
static std::map<uint32_t, DWORD> g_deadSince;    // when an actor was first seen dead (forgotten when it is seen alive): shooting a limb off an old corpse makes the same calls as a kill
static std::map<uint32_t, DWORD> g_dyingSince;   // actors seen going from alive to dying or dead, waiting for their kill burst
static std::map<uint32_t, DWORD> g_refusedLarge; static float g_lodScale = 1.0f; static double g_frameMs = 0;
// Where the attacker of the latest hit on this actor stands (third argument of the damage slot), checked to be a real actor before it is believed.
static bool AttackerPos(uint32_t victim, float out[3]) {
	const DWORD now = GetTickCount(); LONG top = g_dmgN;
	for (LONG i = top - 1; i >= 0 && i >= top - 64; i--) if ((uint32_t)g_dmgActor[i & 63] == victim && now - (DWORD)g_dmgTick[i & 63] <= 600) {
		const uint32_t a = (uint32_t)g_dmgAtk[i & 63]; uint32_t vt = 0;
		if (!a || a == victim || !Rd(a, &vt, 4) || (vt != 0x1086A6C && vt != 0x108AA3C && vt != 0x10870AC)) return false;
		return Rd(a + 0x30, out, 12);
	}
	return false;
}
// Where actors were a moment ago, so a running actor that dies keeps its running speed.
struct PosSample { float x, y, z, vx, vy; DWORD t, vt; };
static std::map<uint32_t, PosSample> g_pos;
static void SamplePos(uint32_t a, DWORD now) {
	float p[3]; if (!Rd(a + 0x30, p, 12)) return;
	auto it = g_pos.find(a);
	if (it == g_pos.end()) { g_pos[a] = PosSample{ p[0], p[1], p[2], 0, 0, now, 0 }; return; }
	PosSample& s = it->second; const float dt = (float)(now - s.t) * 0.001f; if (dt < 0.04f) return;
	if (dt < 0.6f) { const float vx = (p[0] - s.x) / dt * kUnit, vy = (p[1] - s.y) / dt * kUnit; if (std::sqrt(vx * vx + vy * vy) < 40.0f) { s.vx = vx; s.vy = vy; s.vt = now; } }   // a teleport is not a speed
	s.x = p[0]; s.y = p[1]; s.z = p[2]; s.t = now;
}
static float DistToPlayer(uint32_t actor) { uint32_t pl = 0; float ap[3], pp[3]; if (Rd(0x011DEA3C, &pl, 4) && pl && Rd(actor + 0x30, ap, 12) && Rd(pl + 0x30, pp, 12)) { const float dx = ap[0] - pp[0], dy = ap[1] - pp[1], dz = ap[2] - pp[2]; return std::sqrt(dx * dx + dy * dy + dz * dz); } return -1.0f; }
static int DamageTicks(uint32_t actor, DWORD windowMs) { DWORD now = GetTickCount(); int n = 0; LONG top = g_dmgN; for (LONG i = top > 64 ? top - 64 : 0; i < top; i++) if ((uint32_t)g_dmgActor[i & 63] == actor && now - (DWORD)g_dmgTick[i & 63] <= windowMs) n++; return n; }
static volatile LONG g_worldCalls, g_oddVt, g_ours;          // g_ours: set while we make our own motion-type calls
static volatile LONG g_wake[32], g_ww;                      // collision objects the game switched back to a simulated motion type (a grab, an impulse)
static volatile LONG g_lastDmgActor, g_lastDmgTick;
static volatile LONG g_mtAll, g_mtDyn, g_plDmg, g_mtRingN; static volatile LONG g_mtPtr[128], g_mtTick[128], g_mtVal[128];   // every motion-type call (object, time, new type) for the player diagnostics
static volatile LONG g_q[16], g_qw, g_qr; static volatile LONG g_lastQ, g_lastQTick;
static volatile LONG g_hdActor[32], g_hdTick[32], g_hdLoc[32], g_hdFlags[32], g_hdWeap[32], g_hdWType[32], g_hdDmg[32], g_hdProj[32], g_hdN, g_hdHook; static float g_hdAt[32][3];       // the game's hit data of the latest hits
static volatile LONG g_pushActor[16], g_pushTick[16], g_pushN;
static bool RecentPush(uint32_t actor, DWORD now, DWORD ms) { for (LONG i = g_pushN - 1; i >= 0 && i >= g_pushN - 16; i--) if ((uint32_t)g_pushActor[i & 15] == actor && now - (DWORD)g_pushTick[i & 15] <= ms) return true; return false; }
static volatile LONG g_impN, g_driven, g_impMotion[256], g_impTick[256]; static float g_impJ[256][3];   // impulses the game applied to dynamic motions (recorded on any thread, read by the sessions)                                                                         // actors PushActorAway was called for
// The damage slot runs inside the game's hit handling, whose hit record (see hitdata.h) sits in a caller frame: look through the stack for a pointer to something shaped like that and aimed at this actor.
static void KeepHit(uint32_t actor, const HitData& h, DWORD now) {
	const LONG i = (InterlockedIncrement(&g_hdN) - 1) & 31;
	g_hdActor[i] = (LONG)actor; g_hdTick[i] = (LONG)now; g_hdLoc[i] = h.location; g_hdFlags[i] = (LONG)h.flags; g_hdWeap[i] = (LONG)h.weaponId; g_hdWType[i] = h.type; g_hdDmg[i] = h.baseDamage; g_hdProj[i] = h.projectiles; memcpy(g_hdAt[i], h.at, 12);
}
// CopyHitData(record) on an actor's process: the game notes every hit there, so this is the sure way to it (v0.47). The scan below stays for when the hook could not be placed.
static void HitRecorded(uint32_t process, uint32_t record, DWORD now) {
	uint32_t target = 0, own = 0; HitData h; if (!Rd(record + 4, &target, 4) || target < 0x10000 || !Rd(target + 0x68, &own, 4) || own != process || !ReadHitData(record, target, 0, h)) return;
	KeepHit(target, h, now); InterlockedIncrement(&g_hdHook);
	static int said = 0; if (said++ < 40) Log("hit: actor %08X location %d weapon %08X (type %d, base damage %d, %d projectiles) damage %.1f flags %08X", target, h.location, h.weaponId, h.type, h.baseDamage, h.projectiles, h.damage, h.flags);
}
static void ScanHitData(uint32_t actor, const uint32_t* stack, DWORD now) {
	if (g_hdHook > 0) return;
	HitData h, best; bool found = false;
	for (int k = 4; k < 4 + 400 && !best.weapon; k++) {
		uint32_t p = 0; if (!Rd((uint32_t)(uintptr_t)&stack[k], &p, 4)) break;
		if (ReadHitData(p, actor, stack[3], h) && (!found || h.weapon)) { best = h; found = true; }          // one without a weapon only when there is no better
	}
	const char* from = "stack"; if (!best.weapon && LastHitData(actor, h) && h.weapon && (!stack[3] || h.attacker == stack[3]) && !found) { best = h; found = true; from = "process"; }
	static int said = 0; if (said++ < 10) { if (found) Log("hit data (%s): actor %08X location %d skill %d flags %08X weapon %08X (type %d, base damage %d, %d projectiles) damage %.1f attacker %08X", from, actor, best.location, best.skill, best.flags, best.weaponId, best.type, best.baseDamage, best.projectiles, best.damage, best.attacker); else Log("hit data: none found for actor %08X, attacker %08X", actor, stack[3]); }
	if (!found) return;
	KeepHit(actor, best, now);
}
struct HitRec { bool ok = false; int loc = -1; uint32_t flags = 0, weap = 0; const char* from = "hit"; int wtype = -1, dmg = 0, proj = 0, landed = 0; DWORD tick = 0; float at[3] = { 0, 0, 0 }; };
static DWORD LastDamage(uint32_t actor, uint32_t* attacker = nullptr) { const LONG top = g_dmgN; for (LONG i = top - 1; i >= 0 && i >= top - 64; i--) if ((uint32_t)g_dmgActor[i & 63] == actor) { if (attacker) *attacker = (uint32_t)g_dmgAtk[i & 63]; return (DWORD)g_dmgTick[i & 63]; } return 0; }
static bool LastAim(uint32_t actor, DWORD now, float* ray) {      // the player's aim when the latest hit on this actor landed
	const LONG top = g_dmgN; for (LONG i = top - 1; i >= 0 && i >= top - 64; i--) if ((uint32_t)g_dmgActor[i & 63] == actor) { memcpy(ray, g_dmgRay[i & 63], 24); const float l = ray[3] * ray[3] + ray[4] * ray[4] + ray[5] * ray[5]; return now - (DWORD)g_dmgTick[i & 63] < 1000 && std::fabs(l - 1.0f) < 0.05f; }
	return false;
}
static HitRec RecentHit(uint32_t actor, DWORD now) {
	HitRec r; LONG top = g_hdN;
	for (LONG i = top - 1; i >= 0 && i >= top - 32; i--) if ((uint32_t)g_hdActor[i & 31] == actor && now - (DWORD)g_hdTick[i & 31] <= 800) { r.ok = true; r.loc = (int)g_hdLoc[i & 31]; memcpy(r.at, g_hdAt[i & 31], 12); r.flags = (uint32_t)g_hdFlags[i & 31]; r.weap = (uint32_t)g_hdWeap[i & 31]; r.wtype = (int)g_hdWType[i & 31]; r.dmg = (int)g_hdDmg[i & 31]; r.proj = (int)g_hdProj[i & 31]; r.tick = (DWORD)g_hdTick[i & 31];
		for (LONG j = i; j >= 0 && j >= top - 32; j--) if ((uint32_t)g_hdActor[j & 31] == actor && (uint32_t)g_hdWeap[j & 31] == r.weap && r.tick - (DWORD)g_hdTick[j & 31] <= 40) r.landed++;   // the pellets of one shot land together
		if (r.weap || (r.flags & 0x2000)) return r;
		break; }
	HitData h; if (DamageTicks(actor, 800) > 0 && LastHitData(actor, h) && h.weapon) { r.ok = true; r.loc = h.location; memcpy(r.at, h.at, 12); r.flags = h.flags; r.weap = h.weaponId; r.wtype = h.type; r.dmg = h.baseDamage; r.proj = h.projectiles; r.landed = 1; r.tick = LastDamage(actor); r.from = "last hit"; }   // the game's own note of it
	return r;
}
// How hard the latest hit on this actor was (see weapon.h), -1 when the weapon is not a gun or not known.
static float HitPower(uint32_t actor, float ratio, HitRec& r, WeaponHit& w) {
	if (!g_x.hitData) return -1.0f;
	const DWORD now = GetTickCount(); r = RecentHit(actor, now); if (r.flags & 0x2000) return -1.0f;                                                  // 0x2000: an explosion did it
	if (!r.weap) {                                                                             // no record of it: the gun in the shooter's hands
		uint32_t atk = 0; HitData h; const DWORD t = LastDamage(actor, &atk); if (!t || now - t > 800 || !atk || atk == actor || RecentPush(actor, now, 800) || !HeldWeapon(atk, h)) return -1.0f;
		r.weap = h.weaponId; r.wtype = h.type; r.dmg = h.baseDamage; r.proj = h.projectiles; r.landed = 1; r.tick = t; r.from = "held";
	}
	if (r.dmg <= 0 && r.proj <= 0) return -1.0f;
	w.type = r.wtype; w.damage = r.dmg; w.projectiles = r.proj; w.landed = r.landed;
	float a[3], v[3]; if (AttackerPos(actor, a) && Rd(actor + 0x30, v, 12)) w.metres = std::sqrt((a[0] - v[0]) * (a[0] - v[0]) + (a[1] - v[1]) * (a[1] - v[1]) + (a[2] - v[2]) * (a[2] - v[2])) * kUnit;
	return PowerOnBody(WeaponPower(w, 40.0f, 10.0f), ratio);
}
void ObserveOnHit(int role, uint32_t thisPtr, const uint32_t* stack) {
	if (!g_enabled) return;
	DWORD now = GetTickCount();
	if (role == kRoleWorld || role == kRolePick) { uint32_t vt = 0; InterlockedIncrement(&g_worldCalls); if (Rd(thisPtr, &vt, 4) && vt == 0x10C40B4) PickSetWorld(thisPtr); else g_oddVt = (LONG)vt; return; }   // any call on a bhkWorld tells us the physics world
	if (role == kRoleHit) { if (g_x.hitData) HitRecorded(thisPtr, stack[1], now); return; }
	if (role == kRoleMotionType && g_ours) return;
	if (role == kRoleMotionType) { InterlockedIncrement(&g_mtAll); if (stack[1] == 1) InterlockedIncrement(&g_mtDyn); LONG ri = (InterlockedIncrement(&g_mtRingN) - 1) & 127; g_mtPtr[ri] = (LONG)thisPtr; g_mtTick[ri] = (LONG)now; g_mtVal[ri] = (LONG)stack[1]; }
	if (role == kRoleDamage) { uint32_t pl0 = 0; if (Rd(0x011DEA3C, &pl0, 4) && pl0 == thisPtr) InterlockedIncrement(&g_plDmg); }
	if (role == kRoleImpulse) { if (!g_driven || !g_x.tapImpulses) return; float J[3]; if (!Rd(stack[1], J, 12)) return; const LONG i = (InterlockedIncrement(&g_impN) - 1) & 255; g_impMotion[i] = (LONG)thisPtr; g_impTick[i] = (LONG)now; g_impJ[i][0] = J[0]; g_impJ[i][1] = J[1]; g_impJ[i][2] = J[2]; return; }
	if (role == kRolePush) { LONG pi = (InterlockedIncrement(&g_pushN) - 1) & 15; g_pushActor[pi] = (LONG)stack[1]; g_pushTick[pi] = (LONG)now; static int ps = 0; if (ps++ < 8) { float f; memcpy(&f, &stack[5], 4); Log("push: PushActorAway on actor %08X, force %.1f", stack[1], f); } return; }
	if (role == kRoleDamage && g_x.hitData) ScanHitData(thisPtr, stack, now);
	if (role == kRoleDamage && !g_x.playerDeath) { uint32_t pl = 0; if (Rd(0x011DEA3C, &pl, 4) && pl == thisPtr) return; }
	if (role == kRoleDamage) { g_lastDmgActor = (LONG)thisPtr; g_lastDmgTick = (LONG)now; LONG di = InterlockedIncrement(&g_dmgN) - 1;
		{ float* ray = g_dmgRay[di & 63]; memset(ray, 0, 24); uint32_t pl = 0, sg = 0, cam = 0; WorldXform c;
			if (g_x.aimHit && stack[3] && Rd(0x011DEA3C, &pl, 4) && pl == stack[3] && Rd(0x011DEB7C, &sg, 4) && sg && Rd(sg + 0xAC, &cam, 4) && cam && NodeWorld(cam, c)) { memcpy(ray, c.T, 12); ray[3] = c.R[0]; ray[4] = c.R[3]; ray[5] = c.R[6]; } }      // a camera looks along its own x axis
		g_dmgActor[di & 63] = (LONG)thisPtr; g_dmgTick[di & 63] = (LONG)now; g_dmgAtk[di & 63] = (LONG)stack[3]; }
	else if (role == kRoleMotionType && (stack[1] == 1 || stack[1] == 2 || stack[1] == 3 || stack[1] == 6) && now - (DWORD)g_lastDmgTick > 100) { LONG w = InterlockedIncrement(&g_ww) - 1; g_wake[w & 31] = (LONG)thisPtr; }
	else if (role == kRoleMotionType && stack[1] == 1 /* dynamic */ && now - (DWORD)g_lastDmgTick <= 100) {
		LONG a = g_lastDmgActor;
		if (!a || (a == g_lastQ && now - (DWORD)g_lastQTick < 1000)) return;                 // the burst is 36 calls; queue the actor once
		g_lastQ = a; g_lastQTick = (LONG)now;
		LONG w = InterlockedIncrement(&g_qw) - 1; g_q[w & 15] = a;
	}
}

// ---- sessions ----
struct WorldBuild; static void BuildFree(WorldBuild* b);
struct Session {
	WorldBuild* build = nullptr; float ratio = -1;                 // the collision world being put together for it; leg length next to the player's
	double errSum = 0; unsigned errN = 0; float errTop = 0;         // how far the two bodies were apart, for the summary
	double stageMs[3] = { 0, 0, 0 };                              // start-up timings
	float lastHitT = -9, lastImpT = -9, extended = 0; int hits = 0, hitWType = -1; LONG impSeen = 0; DWORD startTick = 0, dmgSeen = 0;   // shooting it while it is dying; the weapon type of the killing hit
	bool real = false; bool gOpen = false; float gFrom = 0;                      // the ground under it has a drop deeper than the rays reached; the body's height when that mesh was asked for
	float shakeSign = 1.0f; bool needDynamic = false, resyncArmed = true, pendShorten = false; float shortenAt = 0, peakSpeed = 0, impScale = 1; int driveWorstPart = -1, nGround = 0; const char* endWhy = nullptr;   // death fallback; resync hysteresis; deferred shortening; the end-of-session summary
	float driveMaxErr = 0, lastResync = -9, gcx = 0, gcy = 0, gLow = 0, gLast = -9; int errFrames = 0, resyncs = 0, wakes = 0; bool meshed = false; GroundGrid* gnext = nullptr;   // blocked-body resync, ground following
	bool drown = false; float waterZ = 0;                       // died in water
	uint32_t unconState = 3; bool hitFire = false, hitShock = false, blastHit = false; int hitLoc = -1;   // life state it went down with (3 unconscious, 6 essential down); the game's hit data
	bool unconscious = false; int woundPart = -1; int lodFrame = 0; float lodRate = 0;   // life state 3; the rig part that was hit (-1 unknown); distance-based step rate
	bool knock = false; int knockState = 0;                      // a living actor knocked down (game knock state 1 explode, 3 knocked out), not a corpse
	int phase = 0;                                              // 1 pose sampled, 2 simulating, 3 holding the final pose
	uint32_t actor = 0, root = 0, vt0 = 0, refId = 0; WorldXform rootW{}; bool verbose = false; unsigned id = 0;
	uint32_t bone[21]{}, boneA[21]{}, boneB[21]{};
	std::vector<uint32_t> order; std::map<uint32_t, int> rotPart, posPart;
	struct NodeId { uint32_t node, parent, name; }; std::vector<NodeId> ids; unsigned warm = 0;
	GroundGrid* ground = nullptr; bool groundFailed = false; unsigned groundHits = 0;
	V3 p0[21]{}; Q q0[21]{}; LARGE_INTEGER t0{}, last{};
	NmWorld* world = nullptr; NmAgent* agent = nullptr;
	unsigned frame = 0, calm = 0, hold = 0, redrives = 0, nWritten = 0, nPropagated = 0, lifeCheck = 0;
	float tr[21 * 7]{}, prev[21 * 3]{}, driveErr = 0;
	std::map<uint32_t, V3> wrote;                               // game-world bone translation we last wrote
	std::vector<uint32_t> cos; LONG wakeSeen = 0;
	float balanceT = 0, balanceFor = 0; bool relaxed = false, kneel = false; float pelvis0 = 0;
	float realFast = 99, simTime = 0, simAcc = 0, calmT = 0, rt = 0, floorDrop = 0; int kind = 0;             // simulated seconds; step accumulator; calm time; reaction clock; metres to the floor if airborne; 0 normal 1 burn 2 shock 3 thrown 4 fall
	bool nodeBurn = false, nodeShock = false; int dotCount = 0; float lastFastest = 0;
	std::vector<ScriptMsg> smsgs;                                // messages from reaction scripts this session uses (timeline value = index)
	struct TA { float t; int a; float v; }; std::vector<TA> tl; size_t tlNext = 0;               // scripted reactions: (time, action, value)
	double costSum = 0, costMax = 0, beginMs = 0, startMs = 0; unsigned costN = 0;
	unsigned hiddenMask = 0; bool headGone = false, legGone = false, balancing = false;   // rig parts whose bones are scaled away (cut off); head among them; trying to stay on its feet
	uint32_t bhk = 0; int worldTry = 0;                                           // the bhkWorld this body is in
	bool gutPain = false; float painFrom = -1, painTo = -1;     // a gut shot: hands on the belly from the start, curled up on the floor between these times
	int mode = 0;                                               // 1 = the game's own bodies are driven by velocity; 0 = bones are written (old way)
	CoupleBody couple; bool coupled = false; bool creature = false; V3 gravity{ 0, 0, -9.81f };   // [Drive] Coupling: the link to the game's ragdoll; the game's gravity in the root frame, m/s^2
	V3 tripDir{ 0, 0, 0 }; float runSpeed = 0, rawKick = 0;                       // where and how fast it was running; the game's kick on the part that was hit, before any limit
	bool throes = false; int reacts = 0; float lastReact = -9;                     // struggles on the floor once it is down; the last time a bullet made the engine react
	NmBuild* fit = nullptr; V3 anchor[21];                       // a creature's own body, made from its own bone lengths (null: the man's), and where each part's joint is in it
	bool trunk = false; Q trunkMan[5]; mutable bool rawSet = false; mutable Q raw0[5]; mutable float drift[5] = { 0, 0, 0, 0, 0 };   // the trunk's directions are taken from its joints (frames.h); how far its bones' own axes strayed from them, degrees
	Session() { for (int i = 0; i < 21; i++) anchor[i] = g_rig.part[i].anchor; }
	~Session() { if (fit && g_api) g_api->nm_build_destroy(fit); }
	Session(const Session&) = delete; Session& operator=(const Session&) = delete;
	NmBuild* body() const { return fit ? fit : g_fit; }
	float size = 1;                                             // how much bigger than a man a creature is; part of rootW.S, so the simulation sees a body of a man's size
	V3 jitV{ 0, 0, 0 }, jitA{ 0, 0, 0 }; double jitSum = 0; unsigned jitN = 0; uint32_t jitNode = 0;      // how much the game's chest body trembles: the change of its speed's change, frame by frame
	float letGo = 1;                                             // old drive: 1 = driven, falls to 0 once the body lies still, and the game has it back
	struct DBody { uint32_t node, body, motion; V3 gap{ 0, 0, 0 }; };   // gap: the part of the way to its target that a creature's own bones never close (game units)
	 std::vector<DBody> dbodies; float firstErr = -1;                // the game's collision objects we keyframed; wake calls already looked at
};
static std::vector<Session*> g_active; static std::map<uint32_t, DWORD> g_recent, g_recentKnock;

static const char* PartName(int i);
static bool BoneRoot(const Session& s, uint32_t node, V3& pos, Q& rq) {      // metres and rotation in the actor's root frame
	WorldXform w; if (!NodeWorldUnhidden(node, w)) return false;                // a cut-off bone is scaled to nothing, which would fold the parts below it into one point
	V3 d{ w.T[0] - s.rootW.T[0], w.T[1] - s.rootW.T[1], w.T[2] - s.rootW.T[2] };
	pos = mulMTV(s.rootW.R, d) * ((s.rootW.S != 0 ? 1.0f / s.rootW.S : 1.0f) * kUnit);
	float RR[9]; mulMTM(s.rootW.R, w.R, RR); normaliseCols(RR); rq = fromMat(RR); return true;
}
static bool CapturePose(const Session& s, V3* pos, Q* rq) {   // partRot = boneRot * conj(offset); partPos = joint - partRot * anchor
	V3 at[21];
	for (int i = 0; i < 21; i++) {
		V3 pr, pa, pb; Q br, qa, qb;
		if (!BoneRoot(s, s.bone[i], pr, br) || !BoneRoot(s, s.boneA[i], pa, qa) || !BoneRoot(s, s.boneB[i], pb, qb)) return false;
		rq[i] = norm(mul(br, conj(g_rig.part[i].offset))); at[i] = (pa + pb) * 0.5f;
	}
	Q f[5]; if (s.trunk && TrunkFrames(at, f)) {
		for (int k = 0; k < 5; k++) {
			const Q now = norm(mul(f[k], s.trunkMan[k])), raw = mul(conj(now), rq[kTrunk[k]]); if (!s.rawSet) s.raw0[k] = raw;
			const float w = std::min(1.0f, std::fabs(mul(conj(s.raw0[k]), raw).w)); s.drift[k] = std::max(s.drift[k], 2 * std::acos(w) * 57.3f); rq[kTrunk[k]] = now;
		}
		s.rawSet = true;
	}
	for (int i = 0; i < 21; i++) pos[i] = at[i] - rot(rq[i], s.anchor[i]);
	return true;
}
// A creature's own body. Its limbs are not a man's times one number (a super mutant's thigh is 1.41 times, its shin 1.11), so a scaled man never fitted and was dragged along stiffly (v0.52).
// Each joint is measured in its parent part's own frame from the pose it died in, which does not depend on that pose, and the engine's body is rebuilt on those lengths.
static bool CreatureFit(Session& s) {
	Q br[21], rq[21]; V3 at[21], ja, jb; Q t;
	for (int i = 0; i < 21; i++) {
		if (!BoneRoot(s, s.bone[i], ja, br[i])) return false; rq[i] = norm(mul(br[i], conj(g_rig.part[i].offset)));
		if (!BoneRoot(s, s.boneA[i], ja, t) || !BoneRoot(s, s.boneB[i], jb, t)) return false; at[i] = (ja + jb) * 0.5f;
	}
	{                                                                             // the trunk faces where its joints say, by the same rule as a man's
		V3 mj[21]; Q mq[21], fm[5], fc[5]; bool ok = true; for (int i = 0; i < 21 && ok; i++) { float o[3], pp[3], qq[4]; ok = g_api->nm_build_part_joint(g_fit, i, o) >= 0 && g_api->nm_build_part_frame(g_fit, i, pp, qq) >= 0; mj[i] = { o[0], o[1], o[2] }; mq[i] = norm(Q{ qq[0], qq[1], qq[2], qq[3] }); }
		static int said = 0; if (said++ < 3) {
			std::string l; char b[160]; for (int i = 0; i < 21; i++) { WorldXform x; std::string pn; const uint32_t par = NodeParent(s.bone[i]); if (par) NodeName(par, pn); if (!NodeLocal(s.bone[i], x)) continue; snprintf(b, sizeof b, "%s < %s (%.1f %.1f %.1f)  ", g_rig.part[i].ref.c_str(), pn.c_str(), x.T[0], x.T[1], x.T[2]); l += b; }
			for (size_t i = 0; i < l.size(); i += 400) Log("observe[%u]: skeleton: %s", s.id, l.substr(i, 400).c_str());
			l.clear(); for (int i = 0; ok && i < 21; i++) { int32_t q = -1; float m, r, h; g_api->nm_build_part_info(g_fit, i, &m, &r, &h, &q); if (q < 0) continue; const V3 man = rot(conj(mq[q]), mj[i] - mj[q]), its = rot(conj(rq[q]), at[i] - at[q]); snprintf(b, sizeof b, "%s %.0f, ", PartName(i), 57.3f * std::acos(std::max(-1.0f, std::min(1.0f, dot(man, its) / std::max(1e-6f, len(man) * len(its)))))); l += b; }
			Log("observe[%u]: joints turned next to a man's by the bones' own axes, degrees: %s", s.id, l.c_str());
		}
		if (ok && g_x.creatureTrunk && TrunkFrames(mj, fm) && TrunkFrames(at, fc)) { s.trunk = true; for (int k = 0; k < 5; k++) { s.trunkMan[k] = mul(conj(fm[k]), mq[kTrunk[k]]); rq[kTrunk[k]] = norm(mul(fc[k], s.trunkMan[k])); } }
	}
	float J[63], R[84], old[3], ratio[21]; V3 now[21], was[21]; Q rot0[21]; int32_t parent[21]; int odd = 0, worst = -1; float worstTurn = 0;
	for (int i = 0; i < 21; i++) {
		float m, rad, half, pp[3], qq[4]; if (g_api->nm_build_part_info(g_fit, i, &m, &rad, &half, &parent[i]) < 0 || g_api->nm_build_part_joint(g_fit, i, old) < 0 || g_api->nm_build_part_frame(g_fit, i, pp, qq) < 0) return false;
		was[i] = { old[0], old[1], old[2] }; rot0[i] = norm(Q{ qq[0], qq[1], qq[2], qq[3] }); memcpy(R + i * 4, qq, sizeof qq); const int p = parent[i]; ratio[i] = 1;
		if (p < 0) now[i] = was[i];
		else {
			if (p >= i) return false;
			const V3 man = rot(conj(rot0[p]), was[i] - was[p]), its = rot(conj(rq[p]), at[i] - at[p]); const float lm = len(man), li = len(its); V3 use = its;
			ratio[i] = lm > 1e-4f ? li / lm : 1.0f;
			if (!(ratio[i] > 0.35f && ratio[i] < 2.5f)) { odd++; use = man; }                    // a cut-off or missing bone: a man's length
			else { const float c = dot(man, its) / (lm * li), turn = std::acos(std::max(-1.0f, std::min(1.0f, c))) * 57.3f; if (turn > worstTurn) { worstTurn = turn; worst = i; } }
			now[i] = now[p] + rot(rot0[p], use);
		}
		J[i * 3] = now[i].x; J[i * 3 + 1] = now[i].y; J[i * 3 + 2] = now[i].z;
	}
	static int said = 0; const bool say = said++ < 12;
	if (say) Log("observe[%u]: creature bones next to a man's, after sizing: thigh %.2f, shin %.2f, right shin %.2f | hip %.2f, spine %.2f %.2f %.2f %.2f, neck %.2f, head %.2f | clavicle %.2f, shoulder %.2f, upper arm %.2f, forearm %.2f; %d unusable; most turned: %s by %.0f degrees", s.id, ratio[2], ratio[3], ratio[6], ratio[1], ratio[7], ratio[8], ratio[9], ratio[10], ratio[11], ratio[12], ratio[13], ratio[14], ratio[15], ratio[16], odd, worst >= 0 ? g_rig.part[worst].ref.c_str() : "none", worstTurn);
	if (odd > 5) { if (say) Log("observe[%u]: too few usable bones for a body of its own: the old drive", s.id); return false; }
	NmBuild* b = g_api->nm_build_remap(g_fit, J, R, 0); if (!b) { char e[256] = ""; g_api->nm_last_error(e, sizeof e); if (say) Log("observe[%u]: no body of its own: %s", s.id, e); return false; }
	V3 an[21];
	for (int i = 0; i < 21; i++) { float pp[3], qq[4]; if (g_api->nm_build_part_frame(b, i, pp, qq) < 0) { g_api->nm_build_destroy(b); return false; } an[i] = rot(conj(norm(Q{ qq[0], qq[1], qq[2], qq[3] })), now[i] - V3{ pp[0], pp[1], pp[2] }); if (!(len(an[i]) < 2.0f)) { g_api->nm_build_destroy(b); return false; } }
	for (int i = 0; i < 21; i++) s.anchor[i] = an[i];
	s.fit = b; return true;
}
static void Free(Session* s) {
	delete s->ground; s->ground = nullptr; delete s->gnext; s->gnext = nullptr; BuildFree(s->build); s->build = nullptr;
	if (s->agent) g_api->nm_agent_destroy(s->agent);
	if (s->world) g_api->nm_world_destroy(s->world);
	s->agent = nullptr; s->world = nullptr;
}
static int Depth(uint32_t n) { int d = 0; while (n && d < 64) { n = NodeParent(n); d++; } return d; }
static float Deviation(const Session& s, uint32_t* worst = nullptr, V3* worstD = nullptr) {   // how far the game has moved the bones we wrote
	float dev = 0;
	for (auto& kv : s.wrote) { WorldXform w; if (!NodeWorld(kv.first, w)) continue; V3 d{ w.T[0] - kv.second.x, w.T[1] - kv.second.y, w.T[2] - kv.second.z }; float l = len(d); if (l > dev) { dev = l; if (worst) *worst = kv.first; if (worstD) *worstD = d; } }
	return dev;
}

static unsigned g_worldFails;
static uint32_t BodyWorld(const Session& s) {   // the hkpWorld this actor's own ragdoll is in, from the first bone that has a body (the pelvis bone has none), or 0
	for (int i = 0; i < 21; i++) {
		uint32_t co = 0, vt = 0, body = 0, hkb = 0, hkw = 0;
		if (s.bone[i] && Rd(s.bone[i] + 0x1C, &co, 4) && co && Rd(co, &vt, 4) && vt == 0x10C53DC && Rd(co + 0x10, &body, 4) && body && Rd(body + 8, &hkb, 4) && hkb && Rd(hkb + 8, &hkw, 4) && hkw > 0x10000 && !(hkw & 3)) return hkw;
	}
	return 0;
}
static uint32_t WorldHk() { uint32_t hk = 0; if (PickWorld()) Rd(PickWorld() + 8, &hk, 4); return hk; }
// The world of this corpse's own cell. Up to v0.49 its Havok world stayed unknown (only the pelvis was asked), and the game's global pointer, the outdoor world, was taken for bodies that lay indoors: no floor at all.
static void EnsureWorld(const Session& s) {
	const uint32_t hkw = BodyWorld(s); char how[200] = {}; uint32_t w = PickFindWorld(s.actor, hkw, how, sizeof how);
	static uint32_t last = 0; if (w) { if (w != last || s.id <= 3) Log("ray: bhkWorld %08X, hkpWorld %08X (%s)", w, hkw, how); last = w; PickSetWorld(w); }
	else { if (g_worldFails++ < 12) Log("ray: physics world not found (%s); world-slot hook calls %ld, last foreign vtable %08X", how, (long)g_worldCalls, (unsigned)g_oddVt); if (hkw) PickSetWorld(0); }   // no rays rather than rays in another world
}
static void UseWorld(Session& s) {   // before each step: the game has used other worlds in between, and the hook follows it
	const uint32_t hkw = BodyWorld(s); if (!hkw) return;
	if (WorldHk() == hkw) { s.bhk = PickWorld(); return; }
	if (s.bhk) PickSetWorld(s.bhk);
	if (WorldHk() != hkw && s.worldTry-- <= 0) { s.worldTry = 60; EnsureWorld(s); }      // the search reads a lot of memory: once a second at most
	s.bhk = WorldHk() == hkw ? PickWorld() : 0;
}

// One-off calibration: which ray layers see the floor, which also see the actor itself, and are the ray end points game units or Havok metres?
struct LayerRes { bool ok = false, floorHit = false, bodyHit = false; float z = 0, nz = 0; };
static int RunLayers(const Session& s, const char* tag, LayerRes* res) {
	WorldXform pel; if (!NodeWorld(s.bone[0], pel)) return 0;
	const float* r = s.rootW.T; int floorHits = 0;
	for (uint32_t layer = 0; layer < 64; layer++) {
		uint32_t filter = 0x011F0000u | layer; bool h1 = false, h2 = false; float f1 = 1, f2 = 1, n1[3] = {}, n2[3] = {};
		const float d0[3] = { r[0], r[1], r[2] + 60 }, d1[3] = { r[0], r[1], r[2] - 60 };                         // straight down through the feet
		const float b0[3] = { pel.T[0] + 80, pel.T[1], pel.T[2] }, b1[3] = { pel.T[0] - 80, pel.T[1], pel.T[2] };   // sideways through the pelvis
		bool ok1 = PickCast(d0, d1, filter, h1, f1, n1), ok2 = PickCast(b0, b1, filter, h2, f2, n2);
		if (!ok1 || !ok2) { Log("ray: layer %02X call not possible", layer); continue; }
		res[layer].ok = true; res[layer].floorHit = h1 && f1 < 1.0f; res[layer].bodyHit = h2 && f2 < 1.0f; res[layer].z = r[2] + 60 - 120 * f1; res[layer].nz = n1[2];
		if (res[layer].floorHit) floorHits++;
		if (g_x.detailLog) Log("ray: [%s] layer %02X  floor %s (z %.1f, normal z %.2f)  body-height %s (fraction %.2f)", tag, layer, h1 ? "HIT " : "miss", res[layer].z, n1[2], h2 ? "HIT " : "miss", f2);
	}
	return floorHits;
}
// A quick yes/no: does a straight-down ray through the feet hit something near the floor on any of a few common layers, with the current world and scale?
static bool FloorWorks(const Session& s) {
	static const uint32_t L[] = { 0x01, 0x25, 0x0D, 0x11, 0x03, 0x02, 0x08, 0x0A };
	const float* r = s.rootW.T; const float d0[3] = { r[0], r[1], r[2] + 60 }, d1[3] = { r[0], r[1], r[2] - 60 };
	for (uint32_t l : L) { bool h = false; float f = 1, n[3] = {}; if (PickCast(d0, d1, 0x011F0000u | l, h, f, n) && h && f < 1.0f && std::fabs(r[2] + 60 - 120 * f - r[2]) <= 40.0f) return true; }
	return false;
}
static bool CalibrateRays(const Session& s) {
	if (!PickWorld()) { Log("ray: no physics world known yet, calibration skipped"); return false; }
	WorldXform pel; if (!NodeWorld(s.bone[0], pel)) return false;
	const float* r = s.rootW.T; Log("ray: bhkWorld %08X, root (%.1f %.1f %.1f), pelvis (%.1f %.1f %.1f)", PickWorld(), r[0], r[1], r[2], pel.T[0], pel.T[1], pel.T[2]);
	static LayerRes res[64]; for (auto& x : res) x = LayerRes();
	if (!FloorWorks(s)) {                                                                    // the world comes from the game and is checked, so no answer means no floor under the feet (in the air, on a ledge)
		if (g_groundAuto && !g_groundReady) { g_groundFilter = 0x011F0025u; g_groundReady = true; }
		Log("ray: no floor right under the feet (in the air or on a ledge): using the default ground layer 25 for now, calibration is tried again on a later kill"); return false;
	}
	int fh = RunLayers(s, std::fabs(PickScale() - 1.0f) < 1e-6f ? "raw units" : (PickScale() < 0.05f ? "game/70" : "game/7"), res); (void)fh;
	Log("ray: world %08X, ray ends in %s", PickWorld(), std::fabs(PickScale() - 1.0f) < 1e-6f ? "raw game units" : (PickScale() < 0.05f ? "game units / 70" : "Havok units (game units / 7)"));
	if (g_groundAuto) {                                                                      // prefer a layer that finds the floor under the feet but not the corpse itself
		int pick = -1;
		for (int pass = 0; pass < 2 && pick < 0; pass++)
			for (int l = 1; l < 64 && pick < 0; l++) { const LayerRes& x = res[l]; if (x.ok && x.floorHit && std::fabs(x.z - r[2]) <= 25.0f && x.nz > 0.5f && (pass == 1 || !x.bodyHit)) pick = l; }
		if (pick < 0) { g_groundFilter = 0x011F0025u; g_groundReady = true; Log("ray: no layer gave a plausible floor under the feet (the actor was probably in the air or thrown): using the default ground layer 25 for now, calibration is tried again on a later kill"); return false; }
		g_groundFilter = 0x011F0000u | (uint32_t)pick; g_groundReady = true; Log("ray: ground layer %02X chosen (floor z %.1f vs root z %.1f%s)", pick, res[pick].z, r[2], res[pick].bodyHit ? ", also sees the body" : "");
	}
	return true;
}

// Ground sampler: (x, y) and the heights in the actor's root frame, metres. Casts a vertical ray in game space and returns the height in the same frame.
static int GroundRayCb(void* ctx, float x, float y, float topM, float bottomM, float& z) {
	Session& s = *(Session*)ctx; if (s.groundFailed) return -1;
	const float toUnits = (s.rootW.S != 0 ? s.rootW.S : 1.0f) / kUnit;                  // metres in the root frame -> game units
	V3 w = mulMV(s.rootW.R, V3{ x * toUnits, y * toUnits, 0 });
	const float top = s.rootW.T[2] + topM * toUnits, bottom = s.rootW.T[2] + bottomM * toUnits;
	float from[3] = { s.rootW.T[0] + w.x, s.rootW.T[1] + w.y, top }, to[3] = { from[0], from[1], bottom };
	bool hit = false; float fr = 1, n[3];
	if (!PickCast(from, to, g_groundFilter, hit, fr, n)) { s.groundFailed = true; return -1; }
	if (!hit || fr >= 1.0f) return 0;
	z = (top - (top - bottom) * fr - s.rootW.T[2]) / toUnits; s.groundHits++; return 1;
}

// A flat floor of its own index: added with nm_world_add_floor it would make the engine index the whole mesh again, and be cut into 1 m squares.
static void AddFloor(NmWorld* w, float x, float y, float z, float half) {
	const int n = std::max(1, (int)std::ceil(half / 4.0f)); const float q = half / n; std::vector<float> p; std::vector<uint32_t> t;
	for (int i = -n; i < n; i++) for (int j = -n; j < n; j++) {
		const uint32_t k = (uint32_t)p.size() / 3; const float a = x + i * q, b = y + j * q, v[12] = { a, b, z, a + q, b, z, a + q, b + q, z, a, b + q, z }; const uint32_t c[6] = { k, k + 1, k + 2, k, k + 2, k + 3 };
		p.insert(p.end(), v, v + 12); t.insert(t.end(), c, c + 6);
	}
	g_api->nm_world_set_mesh(w, 1, p.data(), (int)p.size() / 3, t.data(), (int)t.size() / 3, nullptr);
}

// The game's own collision around a point (metres, root frame) as an engine world, put together over several frames: the bodies are read a few at a time, then handed over in tiles, nearest first.
// BuildMs is shared by every ragdoll in a frame. Once 'ready' (floor and middle tiles in) it can be stepped on while the outer tiles still come in.
static double g_buildLeft = 0, g_buildSpent = 0;                 // this frame's share left; what it took
struct WorldBuild {
	StaticsJob job; std::vector<StaticTile> tile; size_t next = 0; NmWorld* w = nullptr; bool live = false, ready = false, done = false, ok = false;   // live: a session runs in w, which is no longer ours to destroy
	double ms = 0, worst = 0; int frames = 0; unsigned id = 0; float down = 8; float rayFloor = -1;   // rayFloor: how far below the pelvis a ray of the game's own finds something, -1 = nothing or not asked
};
static void BuildFree(WorldBuild* b) { if (!b) return; if (b->w && !b->live) g_api->nm_world_destroy(b->w); delete b; }
static int g_buildSaid = 0;
static WorldBuild* BuildBegin(Session& s, const float c[3], float fallSpeed) {   // null when it is off or the game's world cannot be read
	if (!g_x.realCollision || !g_worldCollision || (g_realUpsideDown >= 4 && !g_realTrusted)) return nullptr;
	uint32_t hk = BodyWorld(s); if (!hk) hk = WorldHk(); if (!hk) return nullptr;
	WorldBuild* b = new WorldBuild(); b->id = s.id; b->down = std::max(8.0f, std::min(fallSpeed, 20.0f));
	if (g_groundReady && !s.groundFailed && PickWorld()) { float z = 0; if (GroundRayCb(&s, c[0], c[1], c[2] + 0.1f, c[2] - b->down, z) == 1) b->rayFloor = c[2] - z; }
	StaticsJob& j = b->job; j.root = s.rootW; j.unitToMetres = kUnit; for (int k = 0; k < 3; k++) j.centre[k] = c[k]; j.radius = g_x.realRadius; j.up = 3.0f; j.down = b->down; j.maxTris = (size_t)std::max(100, g_x.realMaxTris);
	if (!StaticsBegin(j, hk)) { if (g_buildSaid++ < 20) Log("observe[%u]: real collision: the Havok world %08X is not as expected (%s), using the sampled ground", s.id, hk, j.st.unknown.c_str()); delete b; return nullptr; }
	return b;
}
static void BuildSlice(WorldBuild& b, double ms, bool untilReady) {
	const double t0 = NowMs(); auto left = [&] { return ms - (NowMs() - t0); };
	if (!b.job.done && !StaticsWork(b.job, ms)) return;
	StaticsJob& j = b.job;
	if (!b.w) {                                                                                // read completely: is there a floor?
		float facing = 0; const float below = StaticsBelow(j.out, j.centre, facing);
		const bool floor = below >= 0 && facing > 0; if (floor) g_realTrusted = true; else if (below >= 0 && below < 1.5f && ++g_realUpsideDown == 4 && !g_realTrusted) Log("real collision: floors are the wrong way up, switched off for this run (please send this log)");
		b.ok = floor || (below < 0 && g_realTrusted && j.out.count() > 0 && b.rayFloor < 0);     // nothing below is believed only once the reader has proved itself, found something, and the game's own ray finds nothing either
		if (b.ok) { b.w = g_api->nm_world_create(); b.ok = b.w != nullptr; }
		const StaticStats& st = j.st; if (g_buildSaid++ < 20 || (!b.ok && g_buildSaid < 80)) Log("observe[%u]: real collision: %s, %u triangles from %d of %d bodies (%d meshes, %d hulls, %d boxes, %d terrain, %d meshes out of reach, %d turned over; %d unreadable, %d over the limit), floor %.2f m below the pelvis%s%s%s", b.id, b.ok ? "used" : "not used", (unsigned)j.out.count(),
			st.near_, st.bodies, st.meshes, st.hulls, st.boxes, st.terrain, st.far_, st.flipped, st.bad, st.capped, below, below >= 0 && facing < 0 ? " (seen from below)" : "", st.unknown.empty() ? "" : "; unknown shapes", st.unknown.c_str());
		if (!b.ok) { b.ready = b.done = true; return; }
		AddFloor(b.w, j.centre[0], j.centre[1], j.centre[2] - b.down - 1.2f, g_x.floorHalfMesh);
		b.tile = StaticsTiles(j.out, j.centre, j.radius);
	}
	std::vector<uint32_t> idx;
	while (b.next < b.tile.size()) {
		if (b.tile[b.next].dist > 0.5f) b.ready = true;
		if ((b.ready && untilReady) || (ms >= 0 && left() <= 0)) return;
		StaticTile& t = b.tile[b.next]; const size_t n = t.pos.size() / 3; idx.resize(n); for (size_t i = 0; i < n; i++) idx[i] = (uint32_t)i;
		g_api->nm_world_set_mesh(b.w, 2 + b.next, t.pos.data(), (int)n, idx.data(), (int)(n / 3), nullptr); std::vector<float>().swap(t.pos); b.next++;
	}
	b.ready = b.done = true;
}
static void BuildWork(WorldBuild& b, bool force = false) {       // force: as far as 'ready', whatever it takes
	if (b.done || (force && b.ready)) return;
	const bool all = g_x.buildMs <= 0; if (!force && !all && g_buildLeft <= 0) return;
	const double t0 = NowMs(); BuildSlice(b, force || all ? -1.0 : g_buildLeft, force);
	const double c = NowMs() - t0; g_buildLeft -= c; g_buildSpent += c; b.ms += c; b.worst = std::max(b.worst, c); b.frames++;
	if (b.done && b.ok) { static int said = 0; if (said++ < 100) Log("observe[%u]: collision world of %u triangles built in %d slices, %.1f ms in all, the longest %.1f ms", b.id, (unsigned)b.job.out.count(), b.frames, b.ms, b.worst); }
}

static unsigned HiddenMask(const Session& s) {                    // bit i set = rig part i's bone is scaled to (almost) nothing, i.e. cut off
	const float base = (s.rootW.S != 0 ? s.rootW.S : 1.0f) / s.size; unsigned m = 0;
	for (int i = 0; i < 21; i++) { WorldXform w; if (NodeWorld(s.bone[i], w) && w.S < g_x.hiddenScale * base) m |= 1u << i; }
	return m;
}
static unsigned HeadMask() { static unsigned m = 0; if (!m) for (int i = 0; i < 21; i++) if (g_rig.part[i].ref.find("Head") != std::string::npos) m |= 1u << i; return m; }
static unsigned LegMask() { static unsigned m = 0; if (!m) for (int i = 1; i <= 6; i++) m |= 1u << i; return m; }   // thighs, shins, feet
// The game's body parts (limb word bit n: 1 head, 2 head, 3 left upper arm, 4 left forearm, 5 right upper arm, 6 right forearm, 7 left thigh, 8 left calf, 9 left foot,
// 10 right thigh, 11 right calf, 12 right foot) as the rig parts they take with them.
static unsigned LimbPartMask(int flags) {
	if (flags <= 0) return 0;
	static const unsigned part[13] = { 0, 1u << 12, 1u << 12, (1u << 14) | (1u << 15) | (1u << 16), (1u << 15) | (1u << 16), (1u << 18) | (1u << 19) | (1u << 20), (1u << 19) | (1u << 20),
		(1u << 1) | (1u << 2) | (1u << 3), (1u << 2) | (1u << 3), 1u << 3, (1u << 4) | (1u << 5) | (1u << 6), (1u << 5) | (1u << 6), 1u << 6 };
	unsigned m = 0; for (int b = 1; b <= 12; b++) if (flags & (1 << b)) m |= part[b];
	return m;
}
static int HiddenLimb(const Session& s) {                        // index of a rig part whose bone is scaled to (almost) nothing, or -1
	const float base = (s.rootW.S != 0 ? s.rootW.S : 1.0f) / s.size;
	for (int i = 0; i < 21; i++) { WorldXform w; if (NodeWorld(s.bone[i], w) && w.S < g_x.hiddenScale * base) return i; }
	return -1;
}


// Length of the left leg (thigh to calf) in game units: the yardstick for how big an actor is; the player's own skeleton is the human reference.
static float LegLength(uint32_t actor) {
	const uint32_t root = ActorRoot(actor); if (!root) return -1.0f;
	auto b = CollectBones(root); auto t = b.find("Bip01 L Thigh"), c = b.find("Bip01 L Calf"); if (t == b.end() || c == b.end()) return -1.0f;
	WorldXform a, d; if (!NodeWorld(t->second, a) || !NodeWorld(c->second, d)) return -1.0f;
	const float dx = a.T[0] - d.T[0], dy = a.T[1] - d.T[1], dz = a.T[2] - d.T[2]; return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// How big an actor's skeleton is next to the player's: thigh, shin, upper arm, forearm, and their mean (the legs count double). -1 when it cannot be read. Turning a joint does not change these lengths.
static float BodySize(uint32_t actor, float r[4]) {
	static float man[4] = { -1, -1, -1, -1 }; static const char* seg[4][2] = { { "Bip01 L Thigh", "Bip01 L Calf" }, { "Bip01 L Calf", "Bip01 L Foot" }, { "Bip01 L UpperArm", "Bip01 L Forearm" }, { "Bip01 L Forearm", "Bip01 L Hand" } };
	auto read = [&](uint32_t a, float o[4]) {
		const uint32_t root = ActorRoot(a); for (int i = 0; i < 4; i++) o[i] = -1; if (!root) return; auto b = CollectBones(root);
		for (int i = 0; i < 4; i++) { auto u = b.find(seg[i][0]), v = b.find(seg[i][1]); WorldXform x, y; if (u == b.end() || v == b.end() || !NodeWorldUnhidden(u->second, x) || !NodeWorldUnhidden(v->second, y)) continue; o[i] = len(V3{ x.T[0] - y.T[0], x.T[1] - y.T[1], x.T[2] - y.T[2] }); }
	};
	if (man[0] <= 0) { uint32_t pl = 0; if (Rd(0x011DEA3C, &pl, 4) && pl) read(pl, man); }
	float a[4], sum = 0, n = 0; read(actor, a);
	for (int i = 0; i < 4; i++) { r[i] = a[i] > 1 && man[i] > 1 ? a[i] / man[i] : -1.0f; if (r[i] > 0.3f && r[i] < 4.0f) { const float w = i < 2 ? 2.0f : 1.0f; sum += r[i] * w; n += w; } }
	return n > 0 ? sum / n : -1.0f;
}
static float BodyRatio(uint32_t actor) {
	static float base = -1.0f; if (base <= 0) { uint32_t pl = 0; if (Rd(0x011DEA3C, &pl, 4) && pl) base = LegLength(pl); }
	if (base <= 0) return -1.0f; const float l = LegLength(actor); return l > 0 ? l / base : -1.0f;
}
static bool CripFor(uint32_t actor, int& part, V3& dirW);
static void Begin(uint32_t actor, bool knock = false, int knockState = 0, bool needDyn = false) {
	if (!g_x.enabled) return;
	const double b0 = NowMs();
	DWORD now = GetTickCount();
	for (Session* a : g_active) if (a->actor == actor) return;
	uint32_t ls0 = 0xFFFF; Rd(actor + 0x108, &ls0, 4); const bool down = ls0 == 3 || ls0 == 6;                  // unconscious, or an essential actor that cannot die
	const bool uncon = down && g_x.unconscious;
	if (down && !g_x.unconscious) return;
	{ uint32_t plx = 0; if (down && Rd(0x011DEA3C, &plx, 4) && plx == actor) return; }                       // the player going down is left to the game
	if (uncon) { knock = true; knockState = 3; }
	uint32_t plr = 0; Rd(0x011DEA3C, &plr, 4);
	if (ls0 == 0) g_deadSince.erase(actor);
	if (!knock && (ls0 == 1 || ls0 == 2) && actor != plr) {
		auto ds = g_deadSince.find(actor);
		if (ds == g_deadSince.end()) { g_deadSince[actor] = now; if (ls0 == 2 && !needDyn && !g_dyingSince.count(actor)) return; }      // dying right now, or (dead, and nobody saw it alive) an old corpse
		else if (now - ds->second > 2000) { static int said = 0; if (said++ < 12) Log("observe: actor %08X has been dead for %.0f s (a limb shot off, or the corpse hit): not a new death", actor, (now - ds->second) / 1000.0f); return; }
	}
	std::map<uint32_t, DWORD>& rmap = knock ? g_recentKnock : g_recent;
	{ uint32_t avt = 0; Rd(actor, &avt, 4); if (avt == 0x10870AC && !g_x.creatures) return; auto rf = g_refusedLarge.find(actor); if (rf != g_refusedLarge.end() && now - rf->second < 60000) return; }
	auto rc = rmap.find(actor); if (rc != rmap.end() && now - rc->second < (knock ? 3000u : 90000u)) return;         // dying then dead fire two bursts
	int sim = 0; for (Session* a : g_active) if (a->phase < 3) sim++;
	if (sim >= g_maxActors) return;                                                        // only bodies still being simulated count against the limit
	if (g_x.maxDistance > 0) {                                                             // far corpses are not worth the cost: the game's own ragdoll will do
		uint32_t pl = 0; float ap[3], pp[3];
		if (Rd(0x011DEA3C, &pl, 4) && pl && Rd(actor + 0x30, ap, 12) && Rd(pl + 0x30, pp, 12)) { const float dx = ap[0] - pp[0], dy = ap[1] - pp[1], dz = ap[2] - pp[2]; if (dx * dx + dy * dy + dz * dz > g_x.maxDistance * g_x.maxDistance) { rmap[actor] = now; return; } }
	}
	if (g_x.frameBudgetMs > 0 && g_lodScale <= 0.3f && g_active.size() >= 3) { rmap[actor] = now; static int said2 = 0; if (said2++ < 3) Log("observe: over the frame budget with %d ragdolls, leaving actor %08X to the game", (int)g_active.size(), actor); return; }
	if (g_x.minFps > 0 && g_fps > 0 && g_fps < g_x.minFps) { rmap[actor] = now; static int said = 0; if (said++ < 5) Log("observe: frame rate %.0f is below MinFps %.0f, corpse left to the game", g_fps, g_x.minFps); return; }
	if (g_active.size() >= 24) for (size_t i = 0; i < g_active.size(); i++) if (g_active[i]->phase == 3) { Free(g_active[i]); delete g_active[i]; g_active.erase(g_active.begin() + i); break; }   // drop the oldest held pose
	rmap[actor] = now;
	Session* s = new Session(); s->actor = actor; s->id = ++g_started; s->knock = knock; s->knockState = knockState; s->startTick = now; s->needDynamic = needDyn; s->unconscious = uncon; s->unconState = ls0; s->verbose = s->id <= 4;
	if (knock) { static int kn = 0; s->verbose = kn++ < 6; }
	{ const HitRec hr = g_x.hitData ? RecentHit(actor, now) : HitRec();
	  if (hr.ok) {
		s->hitLoc = hr.loc; s->blastHit = (hr.flags & 0x2000) != 0; s->hitWType = hr.wtype;
		for (uint32_t w : g_fireW) if (w == hr.weap) s->hitFire = true;
		for (uint32_t w : g_shockW) if (w == hr.weap) s->hitShock = true;
		if (s->verbose) Log("observe[%u]: the game's hit: location %d, flags %08X, weapon %08X (type %d)%s%s", s->id, hr.loc, hr.flags, hr.weap, hr.wtype, s->hitFire ? ", fire weapon" : "", s->hitShock ? ", shock weapon" : "");
	  } }
	if (s->verbose) { if (knock) Log(uncon ? "observe[%u]: unconscious or essential down (life state %d), actor %08X" : "observe[%u]: knockdown (game knock state %d), actor %08X", s->id, uncon ? (int)ls0 : knockState, actor); else Log("observe[%u]: death burst, actor %08X", s->id, actor); }
	{ uint32_t pl = 0; if (Rd(0x011DEA3C, &pl, 4) && pl == actor) { s->verbose = true; uint8_t tp = 0; uint32_t fp = 0; Rd(actor + 0x64A, &tp, 1); Rd(actor + 0x68C, &fp, 4); Log("observe[%u]: this is the player (third-person flag %u, first-person node %08X)", s->id, (unsigned)tp, fp); } }
	s->root = ActorRoot(actor); Rd(actor, &s->vt0, 4); Rd(actor + 0xC, &s->refId, 4);   // identity, to notice the memory being reused by another actor
	if (!s->root || !NodeWorld(s->root, s->rootW)) { if (s->verbose) Log("observe[%u]: cannot read the actor's 3D", s->id); delete s; return; }
	if (!g_rig.ok || !g_api || !g_fit) { delete s; return; }
	auto bones = CollectBones(s->root);
	{ uint32_t pl = 0; if (Rd(0x011DEA3C, &pl, 4) && pl == actor) { int nb = 0; for (auto& kv : bones) { uint32_t co = 0, vt = 0, tg = 0; if (Rd(kv.second + 0x1C, &co, 4) && co && Rd(co, &vt, 4) && vt == 0x10C53DC && Rd(co + 8, &tg, 4) && tg == kv.second) nb++; }
		Log("observe[%u]: player skeleton has %d collision bodies", s->id, nb); if (nb < 12) { Log("observe[%u]: the player has no ragdoll bodies, left to the game", s->id); delete s; return; } } }
	if (!g_burnKw.empty() || !g_shockKw.empty() || g_x.dumpNodes) {                           // look for what is attached to a burning / shocked actor
		std::string dump; int shown = 0;
		for (auto& kv : bones) {
			std::string nm = kv.first; for (auto& ch : nm) ch = (char)tolower((unsigned char)ch);
			for (auto& k : g_burnKw) if (nm.find(k) != std::string::npos) s->nodeBurn = true;
			for (auto& k : g_shockKw) if (nm.find(k) != std::string::npos) s->nodeShock = true;
			if (g_x.dumpNodes && s->verbose && kv.first.compare(0, 5, "Bip01") != 0 && shown < 80) { dump += kv.first; dump += " | "; shown++; }
		}
		if (g_x.detailLog) for (size_t i = 0; i < dump.size(); i += 200) Log("observe[%u]: other nodes: %s", s->id, dump.substr(i, 200).c_str());
	}
	s->dotCount = DamageTicks(actor, (DWORD)(g_x.dotWindow * 1000.0f));
	uint32_t cvt = 0; Rd(actor, &cvt, 4); const bool isCreature = cvt == 0x10870AC; s->creature = isCreature;
	// Creatures like feral ghouls have fewer spine bones: a missing one is replaced by the nearest bone of the chain (the first part to claim a bone keeps it).
	bool lacks = false;
	auto find = [&](const std::string& n) -> uint32_t {
		auto it = bones.find(n); if (it != bones.end()) return it->second;
		if (!isCreature) return 0; lacks = true;
		const char* alt[4] = { nullptr, nullptr, nullptr, nullptr };
		if (n == "Bip01 Spine2") { alt[0] = "Bip01 Spine1"; alt[1] = "Bip01 Spine"; }
		else if (n == "Bip01 Spine1") { alt[0] = "Bip01 Spine"; }
		else if (n == "Bip01 Neck1") { alt[0] = "Bip01 Neck"; alt[1] = "Bip01 Spine2"; alt[2] = "Bip01 Spine1"; alt[3] = "Bip01 Spine"; }
		else if (n == "Bip01 Neck") { alt[0] = "Bip01 Neck1"; alt[1] = "Bip01 Spine2"; alt[2] = "Bip01 Spine1"; alt[3] = "Bip01 Spine"; }
		for (const char* a : alt) if (a) { auto j = bones.find(a); if (j != bones.end()) { static int sub = 0; if (sub++ < 12) Log("observe[%u]: creature %08X has no '%s', using '%s'", s->id, actor, n.c_str(), a); return j->second; } }
		return 0;
	};
	for (int i = 0; i < 21; i++) {
		s->bone[i] = find(g_rig.part[i].ref); s->boneA[i] = find(g_rig.part[i].jointA); s->boneB[i] = find(g_rig.part[i].jointB);
		if (!s->bone[i] || !s->boneA[i] || !s->boneB[i]) { uint32_t vt = 0; Rd(actor, &vt, 4); static int nh = 0; if (nh++ < 8) Log("observe[%u]: bone '%s' not found on actor %08X (class %s): no humanoid skeleton, left to the game", s->id, g_rig.part[i].ref.c_str(), actor, vt == 0x10870AC ? "creature" : vt == 0x1086A6C ? "character" : "other"); delete s; return; }
	}
	{ const float ratio = BodyRatio(actor); s->ratio = ratio; static int said3 = 0;
	  if (ratio > 0) {
		if (said3++ < 40) Log("observe[%u]: actor %08X is %.2f times the player's leg length (%s)", s->id, actor, ratio, cvt == 0x10870AC ? "creature" : "character");
		if (cvt == 0x10870AC && ratio < g_x.smallScale) { Log("observe[%u]: creature %08X is too small for a human body (%.2f), left to the game", s->id, actor, ratio); g_refusedLarge[actor] = now; delete s; return; }
		if (!g_x.largeActors && ratio > g_x.largeScale) { Log("observe[%u]: actor %08X is large (%.2f), left to the game (LargeActors=0)", s->id, actor, ratio); g_refusedLarge[actor] = now; delete s; return; } } }
	if (isCreature && g_x.humanShape > 0) {                                  // bighorners, mole rats and robots have a "Bip01" skeleton too, and got a man's ragdoll up to v0.57
		uint32_t base = 0; uint8_t ct = 0xFF; if (Rd(actor + 0x20, &base, 4) && base) Rd(base + 0x12C, &ct, 1);      // TESCreature::type, 6 = robot
		float r[4], lo = 1e9f, hi = 0; BodySize(actor, r); for (float v : r) if (v > 0) { lo = std::min(lo, v); hi = std::max(hi, v); }
		if (ct == 6 || (hi > 0 && hi > lo * g_x.humanShape)) { static int sh = 0; if (sh++ < 20) Log("observe[%u]: creature %08X (type %d) is not shaped like a person (limbs %.2f %.2f %.2f %.2f of a man's), left to the game", s->id, actor, ct, r[0], r[1], r[2], r[3]); g_refusedLarge[actor] = now; delete s; return; }
	}
	if (isCreature && g_x.creatureSize) {                                    // up to v0.51 a super mutant, 1.41 times a man, was driven by a man's body: it was pulled out of shape at once and trembled
		float r[4]; const float k = BodySize(actor, r); if (k > 0.5f && k < 2.5f && std::fabs(k - 1.0f) > 0.03f) { s->size = k; s->rootW.S = (s->rootW.S != 0 ? s->rootW.S : 1.0f) * k; }
		static int said4 = 0; if (said4++ < 40) Log("observe[%u]: creature size: thigh %.2f, shin %.2f, upper arm %.2f, forearm %.2f of a man's: the simulation is sized %.2f", s->id, r[0], r[1], r[2], r[3], s->size);
	}
	if (g_skipDismembered) {                                                                // a cut-off limb is hidden by scaling its bone to nothing; only those actors are left to the game
		const int limbFlags = ActorDismemberFlags(actor); s->hiddenMask = HiddenMask(*s) | LimbPartMask(limbFlags);
		if (limbFlags > 0) { static int lf = 0; if (lf++ < 20) Log("observe[%u]: dismembered-limb flags %04X: cut-off rig parts %06X (bones scaled away: %06X)", s->id, limbFlags, LimbPartMask(limbFlags), HiddenMask(*s)); }
		s->headGone = (s->hiddenMask & HeadMask()) != 0; s->legGone = (s->hiddenMask & LegMask()) != 0;
		int hid = HiddenLimb(*s);
		if (hid >= 0 && !(g_dismemberedOk && g_driveBodies)) { Log("observe: actor %08X has a cut-off limb ('%s' scaled away), left to the game", actor, g_rig.part[hid].ref.c_str()); delete s; return; }
		if (hid >= 0 && s->verbose) Log("observe[%u]: cut-off limb ('%s'): the rest of the body still gets Delirium%s", s->id, g_rig.part[hid].ref.c_str(), s->headGone ? ", and falls at once (no head)" : "");
	}
	for (int i = 0; i < 21; i++) {
		if (!g_rig.part[i].write) continue;
		uint32_t n = s->bone[i]; if (s->rotPart.count(n)) continue; s->rotPart[n] = i; int pp = i;
		for (int j = 0; j < 21; j++) if (g_rig.part[j].ref == g_rig.part[i].ref && g_rig.part[j].jointA == g_rig.part[j].jointB) { pp = j; break; }
		s->posPart[n] = pp; s->order.push_back(n);
	}
	std::stable_sort(s->order.begin(), s->order.end(), [](uint32_t a, uint32_t b) { return Depth(a) < Depth(b); });
	if (isCreature && g_x.creatureBody && g_x.coupling && g_driveBodies && !lacks) CreatureFit(*s);      // ghouls lack spine bones and keep the old drive
	V3 p[21]; Q q[21];
	if (!CapturePose(*s, p, q)) { if (s->verbose) Log("observe[%u]: bone read failed", s->id); delete s; return; }
	{ std::map<uint32_t, bool> seen;                                          // remember what each cached bone looked like, to notice the game replacing or freeing it
	  auto add = [&](uint32_t n) { if (seen[n]) return; seen[n] = true; Session::NodeId id{ n, NodeParent(n), 0 }; Rd(n + 8, &id.name, 4); s->ids.push_back(id); };
	  for (int i = 0; i < 21; i++) { add(s->bone[i]); add(s->boneA[i]); add(s->boneB[i]); } }
	memcpy(s->p0, p, sizeof p); memcpy(s->q0, q, sizeof q);
	if (g_calibrate || g_worldCollision) EnsureWorld(*s);
	if (g_x.fall && PickWorld() && g_groundReady) {                                          // how far above the floor is it? (shot mid-air, thrown off a ledge)
		const float* r = s->rootW.T; const float from[3] = { r[0], r[1], r[2] + 20.0f }, to[3] = { r[0], r[1], r[2] - 6000.0f }; bool hit = false; float fr = 1, nrm[3] = {};
		if (PickCast(from, to, g_groundFilter, hit, fr, nrm) && hit) { const float drop = 20.0f + fr * 6020.0f - 20.0f; if (drop > g_x.fallMinHeight) s->floorDrop = drop * kUnit / s->size; }
	}
	if ((g_calibrate || (g_worldCollision && g_groundAuto)) && !g_calibDone && PickWorld()) { bool done = CalibrateRays(*s); if (done || ++g_calibTries >= 6) g_calibDone = true; }   // retried on later kills until it has run
	
	if (g_worldCollision && PickWorld() && g_groundReady && s->floorDrop <= 0.0f && !(g_x.realCollision && g_realTrusted)) { s->ground = new GroundGrid(); GroundInit(*s->ground, 0, 0, g_groundCell, g_groundHalf); }
	LARGE_INTEGER c; QueryPerformanceCounter(&c); s->t0 = c; s->last = c; s->phase = 1;
	s->beginMs = NowMs() - b0;
	g_active.push_back(s);
}

// Frame time in game seconds: wall clock until the game's own scaled frame time is readable (VATS, slow motion and "turbo" scale it).
static float GameDt(float wallDt) { float g = GameFrameSeconds(); return std::min(std::max(g > 0 ? g : wallDt, 0.0005f), 0.05f); }

// The game's own ragdoll bodies would keep simulating (and keep being what the crosshair, bullets and looting see). Switch them to
// keyframed so they follow the bones we write, as the game does itself when a corpse comes to rest.
static void KeyframeGameBodies(Session& s) {
	if (!g_keyframe) return;
	int n = 0, bad = 0;
	for (auto& kv : CollectBones(s.root)) {
		uint32_t node = kv.second, co = 0, vt = 0, target = 0;
		if (!Rd(node + 0x1C, &co, 4) || !co || !Rd(co, &vt, 4) || vt != 0x10C53DC || !Rd(co + 8, &target, 4) || target != node) continue;   // must be a bhkBlendCollisionObject pointing back at this node
		g_ours = 1; bool okm = GameSetMotionType(co, 4); g_ours = 0;
		if (okm) { n++; s.cos.push_back(co); } else bad++;
	}
	s.wakeSeen = g_ww;
	if (s.verbose) Log("observe[%u]: %d of the game's bodies switched to keyframed%s", s.id, n, bad ? " (some failed)" : "");
}

// ---- discovery only: how does the game store a rigid body's position and velocity? Samples three game bodies on consecutive warm-up frames, while the game's own
// ragdoll is still moving them, and logs which dwords change, next to the speed measured from the bones. Read-only.
static bool g_probe = false;
static void ProbeBodies(Session& s, const V3* p, LARGE_INTEGER c) {
	if (!g_probe || s.id > 2) return;
	static const char* names[3] = { "Bip01 Pelvis", "Bip01 Spine1", "Bip01 Head" };
	static uint32_t snap[3][128]; static uint32_t addr[3]; static int sid = 0;
	auto bones = CollectBones(s.root); LARGE_INTEGER f; QueryPerformanceFrequency(&f);
	const float wall = s.warm ? (float)((double)(c.QuadPart - s.t0.QuadPart) / (double)f.QuadPart) : 0;
	if (s.warm >= 1 && wall > 0) Log("probe[%u] frame %u: pelvis bone speed (%.2f %.2f %.2f) m/s over %.1f ms", s.id, s.warm, (p[0].x - s.p0[0].x) / wall, (p[0].y - s.p0[0].y) / wall, (p[0].z - s.p0[0].z) / wall, wall * 1000);
	for (int k = 0; k < 3; k++) {
		auto it = bones.find(names[k]); if (it == bones.end()) continue;
		uint32_t co = 0, body = 0, hkb = 0; if (!Rd(it->second + 0x1C, &co, 4) || !co || !Rd(co + 0x10, &body, 4) || !body || !Rd(body + 8, &hkb, 4) || !hkb) continue;
		uint32_t now[128]; if (!Rd(hkb, now, sizeof now)) continue;
		if (sid == s.id && addr[k] == hkb && s.warm >= 2) {
			int logged = 0;
			for (int i = 0; i < 128 && logged < 36; i++) if (now[i] != snap[k][i]) {
				float a, b; memcpy(&a, &snap[k][i], 4); memcpy(&b, &now[i], 4); bool fa = std::fabs(a) < 1e5f && std::fabs(b) < 1e5f && (std::fabs(a) > 1e-6f || std::fabs(b) > 1e-6f);
				if (fa) Log("probe[%u] %s hkp %08X +0x%03X: %.4f -> %.4f", s.id, names[k], hkb, i * 4, a, b); else Log("probe[%u] %s hkp %08X +0x%03X: %08X -> %08X", s.id, names[k], hkb, i * 4, snap[k][i], now[i]);
				logged++;
			}
		}
		memcpy(snap[k], now, sizeof now); addr[k] = hkb;
	}
	sid = s.id;
}

// ---- direct drive: Delirium's pose becomes velocities on the game's own (simulated) bodies. The game's solver then does collision, constraints, looting and grabbing itself.
static bool TargetWorld(const Session& s, const V3* P, const Q* Qp, uint32_t n, WorldXform& w) {
	auto ir = s.rotPart.find(n), ip = s.posPart.find(n); if (ir == s.rotPart.end() || ip == s.posPart.end()) return false;
	const int rp = ir->second, pp = ip->second;
	V3 joint = P[pp] + rot(Qp[pp], s.anchor[pp]);
	float Rb[9]; toMat(norm(mul(Qp[rp], g_rig.part[rp].offset)), Rb);
	w = WorldXform{}; mulMM(s.rootW.R, Rb, w.R);
	V3 t = mulMV(s.rootW.R, joint * (s.rootW.S / kUnit)); w.T[0] = s.rootW.T[0] + t.x; w.T[1] = s.rootW.T[1] + t.y; w.T[2] = s.rootW.T[2] + t.z; return true;
}
static bool SetupDriveBodies(Session& s) {
	s.dbodies.clear();
	for (auto& kv : s.rotPart) {
		if (s.hiddenMask & (1u << kv.second)) continue;                                           // a cut-off part: its body is the game's (the severed head falls on its own)
		uint32_t node = kv.first, co = 0, vt = 0, target = 0, body = 0;
		if (!Rd(node + 0x1C, &co, 4) || !co || !Rd(co, &vt, 4) || vt != 0x10C53DC || !Rd(co + 8, &target, 4) || target != node || !Rd(co + 0x10, &body, 4) || !GameBodyOk(body)) continue;
		uint32_t hkp = 0; Rd(body + 8, &hkp, 4); s.dbodies.push_back({ node, body, hkp + 0xE0 });
	}
	if (s.dbodies.empty()) {                                                                     // say why, once
		for (auto& kv : s.rotPart) { uint32_t co = 0, vt = 0, tg = 0, body = 0; if (!Rd(kv.first + 0x1C, &co, 4) || !co) { Log("observe[%u]: first body: node %08X has no collision object", s.id, kv.first); break; }
			Rd(co, &vt, 4); Rd(co + 8, &tg, 4); Rd(co + 0x10, &body, 4); char d[200]; GameBodyDescribe(body, d, sizeof d); Log("observe[%u]: first body refused: co %08X vt %08X target %08X (node %08X); %s", s.id, co, vt, tg, kv.first, d); break; }
	}
	{ uint32_t pl = 0; if ((Rd(0x011DEA3C, &pl, 4) && pl == s.actor) || s.needDynamic) {          // the player (and any actor started from its life state) is only taken over when the game really made its skeleton a ragdoll
		unsigned dyn = 0; for (auto& d : s.dbodies) { uint8_t mt = 0; if (Rd(d.motion + 8, &mt, 1) && (mt == 1 || mt == 2 || mt == 3 || mt == 6)) dyn++; }
		Log("observe[%u]: %u bodies found, %u of them dynamic (not keyframed)", s.id, (unsigned)s.dbodies.size(), dyn);
		if (dyn < 10) { s.dbodies.clear(); return false; } } }
	if (s.verbose) Log("observe[%u]: driving %u of the game's bodies by velocity", s.id, (unsigned)s.dbodies.size());
	return s.dbodies.size() >= 10;
}
// A creature's bones do not match the human simulation, so its bodies never reach their targets (about 20 units short in the v0.50 log). Pulling at them all the same made the corpses jitter until the session ran out.
// So once it is down that gap is learnt and left alone, a body keeps part of its own speed instead of being overruled every frame, and it is let go of when nothing more is to come (tools/creature_test.py).
static void DriveBodies(Session& s, const float* tr, float dt) {
	const bool standing = s.balancing && !s.relaxed;
	if (standing || s.tlNext < s.tl.size() || s.knock || s.drown) s.letGo = 1; else if (s.letGo < 1 || (s.simTime > 1.0f && g_api->nm_agent_has_fallen(s.agent) != 0)) s.letGo = std::max(0.0f, s.letGo - dt / 0.5f);
	const float keep = 1.0f - (1.0f - std::exp(-dt * 25.0f)) * s.letGo, learn = standing || s.kind >= 3 ? 0.0f : std::min(1.0f, dt / (s.tlNext < s.tl.size() ? 1.5f : 0.4f));   // slower while a reaction still plays, or it would learn the curl away
	V3 P[21]; Q Qp[21];
	for (int i = 0; i < 21; i++) { P[i] = { tr[i * 7], tr[i * 7 + 1], tr[i * 7 + 2] }; Qp[i] = norm({ tr[i * 7 + 3], tr[i * 7 + 4], tr[i * 7 + 5], tr[i * 7 + 6] }); }
	const float tau = g_x.driveTau, maxLin = g_driveMax * (s.kind >= 3 ? 2.0f : 1.0f) / kUnit / 7.0f, maxAng = g_x.driveMaxAngular;
	// Blocked bodies (a fence, a wall) must not be pushed ever harder: that tunnels them through. The further behind the bodies are on average, the softer the push.
	const float soft = s.driveErr > g_x.driveSoftAbove ? std::max(0.2f, g_x.driveSoftAbove / s.driveErr) : 1.0f;    // Havok units per second = game units per second / 7
	// A long fall: the pull alone trails a fast body by speed x Tau and stops at DriveMaxSpeed, which looked like a wall to the resync and slowed the fall. The part of the falling speed above 4 m/s is
	// given to the bodies directly, but only while they keep up (so they are never rammed into a floor the simulation does not know).
	V3 fall{ 0, 0, 0 };
	if (g_x.fallFeed > 0 && s.driveErr < g_x.driveSoftAbove) { float com[3], cv[3] = { 0, 0, 0 }; if (g_api->nm_agent_get_com(s.agent, com, cv) >= 0 && cv[2] < -4.0f) fall = mulMV(s.rootW.R, V3{ 0, 0, (cv[2] + 4.0f) * g_x.fallFeed * s.rootW.S / kUnit / 7.0f }); }
	float errSum = 0, errMax = 0; unsigned n = 0;
	for (auto& d : s.dbodies) {
		WorldXform tw, now; if (!TargetWorld(s, P, Qp, d.node, tw) || !NodeWorld(d.node, now)) continue;
		if (now.S < g_x.hiddenScale * (s.rootW.S != 0 ? s.rootW.S : 1.0f) / s.size) continue;                 // a cut-off limb is the game's business
		V3 e{ tw.T[0] - now.T[0], tw.T[1] - now.T[1], tw.T[2] - now.T[2] }; d.gap = d.gap + (e - d.gap) * learn; e = e - d.gap; errSum += len(e); n++; if (len(e) > errMax) { errMax = len(e); auto wp = s.rotPart.find(d.node); s.driveWorstPart = wp == s.rotPart.end() ? -1 : wp->second; }
		if (len(e) > g_x.driveMaxCatchUp) e = e * (g_x.driveMaxCatchUp / len(e));                                  // never ask for more than about 0.7 m of catching up at once
		V3 lin = e * (g_driveGain * soft / tau / 7.0f); float ll = len(lin); if (ll > maxLin) lin = lin * (maxLin / ll); lin = lin + fall;
		float Re[9]; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) Re[r * 3 + c] = tw.R[r * 3] * now.R[c * 3] + tw.R[r * 3 + 1] * now.R[c * 3 + 1] + tw.R[r * 3 + 2] * now.R[c * 3 + 2];   // target * current^T
		normaliseCols(Re); Q q = norm(fromMat(Re)); if (q.w < 0) { q = { -q.x, -q.y, -q.z, -q.w }; }
		float sh = std::sqrt(std::max(0.0f, 1.0f - q.w * q.w)); float ang = 2.0f * std::atan2(sh, q.w);
		V3 axis = sh > 1e-4f ? V3{ q.x / sh, q.y / sh, q.z / sh } : V3{ 0, 0, 0 }; V3 w = axis * (ang * g_driveAngGain * soft / tau);   // turning is driven more gently than moving: the game's joints do not allow Delirium's every twist
		float wl = len(w); if (wl > maxAng) w = w * (maxAng / wl);
		{ float c[3], l[3], a[3]; if (GameGetBodyMotion(d.body, c, l, a)) { lin = lin * (1.0f - keep) + V3{ l[0], l[1], l[2] } * keep; w = w * (1.0f - keep) + V3{ a[0], a[1], a[2] } * keep; } }
		const float lv[3] = { lin.x, lin.y, lin.z }, av[3] = { w.x, w.y, w.z }; if (s.letGo > 0) GameSetBodyVelocity(d.body, lv, av);
	}
	s.nWritten = n; if (n) { float m = errSum / n; if (s.firstErr < 0) s.firstErr = m; s.driveErr = m; s.driveMaxErr = errMax; }
}

// [Drive] Coupling=1. One body: the game's ragdoll keeps its own speed, contacts and bounce; Delirium's muscles are added to it as a push of limited strength, and Delirium is pulled back to it a little on
// every step (src/couple.cpp, tested by tools/couple_test.py). stepped: seconds the engine has just simulated, 0 on a frame it skipped.
static void CoupleInit(Session& s) {                             // where the joints are in each part's own frame: read from the new agent, before it is given the actor's pose
	float tr[21 * 7]; if (g_api->nm_agent_get_part_transforms(s.agent, tr, 21) < 0) return;
	for (int i = 0; i < 21; i++) {
		int32_t par = -1, jp = -1; float m, rad, half, piv[3] = { 0, 0, 0 }, fr[4], lim[3], arm = 0; g_api->nm_build_part_info(s.body(), i, &m, &rad, &half, &par); g_api->nm_agent_get_joint(s.agent, i, &jp, piv, fr, lim, &arm);
		auto local = [&](int k) { const float* t = tr + k * 7; return rot(conj(norm(Q{ t[3], t[4], t[5], t[6] })), V3{ piv[0] - t[0], piv[1] - t[1], piv[2] - t[2] }); };
		s.couple.parent[i] = par >= 0 && par < 21 ? par : -1; s.couple.toJoint[i] = local(i); s.couple.toParentJoint[i] = par >= 0 && par < 21 ? local(par) : V3{ 0, 0, 0 };
	}
	uint32_t hk = BodyWorld(s); if (!hk) hk = WorldHk(); float g[3]; static int said = 0;             // hkpWorld +0x10: gravity
	if (hk && Rd(hk + 0x10, g, 12)) {
		const float gl = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]) * 7.0f * kUnit; if (said++ < 1) Log("couple: the game's gravity is (%.2f %.2f %.2f), %.2f m/s2", g[0], g[1], g[2], gl);
		if (gl > 1.0f && gl < 40.0f) { s.gravity = mulMTV(s.rootW.R, V3{ g[0], g[1], g[2] }) * (7.0f * kUnit / (s.rootW.S != 0 ? s.rootW.S : 1.0f)); s.coupled = true; return; }
	}
	s.gravity = mulMTV(s.rootW.R, V3{ 0, 0, -9.81f }); s.coupled = true;
}
static void LogBodies(const Session& s) {                        // what the game's ragdoll is made of, next to Delirium's
	static int said = 0; if (said++ >= 1) return;
	for (auto& d : s.dbodies) {
		auto it = s.rotPart.find(d.node); if (it == s.rotPart.end()) continue; const int i = it->second; uint32_t sh = 0, vt = 0; float rad = 0, a[3] = { 0, 0, 0 }, b[3] = { 0, 0, 0 }, im = 0, m = 0, er = 0, eh = 0; int32_t par;
		Rd(d.motion - 0xE0 + 0x10, &sh, 4); if (sh) { Rd(sh, &vt, 4); Rd(sh + 0x10, &rad, 4); Rd(sh + 0x20, a, 12); Rd(sh + 0x30, b, 12); } Rd(d.motion + 0xCC, &im, 4); g_api->nm_build_part_info(s.body(), i, &m, &er, &eh, &par);
		Log("body: %-18s shape %08X radius %.3f m, (%.2f %.2f %.2f) (%.2f %.2f %.2f), mass %.1f | Delirium's: radius %.3f m, half length %.3f m, mass %.1f", g_rig.part[i].ref.c_str(), vt, rad * 0.1f, a[0], a[1], a[2], b[0], b[1], b[2], im > 0 ? 1.0f / im : 0.0f, er, eh, m);
	}
}
// Puts Delirium's body somewhere else. The engine keeps the contacts it had and pulls the body straight back to them, whole metres in one step, so they are dropped first: far away, with nothing around.
static void Relocate(Session& s, float* st) {
	static NmWorld* nowhere = nullptr; if (!nowhere) nowhere = g_api->nm_world_create();
	if (nowhere) {
		float far_[21 * 13]; memcpy(far_, st, sizeof far_); for (int i = 0; i < 21; i++) { far_[i * 13 + 2] += 500.0f; for (int k = 7; k < 13; k++) far_[i * 13 + k] = 0; }
		g_api->nm_agent_set_part_states(s.agent, far_, 21); g_api->nm_agent_step(s.agent, nowhere, 1.0f / 240.0f);
		g_api->nm_agent_set_part_states(s.agent, st, 21); g_api->nm_agent_step(s.agent, nowhere, 1.0f / 240.0f);
	}
	g_api->nm_agent_set_part_states(s.agent, st, 21);
}
static float ClutchNow(const Session& s) { return s.gutPain && s.rt > 0.15f && (s.painTo < 0 || s.rt < s.painTo) ? 1.0f : 0.0f; }
static float SideNow(const Session& s) { return s.gutPain && s.painFrom >= 0 && s.rt > s.painFrom && s.rt < s.painTo ? 1.0f : 0.0f; }
// [Drive] MakeWay=1. The living characters near an active ragdoll, as upright cylinders the body has to get out of (MakeWay, couple.cpp). Only read, never touched: nothing a ragdoll does reaches them.
// The game's list is gone through five times a second and only while a ragdoll runs; the few within reach are looked at every frame.
struct Passer { uint32_t a = 0; float radius = 0, height = 0; V3 at{ 0, 0, 0 }, v{ 0, 0, 0 }; bool seen = false, there = false; };   // game units, seconds
static std::vector<Passer> g_passers; static float g_passScan = 0;
static int ProcessActors(uint32_t* out, int cap);
static float GameDt(float wall);
static bool Upright(uint32_t a) {                                // alive and on its feet: not dead, unconscious, knocked down or one of our own
	uint32_t vt = 0, ls = 1, pr = 0, fl = 0; uint8_t ks = 0; if (!Rd(a, &vt, 4) || (vt != 0x1086A6C && vt != 0x10870AC && vt != 0x108AA3C) || !Rd(a + 0x108, &ls, 4) || ls != 0 || !Rd(a + 8, &fl, 4) || (fl & 0x820)) return false;
	if (Rd(a + 0x68, &pr, 4) && pr >= 0x10000 && Rd(pr + 0x13C, &ks, 1) && (ks == 1 || ks == 3)) return false;
	for (Session* s : g_active) if (s->actor == a) return false;
	return true;
}
static bool PasserSize(uint32_t a, Passer& p) {
	uint32_t base = 0, bvt = 0; uint8_t type = 0; float scale = 1; int16_t b[6] = {}; if (!Rd(a + 0x20, &base, 4) || !base || !Rd(base, &bvt, 4) || !Rd(base + 4, &type, 1)) return false;
	if (!Rd(a + 0x3C, &scale, 4) || !(scale > 0.05f && scale < 10.0f)) scale = 1;
	p.radius = 20.0f; p.height = 125.0f;                             // a man: 28 cm, 1.8 m
	if (type == 0x2B && Rd(base + 0x24, b, 12)) { const float w = (float)std::min(b[3] - b[0], b[4] - b[1]) * 0.5f, h = (float)(b[5] - b[2]); if (w >= 6 && w < 150 && h >= 10 && h < 500) { p.radius = std::min(55.0f, w * 0.7f); p.height = h; } }   // a creature: its own bounds, if it has any
	p.radius *= scale; p.height *= scale; return p.height > 25.0f;   // rats and roaches do not move a man
}
static void PassersTick(float dt) {
	bool any = false; for (Session* s : g_active) if (s->phase == 2 && s->mode == 1) any = true;
	if (!any || !g_x.makeWay) { g_passers.clear(); g_passScan = 0; return; }
	if ((g_passScan -= dt) <= 0) {
		g_passScan = 0.2f; uint32_t list[257]; int n = ProcessActors(list, 256); uint32_t pl = 0; if (Rd(0x011DEA3C, &pl, 4) && pl) list[n++] = pl;
		for (Passer& p : g_passers) p.there = false;
		for (int i = 0; i < n; i++) {
			float at[3]; if (!Rd(list[i] + 0x30, at, 12)) continue; bool near_ = false;
			for (Session* s : g_active) if (s->phase == 2 && s->mode == 1 && s->actor != list[i]) { const V3 c = mulMV(s->rootW.R, V3{ s->tr[0], s->tr[1], s->tr[2] }) * ((s->rootW.S != 0 ? s->rootW.S : 1.0f) / kUnit); if (std::fabs(at[0] - s->rootW.T[0] - c.x) < 400 && std::fabs(at[1] - s->rootW.T[1] - c.y) < 400 && std::fabs(at[2] - s->rootW.T[2] - c.z) < 350) { near_ = true; break; } }
			if (!near_ || !Upright(list[i])) continue;
			bool had = false; for (Passer& p : g_passers) if (p.a == list[i]) { p.there = had = true; break; }
			Passer p; p.a = list[i]; p.there = true; if (!had && g_passers.size() < 24 && PasserSize(p.a, p)) g_passers.push_back(p);
		}
		g_passers.erase(std::remove_if(g_passers.begin(), g_passers.end(), [](const Passer& p) { return !p.there; }), g_passers.end());
	}
	for (Passer& p : g_passers) {
		float at[3]; if (!Rd(p.a + 0x30, at, 12) || !(std::isfinite(at[0]) && std::isfinite(at[1]) && std::isfinite(at[2]))) { p.there = p.seen = false; continue; }
		const V3 now{ at[0], at[1], at[2] }; if (p.seen && dt > 1e-4f) { const V3 v = (now - p.at) * (1.0f / dt); p.v = len(v) * kUnit < 12.0f ? p.v + (v - p.v) * std::min(1.0f, dt * 20.0f) : V3{ 0, 0, 0 }; }   // faster than that is a teleport
		p.at = now; p.seen = true;
	}
}
static int PassersFor(const Session& s, Walker* w, int cap) {      // those within reach of this body, in its own frame
	int n = 0; const float S = s.rootW.S != 0 ? s.rootW.S : 1.0f, k = kUnit / S;
	for (const Passer& p : g_passers) if (p.there && p.seen && p.a != s.actor && n < cap) {
		bool ours = false; for (Session* o : g_active) if (o->actor == p.a) ours = true; if (ours) continue;     // it has just gone down itself
		const V3 f = mulMTV(s.rootW.R, V3{ p.at.x - s.rootW.T[0], p.at.y - s.rootW.T[1], p.at.z - s.rootW.T[2] }) * k; const float dx = f.x - s.tr[0], dy = f.y - s.tr[1]; if (dx * dx + dy * dy > 9.0f || std::fabs(f.z - s.tr[2]) > 4.5f) continue;
		w[n++] = { f, mulMTV(s.rootW.R, p.v) * k, p.height * k, p.radius * k };
	}
	return n;
}
static void PainOldDrive(Session& s, float stepped) {            // the same for a body on the old drive (creatures): the simulation does it, the game's bodies follow
	const float cl = ClutchNow(s), sd = SideNow(s); Walker wk[8]; const int nw = stepped > 0 && s.frame > 1 ? PassersFor(s, wk, 8) : 0; if (stepped <= 0 || (cl <= 0 && sd <= 0 && !nw)) return;
	CouplePart sim[21]; for (int i = 0; i < 21; i++) { const float* t = s.tr + i * 7; float v[3] = { 0, 0, 0 }, w[3] = { 0, 0, 0 }; g_api->nm_agent_get_part_velocity(s.agent, i, v, w); sim[i] = { { t[0], t[1], t[2] }, { v[0], v[1], v[2] }, { w[0], w[1], w[2] }, norm(Q{ t[3], t[4], t[5], t[6] }) }; }
	PainAlone(sim, stepped, cl, sd); const int pushed = nw ? MakeWay(s.couple, wk, nw, nullptr, sim, nullptr, stepped, true) : 0; if (cl <= 0 && sd <= 0 && !pushed) return; float st[21 * 13]; bool ok = true;
	for (int i = 0; i < 21; i++) { const CouplePart& a = sim[i]; const float v[13] = { a.p.x, a.p.y, a.p.z, a.q.x, a.q.y, a.q.z, a.q.w, a.v.x, a.v.y, a.v.z, a.w.x, a.w.y, a.w.z }; memcpy(st + i * 13, v, sizeof v); for (float f : v) ok = ok && std::isfinite(f); }
	if (ok) g_api->nm_agent_set_part_states(s.agent, st, 21);
}
static void CoupleBodies(Session& s, float dt, float stepped) {
	V3 p[21]; Q q[21]; if (!CapturePose(s, p, q)) return;
	const float S = s.rootW.S != 0 ? s.rootW.S : 1.0f, toM = 7.0f * kUnit / S;                          // Havok units -> metres in the root frame
	const V3 T{ s.rootW.T[0] / 7.0f, s.rootW.T[1] / 7.0f, s.rootW.T[2] / 7.0f };
	CouplePart sim[21], real[21]; bool has[21] = {}; uint32_t body[21] = {}; V3 arm[21];
	for (int i = 0; i < 21; i++) {
		const float* t = s.tr + i * 7; float v[3] = { 0, 0, 0 }, w[3] = { 0, 0, 0 }; g_api->nm_agent_get_part_velocity(s.agent, i, v, w);
		sim[i] = { { t[0], t[1], t[2] }, { v[0], v[1], v[2] }, { w[0], w[1], w[2] }, norm(Q{ t[3], t[4], t[5], t[6] }) }; real[i] = { p[i], { 0, 0, 0 }, { 0, 0, 0 }, q[i] };
	}
	for (auto& d : s.dbodies) {
		auto it = s.rotPart.find(d.node); if (it == s.rotPart.end()) continue; const int i = it->second; float c[3], l[3], a[3];
		if ((s.hiddenMask & (1u << i)) || !GameGetBodyMotion(d.body, c, l, a)) continue;
		has[i] = true; body[i] = d.body; real[i].w = mulMTV(s.rootW.R, V3{ a[0], a[1], a[2] });
		arm[i] = mulMTV(s.rootW.R, V3{ c[0], c[1], c[2] } - T) * toM - p[i];                              // from the part's centre to the body's centre of mass, which is what its speed belongs to
		real[i].v = mulMTV(s.rootW.R, V3{ l[0], l[1], l[2] }) * toM - cross(real[i].w, arm[i]);
	}
	const bool fighting = (s.balancing && !s.relaxed) || s.tlNext < s.tl.size(); const float pk = fighting ? (DramaPush(g_x.drama)) : 1.0f, soft = s.fit ? 0.77f : 1.0f;   // soft: a big body shakes less when it is pushed a little less (tools/creature_test.py)
	CoupleCfg c; c.push = g_x.couplePush * pk * soft; c.pushAngular = g_x.couplePushAngular * pk * soft; c.back = g_x.coupleBack; c.give = g_x.coupleGive; c.calm = g_x.coupleCalm; c.lost = fighting ? 0.5f : 0.35f;
	if (s.balancing && !s.relaxed) {                                                             // helped to stay up while it staggers; let go of over the last 0.5 s, and when it is meant to sink to its knees
		if (!s.kneel) c.hold = g_x.holdUp * (s.fit ? 0.3f : 1.0f) * std::max(0.0f, std::min(1.0f, (s.balanceFor - s.balanceT) / 0.5f));
	}
	c.clutch = ClutchNow(s); c.side = SideNow(s);
	const bool first = s.frame <= 1; float worst = 0; int wp = -1; unsigned n = 0;
	const int moved0 = s.couple.moved; s.realFast = 0; for (int i = 0; i < 21; i++) if (has[i]) s.realFast = std::max(s.realFast, len(real[i].v));
	const float err = Couple(c, s.couple, sim, real, has, dt, stepped, !fighting, first, s.gravity, &worst, &wp);
	if (!first) { Walker wk[8]; const int nw = PassersFor(s, wk, 8); MakeWay(s.couple, wk, nw, sim, real, has, dt, stepped > 0); }     // the living go first
	if (g_x.wakeBodies && !first && (err * S / kUnit > 6.0f || fighting)) {                       // asleep while the simulation still moves: woken, or it lies still and the two bodies drift apart
		bool woke = false; for (int i = 0; i < 21; i++) if (has[i] && len(real[i].v) + len(real[i].w) * 0.2f > 0.15f && GameBodyAsleep(body[i])) woke = GameWakeBody(body[i]) || woke;
		if (woke) s.wakes++;
	}
	for (int i = 0; i < 21; i++) if (has[i]) {
		const V3 l = mulMV(s.rootW.R, real[i].v + cross(real[i].w, arm[i])) * (1.0f / toM), w = mulMV(s.rootW.R, real[i].w); const float lv[3] = { l.x, l.y, l.z }, av[3] = { w.x, w.y, w.z }; if (GameSetBodyVelocity(body[i], lv, av)) n++;
	}
	if (stepped > 0 && !first) {
		float st[21 * 13]; bool ok = true;
		for (int i = 0; i < 21; i++) { const CouplePart& a = sim[i]; float* o = st + i * 13; const float v[13] = { a.p.x, a.p.y, a.p.z, a.q.x, a.q.y, a.q.z, a.q.w, a.v.x, a.v.y, a.v.z, a.w.x, a.w.y, a.w.z }; memcpy(o, v, sizeof v); for (float f : v) ok = ok && std::isfinite(f); }
		if (ok && s.couple.moved != moved0) { Relocate(s, st); for (int i = 0; i < 21; i++) { s.prev[i * 3] = sim[i].p.x; s.prev[i * 3 + 1] = sim[i].p.y; s.prev[i * 3 + 2] = sim[i].p.z; } s.resyncs++; static int said = 0; if (said++ < 30) Log("observe[%u]: the two bodies are %.0f units apart (worst part %d, %.0f units) after %.1f s, the simulation goes on from the game's: pelvis z %.2f, the simulation's was %.2f", s.id, err * S / kUnit, wp, worst * S / kUnit, s.simTime, p[0].z, s.tr[2]); }
		else if (ok) g_api->nm_agent_set_part_states(s.agent, st, 21);
	}
	s.nWritten = n; s.driveErr = err * S / kUnit; s.driveMaxErr = worst * S / kUnit; s.driveWorstPart = wp; if (s.firstErr < 0) s.firstErr = s.driveErr;
}

// When the drive ends, the bodies still carry the last velocity we gave them. Left alone they shoot off once ("the corpse jumps"), so stop them first.
static void StopDrive(Session& s) {
	if (s.coupled || s.letGo <= 0) return;                        // coupled bodies carry their own speed, nothing to stop
	const float z[3] = { 0, 0, 0 };
	for (auto& d : s.dbodies) GameSetBodyVelocity(d.body, z, z);
}

static float RegionMul(int part) {                                  // how long a hit here lets the body keep fighting, relative to a torso hit (rig parts: 0 pelvis, 1-6 legs, 7-10 spine, 11-12 neck/head, 13-20 arms)
	if (part == 11 || part == 12) return g_mulHead;
	if (part >= 1 && part <= 6) return g_mulLeg;
	if (part >= 13) return g_mulArm;
	if (part == 0) return g_mulPelvis;
	return g_mulTorso;
}
static const char* PartName(int part) {
	static const char* n[21] = { "pelvis", "left thigh", "left shin", "left foot", "right thigh", "right shin", "right foot", "lower spine", "spine", "upper spine", "chest", "neck", "head", "left clavicle", "left upper arm", "left forearm", "left hand", "right clavicle", "right upper arm", "right forearm", "right hand" };
	return part >= 0 && part < 21 ? n[part] : "?";
}
// ---- scripted reactions on top of the engine's shot behaviour: flailing, curling, bracing (all parameters from the ini)
enum { A_WINDMILL_ON = 1, A_WRITHE_FULL, A_WRITHE_UPPER, A_PEDAL_ON, A_CURL_ON, A_ROLLUP_ON, A_EXPLOSION, A_HIGHFALL_ON, A_CATCHFALL_ON, A_STOP_ALL, A_AGONY_NEXT, A_SCRIPT, A_HOLDGUT, A_FETAL, A_LEAN, A_TRIP_ROLL, A_KNEES, A_CRAWL, A_CRAMP };
static float Rnd01() { static unsigned seed = GetTickCount() * 2654435761u; seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; }
struct MsgB {                                                                                  // one engine message: begin, parameters, send
	Session& s; MsgB(Session& s_, const char* n) : s(s_) { g_api->nm_msg_begin(s.agent, n); }
	MsgB& f(const char* k, float v) { g_api->nm_msg_set_float(s.agent, k, v); return *this; }
	MsgB& i(const char* k, int v) { g_api->nm_msg_set_int(s.agent, k, v); return *this; }
	MsgB& b(const char* k, bool v) { g_api->nm_msg_set_bool(s.agent, k, v ? 1 : 0); return *this; }
	MsgB& t(const char* k, const char* v) { g_api->nm_msg_set_string(s.agent, k, v); return *this; }
	void send() { g_api->nm_msg_send(s.agent, s.world); }
};

// ------------------------------------------------------------------------------------------------------------------------------ reaction scripts
// DeliriumFNV_reactions.txt can replace a built-in reaction (Explosion, Fall, Burn, Shock, Gut, Agony) by a list of timed engine messages.
struct TimeVars { float fall = 0, balance = 0, explosion = 0, burn = 0, shock = 0, gut = 0; };
static int MacroId(const std::string& n) {
	static const struct { const char* n; int id; } k[] = { { "@windmill", A_WINDMILL_ON }, { "@writhe", A_WRITHE_FULL }, { "@writheupper", A_WRITHE_UPPER }, { "@pedal", A_PEDAL_ON }, { "@curl", A_CURL_ON }, { "@rollup", A_ROLLUP_ON },
		{ "@explosion", A_EXPLOSION }, { "@highfall", A_HIGHFALL_ON }, { "@catchfall", A_CATCHFALL_ON }, { "@stop", A_STOP_ALL }, { "@next", A_AGONY_NEXT }, { "@fetal", A_FETAL }, { "@holdgut", A_HOLDGUT } };
	for (const auto& e : k) if (n == e.n) return e.id;
	return 0;
}
static float EvalTime(const std::string& e, const TimeVars& v) {                              // 1.5, $fall, $balance+0.3
	float total = 0, sign = 1; size_t i = 0;
	while (i < e.size()) {
		const char c = e[i];
		if (c == '+') { sign = 1; i++; } else if (c == '-') { sign = -1; i++; } else if (isspace((unsigned char)c)) i++;
		else if (c == '$') {
			size_t j = i + 1; while (j < e.size() && isalpha((unsigned char)e[j])) j++;
			std::string n = e.substr(i + 1, j - i - 1); for (auto& ch : n) ch = (char)tolower((unsigned char)ch);
			const float val = n == "fall" ? v.fall : n == "balance" ? v.balance : n == "explosion" ? v.explosion : n == "burn" ? v.burn : n == "shock" ? v.shock : n == "gut" ? v.gut : 0.0f;
			total += sign * val; sign = 1; i = j;
		} else { char* end = nullptr; const float val = (float)strtod(e.c_str() + i, &end); if (end == e.c_str() + i) break; total += sign * val; sign = 1; i = (size_t)(end - e.c_str()); }
	}
	return total;
}
static void SendScriptMsg(Session& s, const ScriptMsg& m) {
	if (m.macro || !s.agent) return;
	g_api->nm_msg_begin(s.agent, m.name.c_str());
	for (const auto& p : m.p) {
		const float val = p.rnd ? p.f + (p.f2 - p.f) * Rnd01() : p.f;
		switch (p.kind) {
		case 'f': g_api->nm_msg_set_float(s.agent, p.name.c_str(), val); break;
		case 'i': g_api->nm_msg_set_int(s.agent, p.name.c_str(), (int)std::lround(val)); break;
		case 'b': g_api->nm_msg_set_bool(s.agent, p.name.c_str(), p.b); break;
		case 'v': g_api->nm_msg_set_vec3(s.agent, p.name.c_str(), p.v); break;
		default: g_api->nm_msg_set_string(s.agent, p.name.c_str(), p.s.c_str()); break;
		}
	}
	if (g_api->nm_msg_send(s.agent, s.world) < 0) { static int bad = 0; if (bad++ < 12) { char e[256] = ""; g_api->nm_last_error(e, sizeof e); Log("script: message '%s' was refused by the engine: %s", m.name.c_str(), e); } }
}
// Puts the messages of a [base] block (or one of base2, base3 ... picked at random) on the timeline starting at t0. False when no such block exists.
static bool ApplyScript(Session& s, const char* base, float t0, const TimeVars& v, float* endT = nullptr, bool* hasNext = nullptr) {
	const auto blocks = ScriptBlocks(base); if (blocks.empty()) return false;
	const ScriptBlock* b = blocks[std::min(blocks.size() - 1, (size_t)(Rnd01() * (float)blocks.size()))];
	const size_t first = s.tl.size(); float last = t0; bool nxt = false;
	for (const auto& m : b->msgs) {
		const float t = t0 + EvalTime(m.tx, v); last = std::max(last, t);
		if (m.macro) { const int id = MacroId(m.name); if (!id) { static int bad = 0; if (bad++ < 6) Log("script: unknown macro %s in [%s]", m.name.c_str(), b->name.c_str()); continue; } if (id == A_AGONY_NEXT) nxt = true; s.tl.push_back({ t, id, 0.0f }); }
		else { s.smsgs.push_back(m); s.tl.push_back({ t, A_SCRIPT, (float)(s.smsgs.size() - 1) }); }
	}
	std::stable_sort(s.tl.begin() + (long)first, s.tl.end(), [](const Session::TA& a, const Session::TA& c) { return a.t < c.t; });
	if (endT) *endT = last; if (hasNext) *hasNext = nxt;
	return true;
}
static void StartBurning(Session& s, float t0, float rr) {         // the arms windmill while it staggers, then it writhes on the ground
	const float up = g_x.burnBalanceSeconds * (0.7f + 0.6f * rr), t = t0 + up + 0.05f; s.kind = 1; s.balanceFor = s.balanceT + up;
	TimeVars tv; tv.balance = up; tv.burn = g_x.burnFlailSeconds;
	if (!ApplyScript(s, "Burn", t0, tv)) { s.tl.push_back({ t0, A_WINDMILL_ON, 0 }); s.tl.push_back({ t, A_WRITHE_FULL, 0 }); s.tl.push_back({ t, A_PEDAL_ON, 0 }); s.tl.push_back({ t + g_x.burnFlailSeconds, A_STOP_ALL, 0 }); }
	Log("observe[%u]: reaction: burning%s", s.id, t0 > 0 ? " (caught fire just after the killing hit)" : "");
}
// A knocked-down actor keeps fumbling on the floor until the game gets it up: cycles of writhing, pedalling and curling with short limp pauses.
static void ScheduleAgony(Session& s) {
	if (s.unconscious && s.rt > g_x.unconsciousAgonySeconds) return;                       // an unconscious actor stops writhing after a while and lies limp
	{ const char* base = "Agony"; if (g_x.woundAgony && s.woundPart >= 0) { const char* wb = (s.woundPart >= 1 && s.woundPart <= 6) ? "AgonyLeg" : "AgonyGut"; if (!ScriptBlocks(wb).empty()) base = wb; }
	  float endT = 0; bool nxt = false; TimeVars tv;
	  if (ApplyScript(s, base, s.rt, tv, &endT, &nxt)) { if (!nxt) s.tl.push_back({ endT + g_x.knockAgonyPause * (0.6f + 0.8f * Rnd01()), A_AGONY_NEXT, 0.0f }); return; } }
	if (g_x.fetalAgony) {                                                                      // curled up around the belly, legs kicking, hands on the wound
		const float t0 = s.rt, ln = std::max(1.5f, g_x.knockAgonySeconds * (0.7f + 0.6f * Rnd01()));
		s.tl.push_back({ t0, A_STOP_ALL, 0 }); s.tl.push_back({ t0 + 0.05f, A_FETAL, 0 }); s.tl.push_back({ t0 + 0.05f, A_PEDAL_ON, 0 });
		if (g_x.holdGut) s.tl.push_back({ t0 + 0.15f, A_HOLDGUT, ln });
		s.tl.push_back({ t0 + ln, A_STOP_ALL, 0 }); s.tl.push_back({ t0 + ln + g_x.knockAgonyPause * (0.6f + 0.8f * Rnd01()), A_AGONY_NEXT, 0 });
		return;
	}
	const float t = s.rt, len = std::max(1.5f, g_x.knockAgonySeconds * (0.7f + 0.6f * Rnd01()));
	float r = Rnd01();
	if (g_x.woundAgony && s.woundPart >= 0) { const int w = s.woundPart; const bool leg = w >= 1 && w <= 6; r = leg ? r * 0.7f : 0.3f + r * 0.7f; }   // a leg shot writhes and pedals; a gut, arm or head shot curls up around the wound
	s.tl.push_back({ t, A_STOP_ALL, 0 });
	if (r < 0.4f) { s.tl.push_back({ t + 0.05f, A_WRITHE_FULL, 0 }); s.tl.push_back({ t + 0.05f, A_PEDAL_ON, 0 }); }
	else if (r < 0.7f) { s.tl.push_back({ t + 0.05f, A_ROLLUP_ON, 0 }); s.tl.push_back({ t + 0.05f, A_PEDAL_ON, 0 }); }
	else { s.tl.push_back({ t + 0.05f, A_CURL_ON, 0 }); s.tl.push_back({ t + len * 0.5f, A_STOP_ALL, 0 }); s.tl.push_back({ t + len * 0.5f + 0.05f, A_WRITHE_UPPER, 0 }); s.tl.push_back({ t + len * 0.5f + 0.05f, A_PEDAL_ON, 0 }); }
	s.tl.push_back({ t + len, A_STOP_ALL, 0 }); s.tl.push_back({ t + len + g_x.knockAgonyPause * (0.6f + 0.8f * Rnd01()), A_AGONY_NEXT, 0 });
}
static void DoAct(Session& s, int a, float v) {
	(void)v; const float K = g_x.flailStiffness, A = g_x.flailAmplitude, P = g_x.flailPeriod;
	switch (a) {
	case A_WINDMILL_ON: MsgB(s, "armsWindmillAdaptive").b("start", true).f("armStiffness", K).f("bodyStiffness", K * 0.9f).f("period", P).f("amplitude", A).f("phase", 0.0f).b("disableOnImpact", true).send(); break;
	case A_WRITHE_FULL: case A_WRITHE_UPPER:
		MsgB(s, "bodyWrithe").b("start", true).f("armStiffness", K).f("legStiffness", K).f("backStiffness", K).f("legPeriod", P * 0.9f).f("armPeriod", P).f("backPeriod", P * 1.3f)
			.f("legDamping", 1.0f).f("armDamping", 1.0f).f("backDamping", 1.0f).f("legAmplitude", A).f("armAmplitude", A).f("backAmplitude", A * 0.8f).f("kneeAmplitude", A).f("elbowAmplitude", A)
			.t("mask", a == A_WRITHE_FULL ? "fb" : "ub").b("rollOverFlag", a == A_WRITHE_FULL).send(); break;
	case A_PEDAL_ON: { bool pl = true, pr = true; if (g_x.woundAgony && s.knock) { if (s.woundPart >= 1 && s.woundPart <= 3) pl = false; else if (s.woundPart >= 4 && s.woundPart <= 6) pr = false; }   // the hurt leg stays limp
		MsgB(s, "pedalLegs").b("start", true).b("backPedal", false).f("legStiffness", K).b("pedalLeftLeg", pl).b("pedalRightLeg", pr).f("radius", 0.25f).f("angularSpeed", 6.0f).f("pedalOffset", 0.0f).f("speedAsymmetry", 0.3f).b("adaptivePedal4Dragging", false).send(); } break;
	case A_CURL_ON: MsgB(s, "bodyFoetal").b("start", true).t("mask", "fb").f("stiffness", K * 0.9f).f("asymmetry", 0.3f).f("dampingFactor", 1.0f).f("backTwist", 0.3f).send(); break;
	case A_CRAMP: MsgB(s, "bodyFoetal").b("start", true).t("mask", "fb").f("stiffness", v).f("asymmetry", 0.5f).f("dampingFactor", 1.0f).f("backTwist", 3.0f * Rnd01() - 1.5f).i("randomSeed", 1 + (int)(Rnd01() * 9998.0f)).send(); break;
	case A_ROLLUP_ON: MsgB(s, "bodyRollUp").b("start", true).t("mask", "fb").f("stiffness", K * 0.9f).f("legPush", 0.6f).f("armReachAmount", 0.5f).f("useArmToSlowDown", 0.5f).f("asymmetricalLegs", 0.3f).send(); break;
	case A_EXPLOSION: {                                                                         // like the engine's own explosion reaction: curl and pedal, or writhe, or windmill and pedal
		MsgB(s, "stopAllBehaviours").send(); const float r = Rnd01();
		if (r < g_x.explosionRollChance) { DoAct(s, A_PEDAL_ON, 0); DoAct(s, A_ROLLUP_ON, 0); }
		else if (r < g_x.explosionRollChance + g_x.explosionWritheChance) DoAct(s, A_WRITHE_FULL, 0);
		else { DoAct(s, A_WINDMILL_ON, 0); DoAct(s, A_PEDAL_ON, 0); }
		return; }
	case A_HIGHFALL_ON: MsgB(s, "highFall").b("start", true).f("bodyStiffness", K * 0.85f).f("armAmplitude", A).f("armPeriod", P * 0.6f).send(); break;
	case A_CATCHFALL_ON: MsgB(s, "stopAllBehaviours").send(); g_api->nm_agent_task_catch_fall(s.agent, nullptr); break;
	case A_STOP_ALL: MsgB(s, "stopAllBehaviours").send(); break;
	case A_AGONY_NEXT: ScheduleAgony(s); break;
	case A_FETAL: MsgB(s, "bodyFoetal").b("start", true).t("mask", "ub").f("stiffness", K * 0.9f).f("asymmetry", 0.3f).f("dampingFactor", 1.0f).f("backTwist", 0.3f).send(); break;       // upper body curled around the belly, legs left free to kick
	case A_HOLDGUT: MsgB(s, "shot").b("reachForWound", true).f("timeBeforeReachForWound", 0.05f).f("grabHoldTime", v > 0 ? v : 3.0f).f("bodyPart", 8).f("bodyStiffness", K).send(); break;
	case A_LEAN: { const float d[3] = { s.tripDir.x, s.tripDir.y, 0 }; g_api->nm_msg_begin(s.agent, "leanInDirection"); g_api->nm_msg_set_bool(s.agent, "start", 1); g_api->nm_msg_set_float(s.agent, "leanAmount", v); g_api->nm_msg_set_vec3(s.agent, "dir", d); g_api->nm_msg_send(s.agent, s.world); } break;
	case A_TRIP_ROLL: { const float d[3] = { s.tripDir.x, s.tripDir.y, 0 }; MsgB(s, "stopAllBehaviours").send();
		g_api->nm_msg_begin(s.agent, "rollDownStairs"); g_api->nm_msg_set_bool(s.agent, "start", 1); g_api->nm_msg_set_bool(s.agent, "useCustomRollDir", 1); g_api->nm_msg_set_vec3(s.agent, "customRollDir", d);
		g_api->nm_msg_set_float(s.agent, "stiffness", K * 0.8f); g_api->nm_msg_set_float(s.agent, "forcemag", 0.55f); g_api->nm_msg_set_float(s.agent, "m_armReachAmount", 1.0f); g_api->nm_msg_set_float(s.agent, "m_useArmToSlowDown", 1.0f); g_api->nm_msg_set_float(s.agent, "asymmetry", 0.2f);
		g_api->nm_msg_set_float(s.agent, "stiffnessDecayTarget", 4.0f); g_api->nm_msg_set_float(s.agent, "stiffnessDecayTime", 1.0f); g_api->nm_msg_send(s.agent, s.world); } break;
	case A_KNEES: s.kneel = true;                                                                              // the knees go: legs lose their strength while the body still tries to keep upright
		MsgB(s, "setStiffness").t("mask", "lb").f("bodyStiffness", 2.5f).f("damping", 1.0f).send();
		g_api->nm_msg_begin(s.agent, "injury"); g_api->nm_msg_set_int(s.agent, "part", 2); g_api->nm_msg_set_float(s.agent, "amount", 1.0f); g_api->nm_msg_send(s.agent, s.world);
		g_api->nm_msg_begin(s.agent, "injury"); g_api->nm_msg_set_int(s.agent, "part", 5); g_api->nm_msg_set_float(s.agent, "amount", 1.0f); g_api->nm_msg_send(s.agent, s.world); break;
	case A_CRAWL:                                                                               // a weak, slow pull with the arms and push with the legs
		MsgB(s, "armsWindmillAdaptive").b("start", true).f("armStiffness", K * 0.6f).f("bodyStiffness", K * 0.4f).f("period", 1.7f).f("amplitude", 0.7f).f("phase", 0.0f).b("disableOnImpact", false).send();
		MsgB(s, "pedalLegs").b("start", true).b("backPedal", false).f("legStiffness", K * 0.5f).b("pedalLeftLeg", true).b("pedalRightLeg", true).f("radius", 0.18f).f("angularSpeed", 3.0f).f("pedalOffset", 0.5f).f("speedAsymmetry", 0.5f).b("adaptivePedal4Dragging", true).send(); break;
	case A_SCRIPT: if ((size_t)v < s.smsgs.size()) SendScriptMsg(s, s.smsgs[(size_t)v]); break;
	}
}

// Out of strength next to a wall: reach for it and hold on for a moment. Returns how long it holds (0: no wall, or not this time).
static float GrabWall(Session& s) {
	if (g_x.grabChance <= 0 || Rnd01() >= g_x.grabChance || (s.hiddenMask & 0x1EE000u) == 0x1EE000u) return 0.0f;
	const float toU = (s.rootW.S != 0 ? s.rootW.S : 1.0f) / kUnit; const V3 c{ s.tr[70], s.tr[71], s.tr[72] };
	const V3 cw = mulMV(s.rootW.R, c * toU); const float from[3] = { s.rootW.T[0] + cw.x, s.rootW.T[1] + cw.y, s.rootW.T[2] + cw.z };
	float best = 2, bn[3] = { 0, 0, 0 }; V3 bd{ 0, 0, 0 };
	for (int k = 0; k < 12; k++) {                                                              // twelve directions around the chest, a little downwards
		const float a = k * 0.5236f; const V3 d = mulMV(s.rootW.R, V3{ std::cos(a), std::sin(a), -0.15f }); const float r = g_x.grabReach * toU;
		const float to[3] = { from[0] + d.x * r, from[1] + d.y * r, from[2] + d.z * r }; bool hit = false; float fr = 1, n[3] = { 0, 0, 0 };
		if (PickCast(from, to, g_groundFilter, hit, fr, n) && hit && fr < best && std::fabs(n[2]) < 0.45f) { best = fr; bn[0] = n[0]; bn[1] = n[1]; bn[2] = n[2]; bd = V3{ std::cos(a), std::sin(a), -0.15f }; }
	}
	if (best >= 1.0f) return 0.0f;
	const V3 p = c + bd * (g_x.grabReach * best), n = mulMTV(s.rootW.R, V3{ bn[0], bn[1], bn[2] }); const float pp[3] = { p.x, p.y, p.z }, nn[3] = { n.x, n.y, n.z };
	const float hold = 0.7f + 0.8f * Rnd01();
	g_api->nm_msg_begin(s.agent, "grab"); g_api->nm_msg_set_bool(s.agent, "start", 1); g_api->nm_msg_set_bool(s.agent, "surfaceGrab", 1); g_api->nm_msg_set_bool(s.agent, "useLeft", 1); g_api->nm_msg_set_bool(s.agent, "useRight", 1);
	g_api->nm_msg_set_vec3(s.agent, "pos1", pp); g_api->nm_msg_set_vec3(s.agent, "normalL", nn); g_api->nm_msg_set_vec3(s.agent, "normalR", nn); g_api->nm_msg_set_int(s.agent, "instanceIndex", -1);
	g_api->nm_msg_set_float(s.agent, "grabHoldMaxTimer", hold); g_api->nm_msg_set_float(s.agent, "reachDistance", g_x.grabReach + 0.2f); g_api->nm_msg_set_float(s.agent, "grabStrength", 0.4f); g_api->nm_msg_set_float(s.agent, "armStiffness", g_x.flailStiffness);
	if (g_api->nm_msg_send(s.agent, s.world) < 0) return 0.0f;
	s.tl.push_back({ s.rt + hold, A_STOP_ALL, 0 });
	std::stable_sort(s.tl.begin() + s.tlNext, s.tl.end(), [](const Session::TA& x, const Session::TA& y) { return x.t < y.t; });
	Log("observe[%u]: reaching for a wall %.2f m away, holding on for %.1f s", s.id, g_x.grabReach * best, hold); return hold;
}
// Dying on the floor: a struggle that fits the wound, then it lies still.
// Shot in the gut: on the floor it lies curled up on its side with both hands on its belly, cramping harder and weaker in turns, a little weaker each time, then goes limp (tools/end_test.py, group gut).
static void GutPain(Session& s) {
	const float T = g_x.gutCurlSeconds * (0.8f + 0.4f * Rnd01()); s.painFrom = s.rt + 0.35f; s.painTo = s.rt + std::max(1.0f, T);
	s.tl.push_back({ s.painFrom, A_STOP_ALL, 0 }); bool hard = true;                                  // the engine's own reaction to the shot has to end first, it holds the legs straight
	for (float t = s.painFrom + 0.02f; t < s.painTo - 0.3f; t += 0.35f + 0.45f * Rnd01(), hard = !hard) s.tl.push_back({ t, A_CRAMP, (hard ? 13.0f : 6.0f) * (1.0f - 0.5f * (t - s.rt) / (s.painTo - s.rt)) });
	s.tl.push_back({ s.painTo, A_STOP_ALL, 0 });
	Log("observe[%u]: gut shot: curled up in pain for %.1f s", s.id, s.painTo - s.rt);
}
static void Throes(Session& s, float in) {
	const int w = s.woundPart; const float t = s.rt + in, ln = std::max(0.6f, g_x.throesSeconds * DramaTime(g_x.drama) * (0.6f + 0.8f * Rnd01())), r = Rnd01(); const char* what;
	if (g_x.crawlChance > 0 && !(w >= 1 && w <= 6) && !(s.hiddenMask & (LegMask() | 0x1EE000u)) && Rnd01() < g_x.crawlChance) { s.tl.push_back({ t, A_CRAWL, 0 }); what = "crawling"; }
	else if (w >= 1 && w <= 6) { s.tl.push_back({ t, A_WRITHE_UPPER, 0 }); s.tl.push_back({ t, A_PEDAL_ON, 0 }); what = "writhing"; }
	else if (r < 0.45f) { s.tl.push_back({ t, A_FETAL, 0 }); s.tl.push_back({ t, A_PEDAL_ON, 0 }); if (g_x.holdGut && !(w >= 13)) s.tl.push_back({ t + 0.1f, A_HOLDGUT, ln }); what = "curled up, kicking"; }
	else if (r < 0.8f) { s.tl.push_back({ t, A_WRITHE_FULL, 0 }); what = "writhing"; }
	else { s.tl.push_back({ t, A_CURL_ON, 0 }); what = "curling up"; }
	s.tl.push_back({ t + ln, A_STOP_ALL, 0 });
	static int said = 0; if (said++ < 20) Log("observe[%u]: death throes: %s for %.1f s", s.id, what, ln);
}
// Another bullet while it is still on its feet: the engine's shot reaction again, at the part that was hit.
static void ShotAgain(Session& s, int part) {
	if (!g_x.shotEach || s.rt - s.lastReact < 0.12f || part < 0 || part > 20) return; s.lastReact = s.rt;
	float ap[3], vp[3]; V3 d{ 0, 0, 0 };
	if (AttackerPos(s.actor, ap) && Rd(s.actor + 0x30, vp, 12)) { d = mulMTV(s.rootW.R, V3{ vp[0] - ap[0], vp[1] - ap[1], 0.0f }); const float l = len(d); d = l > 1.0f ? d * (1.0f / l) : V3{ 0, 0, 0 }; }
	if (!(dot(d, d) > 0.5f)) return;
	const float* t = s.tr + part * 7; const float at[3] = { t[0], t[1], t[2] }, v[3] = { d.x * 300, d.y * 300, d.z * 300 }, n[3] = { -d.x, -d.y, -d.z };
	g_api->nm_msg_begin(s.agent, "shot"); g_api->nm_msg_set_int(s.agent, "bodyPart", part); g_api->nm_msg_set_vec3(s.agent, "hitPoint", at); g_api->nm_msg_set_vec3(s.agent, "bulletVel", v); g_api->nm_msg_set_vec3(s.agent, "normal", n);
	if (g_api->nm_msg_send(s.agent, s.world) < 0) { static int bad = 0; if (bad++ < 3) { char e[256] = ""; g_api->nm_last_error(e, sizeof e); Log("observe[%u]: the engine refused another shot: %s", s.id, e); } }
	else s.reacts++;
}

// Takes what the whole body turns faster than 'most' (rad/s, 0 = leave it) out of the parts' speeds; the parts' own movement and the speed of the body as a whole stay. Returns the turn it had, 0 when nothing was done.
static float Calm(V3* v, V3* w, const V3* p, float most) {
	if (most <= 0) return 0.0f;
	float M = 0, I = 0, pm[21]; V3 c{ 0, 0, 0 }, mv{ 0, 0, 0 }, L{ 0, 0, 0 };
	for (int i = 0; i < 21; i++) { float er, eh; int32_t par; pm[i] = 1; g_api->nm_build_part_info(g_fit, i, &pm[i], &er, &eh, &par); M += pm[i]; c = c + p[i] * pm[i]; mv = mv + v[i] * pm[i]; }
	c = c * (1.0f / M); mv = mv * (1.0f / M);
	for (int i = 0; i < 21; i++) { const V3 r = p[i] - c; L = L + cross(r, v[i] - mv) * pm[i]; I += pm[i] * dot(r, r); }
	const V3 t = L * (1.5f / std::max(0.1f, I)); const float l = len(t); if (l <= most) return 0.0f;                          // the same measure as the one MaxSpin goes by
	const V3 cut = t * (1.0f - most / l); for (int i = 0; i < 21; i++) { v[i] = v[i] - cross(cut, p[i] - c); w[i] = w[i] - cut; }
	return l;
}
// Off its feet by the kick alone. Creatures' ragdolls are light: every one in the logs took 9 to 17 m/s and was knocked down by the limit meant for people, so none ever staggered.
static bool HeavyKicked(const Session& s) { return !s.creature && g_x.heavyKick > 0 && s.rawKick > g_x.heavyKick; }
static std::string ActorName(uint32_t actor);
static bool StartAgent(Session& s, const V3* p, const Q* q, LARGE_INTEGER c, float dt) {
	const double T0 = NowMs();
	uint32_t ls = 0xFFFF; Rd(s.actor + 0x108, &ls, 4);                    // Actor::lifeState: 1 dying, 2 dead
	if (s.verbose) Log("observe[%u]: actor %08X life state %u one frame after the burst", s.id, s.actor, ls);
	if (g_requireDead && !s.knock && ls != 1 && ls != 2) { if (s.verbose) Log("observe[%u]: not dying or dead, leaving it to the game", s.id); return false; }
	float st[21 * 13], zp[21 * 7]; V3 vel[21];
	V3 rv[21], vMean{ 0, 0, 0 };                                                              // the motion the game's own ragdoll gave each part in its first frames
	V3 wv[21]; bool spun[21] = {}; int nb = 0; float bodySum = 0;
	for (int i = 0; i < 21; i++) { rv[i] = (p[i] - s.p0[i]) * (1.0f / dt); wv[i] = { 0, 0, 0 }; }
	if (g_driveBodies) {                                                                       // the speeds the game's bodies really have: the bones jump when the ragdoll takes over from the animation, which read as a hand kicked at 76 m/s
		const float S = s.rootW.S != 0 ? s.rootW.S : 1.0f, toM = 7.0f * kUnit / S; const V3 T{ s.rootW.T[0] / 7.0f, s.rootW.T[1] / 7.0f, s.rootW.T[2] / 7.0f };
		V3 bc[21], bv[21], bw[21]; bool bh[21] = {};
		for (auto& kv : s.rotPart) {
			uint32_t co = 0, vt = 0, body = 0; float c3[3], l3[3], a3[3]; const int i = kv.second;
			if ((s.hiddenMask & (1u << i)) || !Rd(kv.first + 0x1C, &co, 4) || !co || !Rd(co, &vt, 4) || vt != 0x10C53DC || !Rd(co + 0x10, &body, 4) || !GameBodyOk(body) || !GameGetBodyMotion(body, c3, l3, a3)) continue;
			bh[i] = true; nb++; bc[i] = mulMTV(s.rootW.R, V3{ c3[0], c3[1], c3[2] } - T) * toM; bv[i] = mulMTV(s.rootW.R, V3{ l3[0], l3[1], l3[2] }) * toM; bw[i] = mulMTV(s.rootW.R, V3{ a3[0], a3[1], a3[2] }); bodySum += len(bv[i]);
		}
		if (nb >= 8 && bodySum > 0.02f * nb) for (int i = 0; i < 21; i++) {
			int k = -1; float bd = 1e9f; if (bh[i]) k = i; else for (int j = 0; j < 21; j++) if (bh[j]) { const float d = len(bc[j] - p[i]); if (d < bd) { bd = d; k = j; } }     // no body of its own: it moves with the nearest one
			rv[i] = bv[k] + cross(bw[k], p[i] - bc[k]); wv[i] = bw[k]; spun[i] = true;
		}
	}
	if (s.verbose) Log("observe[%u]: start speeds from %s (%d bodies)", s.id, spun[0] ? "the game's bodies" : "the bones", nb);
	for (int i = 0; i < 21; i++) vMean = vMean + rv[i] * (1.0f / 21.0f);
	for (int i = 0; i < 21; i++) s.rawKick = std::max(s.rawKick, len(rv[i] - vMean));
	uint32_t pl0 = 0; const bool me = Rd(0x011DEA3C, &pl0, 4) && pl0 == s.actor;
	const bool bogus = !s.knock && !s.blastHit && s.hitWType < 0 && !me && std::max(len(rv[10]), len(vMean)) > 40.0f && !RecentPush(s.actor, GetTickCount(), 2500);   // no blast does that (36.9 m/s is the most ever logged): the game kicked a loose body wrongly, seen once at 83 m/s with a head shot off
	if (bogus) { Log("observe[%u]: the game kicked it at %.1f m/s, which cannot be right: treated as a normal shot", s.id, std::max(len(rv[10]), len(vMean))); s.rawKick = 0; }
	const bool blast = s.blastHit || (s.hitWType >= 9 && s.hitWType <= 12) || (s.knock && s.knockState == 1) || RecentPush(s.actor, GetTickCount(), 2500) || (s.hitWType < 0 && !me && !bogus && (len(rv[10]) > g_x.blastSpeed || len(vMean) > 8.0f));   // no weapon data: only a blast gets the whole body going that fast
	if (!s.knock) {                                                                            // a bullet pushes a body over, it does not send it spinning through the air
		V3 c{ 0, 0, 0 }, L{ 0, 0, 0 }, mv{ 0, 0, 0 }; float M = 0, I = 0, pm[21];
		for (int i = 0; i < 21; i++) { float er, eh; int32_t par; pm[i] = 1; g_api->nm_build_part_info(g_fit, i, &pm[i], &er, &eh, &par); M += pm[i]; c = c + p[i] * pm[i]; mv = mv + rv[i] * pm[i]; }
		c = c * (1.0f / M); mv = mv * (1.0f / M);
		for (int i = 0; i < 21; i++) { const V3 r = p[i] - c; L = L + cross(r, rv[i] - mv) * pm[i]; I += pm[i] * dot(r, r); }
		const V3 w = L * (1.5f / std::max(0.1f, I)); const float wl = len(w), wm = g_x.maxSpin * (blast ? 2.0f : 1.0f), ml = len(mv), mm = blast ? 1e9f : g_x.bulletMaxSpeed * (HeavyKicked(s) ? 1.5f : 1.0f);
		const V3 cut = wm > 0 && wl > wm ? w * (1.0f - wm / wl) : V3{ 0, 0, 0 }, off = mm > 0 && ml > mm ? mv * (1.0f - mm / ml) : V3{ 0, 0, 0 };
		for (int i = 0; i < 21; i++) { rv[i] = rv[i] - cross(cut, p[i] - c) - off; wv[i] = wv[i] - cut; }
		vMean = vMean - off; { V3 m{ 0, 0, 0 }; for (int i = 0; i < 21; i++) m = m + rv[i] * (1.0f / 21.0f); vMean = m; }
		if (s.verbose) Log("observe[%u]: the game left it moving at %.1f m/s and turning at %.1f rad/s%s%s", s.id, ml, wl, len(off) > 0 ? ", slowed down" : "", len(cut) > 0 ? ", turning held back" : "");
	}
	{ const float lim = blast ? 12.0f : 6.0f; for (int i = 0; i < 21; i++) { const V3 d = rv[i] - vMean; const float l = len(d); if (l > lim) rv[i] = vMean + d * (lim / l); rv[i] = rv[i] * g_velScale; } vMean = vMean * g_velScale; }
	int hitPart = 10; V3 hitDir{ 0, 0, 0 }; bool located = false;                              // the kill impulse lands on the part that was hit, so that part moves most relative to the rest
	if (g_hitLoc) { float best = 0; for (int i = 0; i < 21; i++) { V3 d = rv[i] - vMean; float l = len(d); if (l > best) { best = l; hitPart = i; hitDir = d; } } located = best >= g_hitMin; if (!located) { hitPart = 10; hitDir = { 0, 0, 0 }; } }
	const char* locFrom = "guessed from the kick";
	if (g_hitLoc && !s.knock) {                                                                // where the game says it was hit; the kick is only a guess, and the feet and hands win it whenever the body turns
		const HitRec hr = g_x.hitData ? RecentHit(s.actor, GetTickCount()) : HitRec(); int part = -1;
		if (hr.ok && !(hr.flags & 0x2000)) {
			float pp[21][3]; for (int i = 0; i < 21; i++) { pp[i][0] = p[i].x; pp[i][1] = p[i].y; pp[i][2] = p[i].z; }
			const V3 a = mulMTV(s.rootW.R, V3{ hr.at[0] - s.rootW.T[0], hr.at[1] - s.rootW.T[1], hr.at[2] - s.rootW.T[2] }) * (kUnit / s.size); const float at[3] = { a.x, a.y, a.z };
			part = PartOfLocation(hr.loc, at, pp);
		}
		if (part >= 0) locFrom = "from the game";
		else {                                                                                 // no record: what the player's crosshair was on, against the pose it was shot in
			float ray[6], pp[21][3]; for (int i = 0; i < 21; i++) { pp[i][0] = s.p0[i].x; pp[i][1] = s.p0[i].y; pp[i][2] = s.p0[i].z; }
			if (!blast && LastAim(s.actor, GetTickCount(), ray)) {
				const V3 o = mulMTV(s.rootW.R, V3{ ray[0] - s.rootW.T[0], ray[1] - s.rootW.T[1], ray[2] - s.rootW.T[2] }) * (kUnit / s.size), d = mulMTV(s.rootW.R, V3{ ray[3], ray[4], ray[5] }); const float oo[3] = { o.x, o.y, o.z }, dd[3] = { d.x, d.y, d.z };
				part = PartOnRay(oo, dd, pp); locFrom = part >= 0 ? "from your aim" : "your aim was off it, guessed from the kick";
			}
		}
		if (part >= 0) { hitPart = part; hitDir = rv[part] - vMean; located = true; }
		else if (hitPart == 2 || hitPart == 3 || hitPart == 5 || hitPart == 6 || hitPart == 15 || hitPart == 16 || hitPart == 19 || hitPart == 20) { hitPart = 10; locFrom = "not known, taken for the chest"; }
		static int said = 0; if (said++ < 200) Log("observe[%u]: hit in the %s (%s)", s.id, PartName(hitPart), locFrom);
	}
	const float chestSpeed = len(rv[10]);
	uint32_t plA = 0; const bool isPlayer = Rd(0x011DEA3C, &plA, 4) && plA == s.actor;
	// how the game's kill impulse is scaled: by what killed the actor (the weapon of the killing hit) or knocked it down
	const int wt = s.hitWType; float imp = g_x.impulseAll; const char* impName = "bullet";
	const bool pushed = RecentPush(s.actor, GetTickCount(), 2500);
	if (isPlayer) { imp *= g_x.impulsePlayer; impName = "player"; }
	else if (g_x.fall && s.floorDrop > 0.0f && !s.headGone) { imp *= g_x.impulseOther; impName = "fall"; }
	else if (s.knock) { if (s.knockState == 1 && !s.unconscious) { imp *= g_x.impulseExplosion; impName = "explosion (knocked down)"; } else { imp *= g_x.impulseKnock; impName = "knockdown"; } }
	else if (wt >= 9 && wt <= 12) { imp *= g_x.impulseExplosion; impName = "explosive weapon"; }
	else if (pushed) { imp *= g_x.impulseExplosion; impName = "pushed away (explosion)"; }
	else if (wt < 0 && chestSpeed > g_x.blastSpeed) { imp *= g_x.impulseExplosion; impName = "fast kill, no weapon data"; }
	else if (wt >= 0 && wt <= 2) { imp *= g_x.impulseMelee; impName = "melee"; }
	else imp *= g_x.impulseBullet * (1.0f + 0.5f * std::max(-0.5f, std::min(g_x.drama - 1.0f, 1.0f)));
	s.impScale = imp;
	if (s.verbose && std::fabs(imp - 1.0f) > 0.001f) Log("observe[%u]: kill impulse x%.2f (%s)", s.id, imp, impName);
	// died in water (feet well under the surface)?
	bool drowning = false; float waterZ = 0;
	if (g_x.drown && !s.knock) { uint32_t rs = 0; float wh = -3.4e38f; if (Rd(s.actor + 0x64, &rs, 4) && rs) Rd(rs + 8, &wh, 4); if (wh > -1.0e30f && s.rootW.T[2] < wh - g_x.drownDepth / kUnit) { drowning = true; waterZ = wh; } }
	const float regionMul = located ? RegionMul(hitPart) : 1.0f;
	if (g_x.momentum > 0.0f && !s.knock) {                                                         // the speed it was running at: only what the game's own ragdoll did not already carry over is added
		auto pit = g_pos.find(s.actor);
		if (pit != g_pos.end() && GetTickCount() - pit->second.vt < 1500) {
			const V3 mr = mulMTV(s.rootW.R, V3{ pit->second.vx, pit->second.vy, 0.0f }) * (1.0f / s.size);
			if (len(mr) > 0.3f) { s.runSpeed = len(mr); s.tripDir = mr * (1.0f / len(mr)); }
			const float ml = len(mr), along = ml > 0.01f ? (vMean.x * mr.x + vMean.y * mr.y) / ml : 0.0f;                 // a kick the other way is the bullet's, not lost speed
			V3 d = ml > 0.01f ? mr * (std::min(ml, std::max(0.0f, ml - along)) / ml) : V3{ 0, 0, 0 };
			float ap[3], vp[3];
			if (g_x.runDirection && ml >= kRunDirSpeed && !blast && !isPlayer && (s.hitWType < 0 || s.hitWType > 2) && s.floorDrop <= 0.0f && AttackerPos(s.actor, ap) && Rd(s.actor + 0x30, vp, 12)) {   // shot while running at the shooter: stopped; running away: runs on into the fall
				const V3 b = mulMTV(s.rootW.R, V3{ vp[0] - ap[0], vp[1] - ap[1], 0.0f }); const float bl = len(b);
				if (bl > 0.01f) {
					const RunShot r = RunIntoShot(ml, along, dot(b, mr) / (bl * ml));
					d = mr * ((r.along - along) / ml); s.runSpeed = r.left;
					static int said = 0; if (r.met != 0 && said++ < 200) Log("observe[%u]: shot while running %s at %.1f m/s: goes on at %.1f m/s (the game had it at %.1f)", s.id, r.met < 0 ? "at the shooter" : "away from the shooter", ml, r.along, along);
				}
			}
			if (ml > 0.3f && len(d) > 0.05f) {
				for (int i = 0; i < 21; i++) rv[i] = rv[i] + d * g_x.momentum;
				vMean = vMean + d * g_x.momentum;
				if (s.verbose) Log("observe[%u]: it was running at %.1f m/s: that speed is carried into the ragdoll (+%.1f m/s on top of what the game kept)", s.id, len(mr), len(d) * g_x.momentum);
			}
		}
	}
	const bool gun = (s.hitWType < 0 || s.hitWType > 2) && !(s.hitWType >= 9 && s.hitWType <= 12);
	const bool shot = gun && !blast && !s.knock, tooFast = !shot && chestSpeed > g_balanceMaxSpeed;     // a bullet is not a blast, however fast the game shoves the chest: until v0.60 one shotgun kill after the other skipped the stagger and flew off. HeavyKick alone decides for guns
	const bool headless = s.headGone && !drowning && !s.knock && !s.legGone && g_balance && g_x.headlessSeconds > 0 && s.floorDrop <= 0.0f && !tooFast && Rnd01() < g_x.headlessChance;   // the body stays up for a moment without its head
	HitRec wr; WeaponHit wh; const float power = !s.knock && !isPlayer ? HitPower(s.actor, s.ratio, wr, wh) : -1.0f;   // the weapon says how hard it was; the kick only when the weapon is not known, or is in between
	const bool heavy = !headless && !s.knock && !isPlayer && gun && HeavyKicked(s) && !(power >= 0 && power < 0.5f);   // off its feet: only by the kick the game really gave it. The weapon is just logged: v0.42-0.43 let it decide, and every big gun threw the body and skipped the stagger. A weak gun never does it: a head snapping back reads as a hard kick (12 damage from 20 m, three times in the v0.61 log)
	if (power < 0 && gun && !s.knock && !isPlayer && !blast) { static int said = 0; if (said++ < 60) Log("observe[%u]: killed with an unknown weapon, kick %.1f m/s%s", s.id, s.rawKick, heavy ? ", heavy" : ""); }
	if (shot && !heavy && chestSpeed > g_balanceMaxSpeed) { static int said = 0; if (said++ < 200) Log("observe[%u]: shoved at %.1f m/s by a bullet: not taken for a blast", s.id, chestSpeed); }
	if (power >= 0) { static int said = 0; if (said++ < 200) Log("observe[%u]: killed with weapon %08X (%s): type %d, base damage %d, %d projectiles (%d hits at once), %.1f m away, kick %.1f m/s -> power %.2f%s", s.id, wr.weap, wr.from, wh.type, wh.damage, wh.projectiles, wh.landed, wh.metres, s.rawKick, power, heavy ? ", heavy" : ""); }
	int cripPart = -1; V3 cripDirW{ 0, 0, 0 }; const bool crip = s.knock && s.unconscious && CripFor(s.actor, cripPart, cripDirW);   // a crippled limb put it down: it staggers on it first
	const bool willBalance = !heavy && (headless || crip || (!drowning && !s.knock && g_balance && !s.headGone && !s.legGone && !tooFast && regionMul > 0.0f));
	const bool trip = willBalance && !headless && !s.knock && g_x.tripChance > 0 && s.runSpeed > g_x.tripSpeed && Rnd01() < g_x.tripChance;
	const float bf = trip ? 1.0f : willBalance ? std::min(1.0f, g_balanceVelScale * g_x.drama) : 1.0f, vs = g_velScale * bf;                       // a body that is meant to stay up inherits less of the kill's motion
	const float turning = Calm(rv, wv, p, willBalance && !trip && s.kind == 0 ? 2.5f : 0.0f);     // turning over is what brings a stagger down early, not the kick of the limb that was hit (tools/stagger_test.py)
	if (turning > 0) { V3 m{ 0, 0, 0 }; for (int i = 0; i < 21; i++) m = m + rv[i] * (1.0f / 21.0f); vMean = m; }
	V3 slow{ 0, 0, 0 };                                                                        // a body that tries to keep its feet is not slid along faster than it can step
	if (willBalance && !trip && g_x.stumbleSpeed > 0) { const V3 m{ vMean.x * bf * imp, vMean.y * bf * imp, 0 }; const float l = len(m); if (l > g_x.stumbleSpeed) slow = m * (g_x.stumbleSpeed / l - 1.0f); }
	else if (!blast && !s.knock && g_x.bulletMaxSpeed > 0) {                                     // the limit holds for what it starts with in the end: the speed it ran at and the impulse scale come on top of what was limited above
		const V3 m{ vMean.x * bf * imp, vMean.y * bf * imp, 0 }; const float l = len(m), most = std::max(s.runSpeed, g_x.bulletMaxSpeed * (HeavyKicked(s) ? 1.5f : 1.0f));
		if (l > most) { slow = m * (most / l - 1.0f); if (s.verbose) Log("observe[%u]: start speed held to %.1f m/s (was %.1f)", s.id, most, l); }
	}

	for (int i = 0; i < 21; i++) {
		vel[i] = rv[i] * (bf * imp) + slow; { const float vl = len(vel[i]); if (g_x.maxLaunchSpeed > 0 && vl > g_x.maxLaunchSpeed) vel[i] = vel[i] * (g_x.maxLaunchSpeed / vl); }
		Q dq = mul(q[i], conj(s.q0[i])); if (dq.w < 0) dq = { -dq.x, -dq.y, -dq.z, -dq.w };
		float w = std::min(1.0f, dq.w), ang = 2 * std::acos(w), sn = std::sqrt(std::max(0.0f, 1 - w * w));
		V3 av = sn > 1e-5f ? V3{ dq.x / sn, dq.y / sn, dq.z / sn } * (ang * vs * imp / dt) : V3{ 0, 0, 0 };
		if (spun[i]) av = wv[i] * (vs * imp); { const float al = len(av); const float am = blast ? 25.0f : 12.0f; if (al > am) av = av * (am / al); }
		float* o = st + i * 13; o[0] = p[i].x; o[1] = p[i].y; o[2] = p[i].z; o[3] = q[i].x; o[4] = q[i].y; o[5] = q[i].z; o[6] = q[i].w;
		o[7] = vel[i].x; o[8] = vel[i].y; o[9] = vel[i].z; o[10] = av.x; o[11] = av.y; o[12] = av.z;
		float* t = zp + i * 7; t[0] = p[i].x; t[1] = p[i].y; t[2] = p[i].z; t[3] = q[i].x; t[4] = q[i].y; t[5] = q[i].z; t[6] = q[i].w;
		s.prev[i * 3] = p[i].x; s.prev[i * 3 + 1] = p[i].y; s.prev[i * 3 + 2] = p[i].z;
	}
	const float zero[3] = { 0, 0, 0 };
	bool meshed = false;
	if (s.build) { BuildWork(*s.build, true); if (s.build->ok) { s.world = s.build->w; s.build->live = true; s.gcx = s.build->job.centre[0]; s.gcy = s.build->job.centre[1]; } if (s.build->done) { BuildFree(s.build); s.build = nullptr; } }
	if (s.world) { meshed = s.meshed = s.real = true; s.gFrom = p[0].z; s.gLast = s.rt; delete s.ground; s.ground = nullptr; }
	else s.world = g_api->nm_world_create();
	if (!meshed && !s.ground && g_x.realCollision && g_worldCollision && g_groundReady && s.floorDrop <= 0.0f && !s.groundFailed && PickWorld()) {   // no collision from the game after all: the ground is sampled with rays, now
		s.ground = new GroundGrid(); GroundInit(*s.ground, 0, 0, g_groundCell, g_groundHalf);
		for (int k = 0; k < 40 && !s.ground->done() && !s.groundFailed; k++) GroundWork(*s.ground, 100, GroundRayCb, &s);
		static int said = 0; if (said++ < 30) Log("observe[%u]: no floor in the game's collision, sampled %d of %d ground cells instead%s", s.id, s.ground->count(kCellGround), s.ground->total(), s.groundFailed ? " (rays failed: flat floor)" : "");
	}
	if (s.ground) {
		const int total = s.ground->total(), cells = s.ground->count(kCellGround), open = s.ground->count(kCellOpen);
		std::vector<float> pos; std::vector<uint32_t> tri; GroundResult gr;
		if (!s.groundFailed) gr = GroundMesh(*s.ground, g_groundTrusted, pos, tri);
		if (!gr.use) { if (s.verbose) Log("observe[%u]: ground: %d of %d cells found, %d open, not trusted, using a flat floor (check GroundFilter)", s.id, cells, total, open); }
		else if (tri.empty() || g_api->nm_world_add_mesh(s.world, pos.data(), (int)pos.size() / 3, tri.data(), (int)tri.size() / 3, nullptr) == 0) {
			if (cells >= total * 2 / 5) g_groundTrusted = true;
			AddFloor(s.world, 0, 0, gr.floorZ, g_x.floorHalfMesh); meshed = true; s.meshed = true; s.gLow = gr.low; s.gOpen = gr.open; s.gFrom = p[0].z; s.gcx = 0; s.gcy = 0;
			if (s.verbose) Log("observe[%u]: ground mesh from %d/%d cells, %d over a drop, lowest %.2f m, %d triangles", s.id, cells, total, open, gr.low, (int)tri.size() / 3);
		}
		delete s.ground; s.ground = nullptr;
	}
	if (!meshed) AddFloor(s.world, 0, 0, s.floorDrop > 0 ? -s.floorDrop - 0.02f : 0.0f, g_x.floorHalfFlat);
	if (!meshed && g_worldCollision && g_groundReady && !s.groundFailed) { s.meshed = true; s.gLow = s.floorDrop > 0 ? -s.floorDrop : 0.0f; s.gcx = 1e6f; }   // killed in the air or over a drop: look for the real ground at once instead of keeping the flat floor
	const double T1 = NowMs();
	s.agent = g_api->nm_agent_create(s.body(), zero, 0.0f, 0.3f);
	if (!s.agent) return false;
	g_api->nm_agent_set_mode(s.agent, NM_MODE_LEAD);
	if (g_x.coupling && g_driveBodies && (!s.creature || g_x.coupleCreatures || s.fit)) CoupleInit(s);   // creatures without a body of their own keep the old drive unless [Drive] CoupleCreatures=1 (their ragdolls are built differently and got launched)
	g_api->nm_agent_set_part_states(s.agent, st, 21); g_api->nm_agent_set_zero_pose(s.agent, zp, 21);
	const double T2 = NowMs();
	V3 chest = p[10], cv = vel[10]; float hs = std::sqrt(cv.x * cv.x + cv.y * cv.y);
	float at[3] = { chest.x, chest.y, chest.z }, dir[3] = { hs > 0.05f ? cv.x / hs : 0.0f, hs > 0.05f ? cv.y / hs : 1.0f, 0.0f };
	if (located) {                                                                                // aim the engine's shot reaction at the part that was really hit, from the direction it was kicked
		at[0] = p[hitPart].x; at[1] = p[hitPart].y; at[2] = p[hitPart].z;
		const float hl = len(hitDir); if (hl > 0.05f) { dir[0] = hitDir.x / hl; dir[1] = hitDir.y / hl; dir[2] = hitDir.z / hl; }
		if (s.verbose) Log("observe[%u]: hit location: %s (part %d), kicked %.1f m/s relative to the rest", s.id, PartName(hitPart), hitPart, len(hitDir));
	} else if (s.verbose && g_hitLoc) Log("observe[%u]: hit location unclear, treating it as a chest hit", s.id);
	s.woundPart = located ? hitPart : -1;
	if (g_x.stagger && !s.knock) {                                                               // push it away from whoever shot it
		float ap[3], vp[3];
		if (AttackerPos(s.actor, ap) && Rd(s.actor + 0x30, vp, 12)) {
			const float dx = vp[0] - ap[0], dy = vp[1] - ap[1], l = std::sqrt(dx * dx + dy * dy);
			if (l > 1.0f) { V3 rd = mulMTV(s.rootW.R, V3{ dx / l, dy / l, 0.0f }); const float rl = len(rd); if (rl > 0.01f) { dir[0] = rd.x / rl; dir[1] = rd.y / rl; dir[2] = rd.z / rl; if (s.verbose) Log("observe[%u]: staggering away from the attacker", s.id); } }
		}
	}
	if (crip) { hitPart = cripPart; located = true; const V3 rd = mulMTV(s.rootW.R, cripDirW); const float rl = len(rd); if (rl > 0.01f) { dir[0] = rd.x / rl; dir[1] = rd.y / rl; dir[2] = 0; } }
	float health = g_shotHealth;                                                              // 'fatal' by default: the body collapses at once
	const float rr = Rnd01();
	const bool airborne = !drowning && g_x.fall && s.floorDrop > 0.0f && !s.headGone && (!isPlayer || vMean.z < -2.0f);   // the player's floor reading is not to be trusted on its own (it said 7 m on flat ground)                          // shot in the air, or thrown off a ledge
	const FlameLook fl = g_x.burn && g_x.burnByFlames && !s.knock ? LookForFlames(s.actor) : FlameLook();
	if (fl.effects) { static int said = 0; if (said++ < 60) Log("observe[%u]: %s: %s", s.id, fl.burning ? "flames on it" : "effects on it, not known as fire", fl.why); }
	const bool guess = !(g_x.burnByFlames && FlamesProven() && !fl.effects);                    // no effect on it at all: hit three times, not burning
	const bool burning = !airborne && g_x.burn && willBalance && (fl.burning || s.nodeBurn || s.hitFire || (guess && g_x.burnByDamageTicks && s.dotCount >= g_x.dotTicks && !located && chestSpeed < 0.8f));   // three hits in a row are also just three bullets: burning to death comes without a kick
	const bool shocked = !airborne && !burning && g_x.shock && willBalance && (s.nodeShock || s.hitShock);
	const bool thrown = !airborne && !burning && !shocked && g_x.explosion && !s.headGone && (s.knock ? s.knockState == 1 : (regionMul > 0.0f && (tooFast || (heavy && chestSpeed > g_balanceMaxSpeed))));
	const bool gut = g_x.gutCurl && located && (hitPart == 0 || hitPart == 7 || hitPart == 8) && Rnd01() < g_x.gutCurlChance;
	s.kind = drowning ? 5 : airborne ? 4 : burning ? 1 : shocked ? 2 : thrown ? 3 : 0;
	bool skipShot = false;
	if (s.kind == 5) {                                                                         // died in water: thrash, then sink
		skipShot = true; s.balancing = false; s.relaxed = true; s.drown = true; s.waterZ = waterZ;
		TimeVars tv; tv.fall = g_x.drownSeconds;
		if (!ApplyScript(s, "Drown", 0.0f, tv)) {
			s.tl.push_back({ 0.0f, A_WINDMILL_ON, 0 }); s.tl.push_back({ 0.0f, A_PEDAL_ON, 0 }); s.tl.push_back({ 0.6f, A_WRITHE_UPPER, 0 }); s.tl.push_back({ g_x.drownSeconds, A_STOP_ALL, 0 });
		}
		Log("observe[%u]: reaction: drowning (feet %.2f m under the surface)", s.id, (waterZ - s.rootW.T[2]) * kUnit);
	} else if (s.kind == 4) {                                                                  // falling: arms flail, legs pedal, then brace for the landing
		skipShot = true; s.balancing = false; s.relaxed = true;
		const float T = std::sqrt(2.0f * s.floorDrop / 9.81f);
		TimeVars tv; tv.fall = T;
		if (!ApplyScript(s, "Fall", 0.0f, tv)) {
			s.tl.push_back({ 0.0f, A_HIGHFALL_ON, 0 });
			if (Rnd01() < g_x.fallCatchChance) s.tl.push_back({ std::max(0.1f, T - 0.3f), A_CATCHFALL_ON, 0 });
			s.tl.push_back({ T + 0.8f, A_STOP_ALL, 0 });
		}
		Log("observe[%u]: reaction: falling %.1f m", s.id, s.floorDrop);
	} else if (s.kind == 3) {                                                                  // thrown by a blast: windmill, pedal or writhe in the air
		skipShot = true; s.balancing = false; s.relaxed = true;
		TimeVars tv; tv.explosion = g_x.explosionSeconds * (0.8f + 0.4f * rr);
		if (!ApplyScript(s, "Explosion", 0.0f, tv)) {
			s.tl.push_back({ 0.0f, A_EXPLOSION, 0 });
			s.tl.push_back({ tv.explosion, A_STOP_ALL, 0 });
		}
		if (s.verbose) Log("observe[%u]: reaction: thrown (chest speed %.1f m/s)", s.id, chestSpeed);
	} else if (willBalance) {                                                                  // dying but not thrown: stay on its feet and stumble for a moment, then give up
		s.balanceFor = headless ? g_x.headlessSeconds * (0.7f + 0.6f * rr) : g_balanceSeconds * regionMul * (0.7f + 0.6f * rr) * DramaTime(g_x.drama); s.balanceT = 0; s.throes = !headless && !gut && Rnd01() < g_x.throesChance;
		if (headless) Log("observe[%u]: headless, stays up for about %.1f s", s.id, s.balanceFor); s.relaxed = false;
		if (crip) { s.balanceFor = g_x.staggerSeconds * (0.85f + 0.3f * rr); s.throes = false; Log("observe[%u]: crippled, staggering on it for %.1f s before going down", s.id, s.balanceFor); }
		g_api->nm_set_task_param("NMShot_Standing", "*", "shotMaxSteps", (float)g_balanceSteps);
		health = g_balanceHealth; s.balancing = true; s.pelvis0 = p[0].z;                                             // 100 or more keeps the body upright until we tell it to relax
		if (!g_balancePush) { dir[0] = dir[1] = dir[2] = 0.0f; }
		if (s.kind == 1) {                                                                       // burning: arms windmill while it staggers, then it writhes on the ground
			StartBurning(s, 0.0f, rr);
		} else if (s.kind == 2) {                                                                // shocked: convulses
			s.balanceFor = g_x.shockBalanceSeconds * (0.7f + 0.6f * rr); const float t = s.balanceFor + 0.05f;
			TimeVars tv; tv.balance = s.balanceFor; tv.shock = g_x.shockSeconds;
			if (!ApplyScript(s, "Shock", 0.0f, tv)) { s.tl.push_back({ 0.0f, A_WRITHE_UPPER, 0 }); s.tl.push_back({ t, A_WRITHE_FULL, 0 }); s.tl.push_back({ t + g_x.shockSeconds, A_STOP_ALL, 0 }); }
			Log("observe[%u]: reaction: shocked", s.id);
		} else if (trip) {                                                                       // shot running: a few steps on, leaning into the fall, then over and tumbling
			s.balanceFor = 0.3f + 0.35f * rr; s.throes = false;
			s.tl.push_back({ 0.0f, A_LEAN, 0.75f }); s.tl.push_back({ s.balanceFor + 0.02f, A_TRIP_ROLL, 0 }); s.tl.push_back({ s.balanceFor + 1.3f, A_STOP_ALL, 0 });
			Log("observe[%u]: reaction: shot running at %.1f m/s, tumbling forward", s.id, s.runSpeed);
		} else if (!gut && !headless && located && hitPart <= 10 && g_x.kneesChance > 0 && Rnd01() < g_x.kneesChance) {   // the knees go first
			s.balanceFor = std::min(s.balanceFor, 0.9f + 0.4f * rr) + 0.4f;
			s.tl.push_back({ 0.12f, A_KNEES, 0 }); s.tripDir = { dir[0], dir[1], 0 }; s.tl.push_back({ s.balanceFor - 0.15f, A_LEAN, 0.6f });
			Log("observe[%u]: reaction: drops to the knees", s.id);
		} else if (gut) {                                                                        // hit low in the body: it folds over and curls up as it goes down
			TimeVars tv; tv.balance = s.balanceFor; tv.gut = g_x.gutCurlSeconds;
			if (!ApplyScript(s, "Gut", 0.0f, tv)) { s.gutPain = true; s.balanceFor = std::min(s.balanceFor, 1.5f); }
			Log("observe[%u]: reaction: shot in the gut, holds its belly and folds up", s.id);
		}
		if (s.verbose) Log("observe[%u]: balancing for about %.1f s (chest speed %.1f m/s)", s.id, s.balanceFor, chestSpeed);
	} else if (heavy) {
		s.tl.push_back({ 0.0f, A_WINDMILL_ON, 0 }); s.tl.push_back({ 0.6f, A_STOP_ALL, 0 });
		Log("observe[%u]: heavy hit (kick %.1f m/s, weapon power %.2f): knocked off its feet", s.id, s.rawKick, power);
	} else if (g_balance) Log("observe[%u]: no balancing (%s, chest speed %.1f m/s)", s.id, s.headGone ? "head is gone" : (s.legGone ? "a leg is cut off" : (regionMul <= 0.0f ? "hit in the head" : "thrown too hard")), chestSpeed);
	if (!skipShot) g_api->nm_agent_task_shot(s.agent, s.world, nullptr, hitPart, at, dir, health);
	if (crip) { g_api->nm_msg_begin(s.agent, "injury"); g_api->nm_msg_set_int(s.agent, "part", hitPart); g_api->nm_msg_set_float(s.agent, "amount", hitPart <= 6 ? 0.8f : 1.0f); g_api->nm_msg_send(s.agent, s.world); }
	const double T3 = NowMs(); s.stageMs[0] = T1 - T0; s.stageMs[1] = T2 - T1; s.stageMs[2] = T3 - T2;
	if (s.knock && g_x.knockAgony && (s.knockState != 3 || g_x.knockOutAgony)) { float lastT = 0; for (const auto& e : s.tl) lastT = std::max(lastT, e.t); s.tl.push_back({ s.tl.empty() ? 1.0f : lastT + 0.15f, A_AGONY_NEXT, 0 }); if (s.verbose) Log("observe[%u]: will keep fumbling on the floor until the game gets it up", s.id); }
	if (!s.knock && !s.creature && !s.headGone && !isPlayer) FaceStart(s.actor, s.id, ActorName(s.actor).c_str());
	s.last = c; s.frame = 0; s.phase = 2;
	s.mode = (g_driveBodies && SetupDriveBodies(s)) ? 1 : 0;
	if (!s.mode && s.hiddenMask && g_skipDismembered) { Log("observe[%u]: cut-off limb and the bodies cannot be driven, leaving the corpse to the game", s.id); return false; }
	if (!s.mode && s.needDynamic) { Log("observe[%u]: not a ragdoll the simulation can drive, left to the game", s.id); return false; }
	if (!s.mode && isPlayer) { Log("observe[%u]: player: the game's bodies cannot be driven, left to the game (the player is never switched to keyframed)", s.id); return false; }
	if (!s.mode) { s.coupled = false; KeyframeGameBodies(s); }
	if (s.mode == 1) LogBodies(s);
	if (isPlayer && s.mode == 1 && g_x.playerDeathCam && GetModuleHandleA("NVSE_EnhancedCamera.dll")) Log("observe[%u]: player: Enhanced Camera is loaded, the camera is left to it", s.id);
	else if (isPlayer && s.mode == 1 && g_x.playerDeathCam) { uint8_t tp = 1; Rd(plA + 0x64A, &tp, 1); if (!tp) { const uint8_t one = 1; Wr(plA + 0x64A, &one, 1); Wr(plA + 0x64C, &one, 1); Log("observe[%u]: player: died in first person, the third-person camera is switched on to show the ragdoll", s.id); } }
	s.impSeen = g_impN;
	if (s.verbose) Log("observe[%u]: Delirium body started (pelvis %.2f m/s, chest %.2f m/s)", s.id, len(vel[0]), len(vel[10]));
	if (s.verbose) { uint32_t rc = 0, rn = 0; Rd(s.actor + 0xAC, &rc, 4); if (rc) Rd(rc + 0x58, &rn, 4); Log("observe[%u]: the actor's ragdoll controller %08X (its node %08X, skeleton root %08X); game hit location %d, rig part hit %d", s.id, rc, rn, s.root, s.hitLoc, s.woundPart >= 0 ? s.woundPart : -1); }
	if (s.verbose) Log("observe[%u]: start-up stages: world and ground mesh %.1f ms, agent %.1f ms, shot %.1f ms, drive set-up %.1f ms", s.id, s.stageMs[0], s.stageMs[1], s.stageMs[2], NowMs() - T3);
	return true;
}

// Write the pose into the bones (world and local), then the world transforms of everything below, leaves included.
static void Drive(Session& s, const float* tr) {
	V3 P[21]; Q Qp[21];
	for (int i = 0; i < 21; i++) { P[i] = { tr[i * 7], tr[i * 7 + 1], tr[i * 7 + 2] }; Qp[i] = norm({ tr[i * 7 + 3], tr[i * 7 + 4], tr[i * 7 + 5], tr[i * 7 + 6] }); }
	std::map<uint32_t, WorldXform> cur; unsigned ok = 0;
	for (uint32_t n : s.order) {
		int rp = s.rotPart[n], pp = s.posPart[n];
		WorldXform now, l0; if (!NodeWorld(n, now) || !NodeLocal(n, l0)) continue;
		V3 joint = P[pp] + rot(Qp[pp], s.anchor[pp]);
		float Rb[9]; toMat(norm(mul(Qp[rp], g_rig.part[rp].offset)), Rb);
		WorldXform w{}; mulMM(s.rootW.R, Rb, w.R);
		V3 t = mulMV(s.rootW.R, joint * (s.rootW.S / kUnit)); w.T[0] = s.rootW.T[0] + t.x; w.T[1] = s.rootW.T[1] + t.y; w.T[2] = s.rootW.T[2] + t.z; w.S = now.S;       // scale is fixed up below from the parent and the local scale
		uint32_t par = NodeParent(n); WorldXform pw{};
		auto it = cur.find(par); if (it != cur.end()) pw = it->second; else if (!par || !NodeWorld(par, pw)) continue;
		if (l0.S < 0.02f) { cur[n] = now; continue; }                                    // the game scaled this part away (dismembered): leave it hidden, do not stretch it back
		w.S = pw.S * l0.S;
		WorldXform l{}; mulMTM(pw.R, w.R, l.R);
		V3 d{ w.T[0] - pw.T[0], w.T[1] - pw.T[1], w.T[2] - pw.T[2] }; float ips = pw.S != 0 ? 1.0f / pw.S : 1.0f;
		V3 lt = mulMTV(pw.R, d) * ips; l.T[0] = lt.x; l.T[1] = lt.y; l.T[2] = lt.z; l.S = l0.S;                                          // keep the game's local scale
		if (NodeWriteWorld(n, w) && NodeWriteLocal(n, l)) { cur[n] = w; s.wrote[n] = { w.T[0], w.T[1], w.T[2] }; ok++; }
	}
	s.nWritten = ok;
	std::deque<uint32_t> q; std::map<uint32_t, bool> done;
	for (auto& kv : cur) { q.push_back(kv.first); done[kv.first] = true; }
	unsigned prop = 0;
	while (!q.empty() && prop < 900) {
		uint32_t n = q.front(); q.pop_front(); const WorldXform pw = cur[n];
		std::vector<uint32_t> kids; if (!NodeIsPlainNode(n) || !NodeChildren(n, kids)) continue;
		for (uint32_t c : kids) {
			if (done[c]) continue;
			done[c] = true;
			WorldXform l; if (!NodeLocal(c, l)) continue;                        // hair and other rigid attachments are leaves: they need their world transform too
			WorldXform w{}; mulMM(pw.R, l.R, w.R); w.S = pw.S * l.S;
			V3 t = mulMV(pw.R, V3{ l.T[0], l.T[1], l.T[2] } * pw.S); w.T[0] = pw.T[0] + t.x; w.T[1] = pw.T[1] + t.y; w.T[2] = pw.T[2] + t.z;
			if (NodeWriteWorld(c, w)) { cur[c] = w; prop++; if (NodeIsPlainNode(c)) q.push_back(c); }
		}
	}
	s.nPropagated = prop;
}

static bool NodesStillValid(const Session& s) {                  // a freed or replaced bone (dismemberment swaps parts of the skeleton) must never be written to
	for (const auto& id : s.ids) {
		uint32_t vt = 0, nm = 0;
		if (!Rd(id.node, &vt, 4) || vt != 0x109B5AC || NodeParent(id.node) != id.parent || !Rd(id.node + 8, &nm, 4) || nm != id.name) return false;
	}
	return true;
}

// returns false when the session is finished

// Water: the engine has no water, so a drowning body gets the water's buoyancy and drag as velocity changes every step.
static void Buoyancy(Session& s, float dt) {
	float com[3], cv[3]; if (g_api->nm_agent_get_com(s.agent, com, cv) < 0) return;
	const float surf = (s.waterZ - s.rootW.T[2]) * kUnit / (s.rootW.S != 0 ? s.rootW.S : 1.0f);   // the surface, in the engine's frame (metres above the actor's root)
	if (com[2] > surf) return;
	const float k = std::min(1.0f, g_x.drownDrag * dt);
	const float dv[3] = { -cv[0] * k, -cv[1] * k, -cv[2] * k + 9.81f * dt * g_x.drownBuoyancy };
	g_api->nm_agent_add_velocity(s.agent, dv);
}
// Shooting an actor that is dying in the Delirium state: a slow shot brings it down sooner, rapid fire keeps it up a little longer.
static void ShotAgain(Session& s, int part);
static void ShotEvent(Session& s, const char* via, int part) {
	if (!g_x.shotReact) return;
	const bool first = s.hits == 0; const float gap = first ? 99.0f : s.rt - s.lastHitT; s.lastHitT = s.rt; s.hits++;
	if (s.balancing && !s.relaxed) {
		if (!first && gap <= g_x.shotRapidWindow) {
			const float add = std::min(g_x.shotExtend, g_x.shotMaxExtend - s.extended); if (add > 0) { s.balanceFor += add; s.extended += add; }
			float ap[3], vp[3];                                                                    // the chest is twisted sideways, alternately, by each shot of the burst
			if (g_x.shotShake > 0.0f && AttackerPos(s.actor, ap) && Rd(s.actor + 0x30, vp, 12)) {
				const float dx = vp[0] - ap[0], dy = vp[1] - ap[1], l = std::sqrt(dx * dx + dy * dy);
				if (l > 1.0f) { s.shakeSign = -s.shakeSign; const V3 lat = mulMTV(s.rootW.R, V3{ -dy / l, dx / l, 0.0f }) * (g_x.shotShake * s.shakeSign); const float at[3] = { s.tr[70], s.tr[71], s.tr[72] }, J[3] = { lat.x, lat.y, lat.z }; g_api->nm_agent_apply_impulse(s.agent, 10, at, J); }
			}
		}
		ShotAgain(s, part);
		s.pendShorten = true; s.shortenAt = s.rt + g_x.shotRapidWindow;                              // brought down sooner unless another shot follows within the window
	}
	static int said = 0; if (said++ < 12) Log("observe[%u]: shot again in the Delirium state (%s), hit %d, %s, standing until %.1f s (%s)", s.id, via, s.hits, first ? "the first" : (std::to_string(gap) + " s after the last").c_str(), s.balanceFor, (s.balancing && !s.relaxed) ? "still up" : "already down");
}
// Impulses the game applied to this body's motions (a bullet on the corpse, Involuntary Discharge's recoil, a second blast) go into the simulation; a hit with no impulse of its own pushes.
static void ProcessHits(Session& s) {
	if (s.mode != 1 || !s.agent || (!g_x.shotReact && !g_x.tapImpulses)) return;
	if (s.pendShorten && s.rt >= s.shortenAt) { s.pendShorten = false; if (s.balancing && !s.relaxed) { const float rem = std::max(0.0f, s.balanceFor - s.balanceT); s.balanceFor = s.balanceT + rem * g_x.shotShorten; } }
	const DWORD now = GetTickCount(); bool hit = false; int part = 10; const char* via = "impulse";
	const LONG top = g_impN; const LONG from = std::max(s.impSeen, top > 256 ? top - 256 : (LONG)0); s.impSeen = top;
	if (g_x.tapImpulses) for (LONG i = from; i < top; i++) {
		if (now - (DWORD)g_impTick[i & 255] > 300) continue;
		const uint32_t m = (uint32_t)g_impMotion[i & 255];
		for (auto& d : s.dbodies) if (d.motion == m) {
			auto it = s.rotPart.find(d.node); if (it == s.rotPart.end()) break;
			const int pi = it->second; if (pi < 0 || pi >= 21) break;
			const V3 jr = mulMTV(s.rootW.R, V3{ g_impJ[i & 255][0], g_impJ[i & 255][1], g_impJ[i & 255][2] }) * (0.1f * g_x.tapFeed);      // Havok impulse (a Havok unit is 0.1 m) to kg m/s in the engine's frame
			if (!(len(jr) >= g_x.tapMin) || len(jr) > 500.0f) break;
			const float at[3] = { s.tr[pi * 7], s.tr[pi * 7 + 1], s.tr[pi * 7 + 2] }, J[3] = { jr.x, jr.y, jr.z };
			g_api->nm_agent_apply_impulse(s.agent, pi, at, J); if (!hit) part = pi; hit = true; break;
		}
	}
	if (!hit && g_x.shotReact) {                                                                  // no impulse seen: the damage hook still knows the actor was hit again
		const LONG dn = g_dmgN;
		for (LONG i = dn - 1; i >= 0 && i >= dn - 64; i--) if ((uint32_t)g_dmgActor[i & 63] == s.actor) {
			const DWORD tk = (DWORD)g_dmgTick[i & 63];
			if (tk > s.dmgSeen && tk > s.startTick + 200 && now - tk < 300) {
				s.dmgSeen = tk; hit = true; via = "damage";
				float ap[3], vp[3];
				if (AttackerPos(s.actor, ap) && Rd(s.actor + 0x30, vp, 12)) {
					const float dx = vp[0] - ap[0], dy = vp[1] - ap[1], l = std::sqrt(dx * dx + dy * dy);
					if (l > 1.0f) { const V3 rd = mulMTV(s.rootW.R, V3{ dx / l, dy / l, 0.0f }); const float rl = len(rd); if (rl > 0.01f) { const float at[3] = { s.tr[70], s.tr[71], s.tr[72] }, J[3] = { rd.x / rl * g_x.shotPush, rd.y / rl * g_x.shotPush, rd.z / rl * g_x.shotPush }; g_api->nm_agent_apply_push(s.agent, at, J); } }
				}
			}
			break;
		}
	}
	if (hit) { const bool fresh = s.rt - s.lastImpT > 0.06f; s.lastImpT = s.rt; if (fresh) { if (!std::strcmp(via, "damage")) { static const int some[5] = { 10, 9, 14, 18, 8 }; part = some[std::min(4, (int)(Rnd01() * 5))]; } ShotEvent(s, via, part); } }   // which part a hit without an impulse struck is not known

}


// The simulation is moved to where the game's bodies really are (they were held back by geometry the simulation does not know), keeping a part of its speed.
static void ResyncAgent(Session& s) {
	V3 p[21]; Q q[21]; if (!CapturePose(s, p, q)) return;
	float st[21 * 13];
	for (int i = 0; i < 21; i++) {
		float v[3] = { 0, 0, 0 }, w[3] = { 0, 0, 0 }; g_api->nm_agent_get_part_velocity(s.agent, i, v, w);
		float* o = st + i * 13; o[0] = p[i].x; o[1] = p[i].y; o[2] = p[i].z; o[3] = q[i].x; o[4] = q[i].y; o[5] = q[i].z; o[6] = q[i].w;
		for (int k = 0; k < 3; k++) { o[7 + k] = v[k] * g_x.resyncKeep; o[10 + k] = w[k] * g_x.resyncKeep; }
	}
	Relocate(s, st);
}
// Ground following: a fresh mesh around the body, sampled a few rays a frame, then swapped in for the world (the engine's world is just the collision data passed to each step).
static void FinishGround(Session& s) {
	GroundGrid* g = s.gnext; s.gnext = nullptr; if (!g) return;
	if (s.groundFailed) { delete g; return; }
	const int cells = g->count(kCellGround), open = g->count(kCellOpen);
	std::vector<float> pos; std::vector<uint32_t> tri; const GroundResult gr = GroundMesh(*g, g_groundTrusted, pos, tri);
	if (gr.use) {
		NmWorld* w2 = g_api->nm_world_create();
		if (w2 && (tri.empty() || g_api->nm_world_add_mesh(w2, pos.data(), (int)pos.size() / 3, tri.data(), (int)tri.size() / 3, nullptr) == 0)) {
			if (cells >= g->total() * 2 / 5) g_groundTrusted = true;
			AddFloor(w2, g->cx, g->cy, gr.floorZ, g_x.floorHalfMesh);
			NmWorld* old = s.world; s.world = w2; if (old) g_api->nm_world_destroy(old);
			s.gcx = g->cx; s.gcy = g->cy; s.gLow = gr.low; s.gOpen = gr.open; s.nGround++;
			static int said = 0; if (said++ < 20) Log("observe[%u]: ground followed the body: new mesh around (%.1f, %.1f) m, %d of %d cells, %d over a drop, lowest %.2f m, %d triangles", s.id, g->cx, g->cy, cells, g->total(), open, gr.low, (int)tri.size() / 3);
		} else if (w2) g_api->nm_world_destroy(w2);
	} else { s.gLast = s.rt + 0.4f; static int said = 0; if (said++ < 12) Log("observe[%u]: no ground under the body yet (%d of %d cells found, %d open), keeping the old mesh", s.id, cells, g->total(), open); }
	delete g;
}
static void PruneCutOff(Session& s) {
	s.dbodies.erase(std::remove_if(s.dbodies.begin(), s.dbodies.end(), [&](const auto& d) { auto it = s.rotPart.find(d.node); return it != s.rotPart.end() && (s.hiddenMask & (1u << it->second)); }), s.dbodies.end());
}
static bool g_startedNow = false;                             // a ragdoll was started this frame
static bool Step(Session& s) {
	uint32_t vt = 0, rid = 0;
	if (!Rd(s.actor, &vt, 4) || vt != s.vt0 || !Rd(s.actor + 0xC, &rid, 4) || rid != s.refId) { if (s.verbose) Log("observe[%u]: the actor's memory now holds something else, session over", s.id); return false; }
	if (s.knock && ++s.lifeCheck % 4 == 0) {                                                  // a knocked-down actor: hand it back as soon as the game starts getting it up
		uint32_t ls = 0xFFFF; Rd(s.actor + 0x108, &ls, 4);
		if (ls == 1 || ls == 2) { s.knock = false; if (s.verbose) Log("observe[%u]: the knocked-down actor died, carrying on as a death", s.id); }
		else {
			uint32_t pr = 0; uint8_t ks = 0xFF; Rd(s.actor + 0x68, &pr, 4); if (pr) Rd(pr + 0x13C, &ks, 1);
			if (s.unconscious ? ls != s.unconState : (ls != 0 || ks < 1 || ks > 4)) { s.endWhy = "the game getting the knocked-down actor up"; Log("observe[%u]: knockdown over (knock state %d, life state %u), the game takes the body back", s.id, (int)(signed char)ks, ls); if (s.mode == 1) StopDrive(s); return false; }
		}
	}
	if (!s.knock && ++s.lifeCheck % 15 == 0 && g_requireDead) {                              // revived, reloaded or replaced by a living actor: stop touching it
		uint32_t ls = 0xFFFF; Rd(s.actor + 0x108, &ls, 4);
		if (ls != 1 && ls != 2) { if (s.verbose) Log("observe[%u]: actor is no longer dying or dead (life state %u), session over", s.id, ls); return false; }
	}
	if (ActorRoot(s.actor) != s.root) { uint32_t fl = 0; Rd(s.actor + 8, &fl, 4); s.endWhy = (fl & 0x820) ? "the game or another mod's script removing the actor" : "its 3D being unloaded"; if (s.verbose) Log("observe[%u]: actor or its 3D is gone, session over", s.id); return false; }
	if (s.mode != 1 && g_skipDismembered && (s.frame & 3) == 0) { int hid = HiddenLimb(s); if (hid >= 0) { Log("observe[%u]: a limb was cut off ('%s' scaled away), handing the corpse back to the game", s.id, g_rig.part[hid].ref.c_str()); return false; } }
	if (s.frame > 5 && !s.cos.empty()) {                                                      // the game woke one of the bodies we keyframed (grabbing, an impulse): give the corpse back
		LONG w = g_ww; if (w - s.wakeSeen > 32) s.wakeSeen = w - 32;
		for (; s.wakeSeen < w; s.wakeSeen++) { uint32_t co = (uint32_t)g_wake[s.wakeSeen & 31]; for (uint32_t k : s.cos) if (k == co) { Log("observe[%u]: the game switched body %08X to a simulated motion type (grab or impulse), handing the corpse back", s.id, co); return false; } }
	}
	if (!NodesStillValid(s)) { if (s.verbose) Log("observe[%u]: a bone of this actor was replaced or freed (dismemberment or unload), session over", s.id); return false; }
	UseWorld(s);
	if (s.phase == 4) {                                                                      // discovery: raw velocity area of a simulated game body
		s.frame++;
		if (s.frame == 2 || s.frame == 6 || s.frame == 12 || s.frame == 24) {
			auto bones = CollectBones(s.root); auto it = bones.find("Bip01 Pelvis"); uint32_t co = 0, body = 0, hkb = 0;
			if (it != bones.end() && Rd(it->second + 0x1C, &co, 4) && co && Rd(co + 0x10, &body, 4) && body && Rd(body + 8, &hkb, 4) && hkb) {
				float f[48]; if (Rd(hkb + 0x190, f, sizeof f)) { char line[600]; size_t k = 0; for (int i = 0; i < 48 && k + 12 < sizeof line; i++) k += snprintf(line + k, sizeof line - k, "%s%.3f", (i % 4 == 0) ? (i ? " | " : "") : " ", f[i]); Log("probe[%u] after release f%u pelvis hkp %08X +0x190..+0x24F: %s", s.id, s.frame, hkb, line); }
				uint32_t t = 0; Rd(hkb + 0xE8, &t, 4); Log("probe[%u] after release f%u pelvis motion header +0xE8: %08X", s.id, s.frame, t);
			}
		}
		return s.frame < 26;
	}
	if (s.phase == 1) {                                                                      // let the game's own ragdoll run a few frames so its kill impulse shows up as velocity
		V3 p[21]; Q q[21]; LARGE_INTEGER c; QueryPerformanceCounter(&c);
		if (s.ground && !s.ground->done()) GroundWork(*s.ground, 150, GroundRayCb, &s);          // the grid is sampled over the warm-up frames to avoid a hitch
		if (!CapturePose(s, p, q)) return false;
		ProbeBodies(s, p, c);
		if (s.warm == 0 && !s.build) { const float at[3] = { p[0].x, p[0].y, p[0].z }; s.build = BuildBegin(s, at, 0); }
		else if (s.build) BuildWork(*s.build);
		++s.warm; const bool wait = s.warm < 12 && ((s.build && !s.build->ready && s.warm < 8) || g_startedNow);   // up to four frames more for the collision, and one start a frame when several die at once
		if (s.warm < 4 || wait) { memcpy(s.p0, p, sizeof p); memcpy(s.q0, q, sizeof q); s.t0 = c; return true; }
		LARGE_INTEGER f; QueryPerformanceFrequency(&f); float wall = (float)((double)(c.QuadPart - s.t0.QuadPart) / (double)f.QuadPart);
		g_startedNow = true; const double st0 = NowMs(); const bool okStart = StartAgent(s, p, q, c, GameDt(wall)); s.startMs = NowMs() - st0; return okStart;
	}
	if (s.phase == 2) {
		LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f);
		float wall = (float)((double)(c.QuadPart - s.last.QuadPart) / (double)f.QuadPart); s.last = c;
		s.frame++; float wallMs = wall * 1000, dt = GameDt(wall);       // dt is game seconds: scaled by VATS and slow motion
		s.simTime += dt; s.rt += dt;
		uint32_t worstN = 0; V3 worstD{ 0, 0, 0 }; float dev = (s.verbose && (s.frame == 1 || s.frame % 60 == 0)) ? Deviation(s, &worstN, &worstD) : 0;
		if (s.balancing && !s.relaxed) {
			s.balanceT += dt;
			if (s.balanceT >= s.balanceFor || g_api->nm_agent_has_fallen(s.agent)) {
				s.relaxed = true;
				{ static int said = 0; if (said++ < 300) Log("observe[%u]: stood for %.1f of %.1f s (%s; jolted %d times, strength now %.2f, lifted %.1f m/s in all; the pelvis was %.2f m up at the start and is %.2f m up now)", s.id, s.balanceT, s.balanceFor, s.balanceT >= s.balanceFor ? "time was up" : "lost its balance", s.couple.knocks, s.couple.strength, s.couple.helped, s.pelvis0, s.tr[2]); }
				g_api->nm_msg_begin(s.agent, "stayUpright"); g_api->nm_msg_set_bool(s.agent, "start", 0); g_api->nm_msg_send(s.agent, s.world);
				g_api->nm_msg_begin(s.agent, "shotRelax"); g_api->nm_msg_set_float(s.agent, "relaxPeriod", s.headGone ? std::min(0.3f, g_balanceFall) : g_balanceFall);   // no head: the strength goes sooner
				g_api->nm_msg_send(s.agent, s.world);
				const float held = s.kind == 0 && !s.headGone && !s.gutPain ? GrabWall(s) : 0.0f;
				if (s.gutPain) GutPain(s);
				if (s.throes && s.kind == 0 && !s.headGone) Throes(s, held + 0.9f + 0.4f * Rnd01());
				if (s.verbose) Log("observe[%u]: out of strength after %.1f s, going down", s.id, s.balanceT);
			}
		}
		if (s.build) {                                                                                 // outer tiles still coming in, or a new world around a body that has moved on
			BuildWork(*s.build);
			if (s.build->done) {
				if (!s.build->live) {
					if (s.build->ok) { NmWorld* old = s.world; s.world = s.build->w; s.build->live = true; if (old) g_api->nm_world_destroy(old); s.gcx = s.build->job.centre[0]; s.gcy = s.build->job.centre[1]; s.gFrom = s.build->job.centre[2]; s.gLast = s.rt; s.nGround++; }
					else { s.real = false; s.gcx = 1e6f; }                                                 // lost it: go on with the sampled ground
				}
				BuildFree(s.build); s.build = nullptr;
			}
		}
		if (g_x.burn && g_x.burnByFlames && s.kind == 0 && s.frame % 6 == 0 && s.rt < 1.5f && s.balancing && !s.relaxed && !s.knock && !s.headGone && !s.gutPain && s.tlNext >= s.tl.size()) {      // the hit that kills comes before the flames it lights
			const FlameLook fl = LookForFlames(s.actor); if (fl.burning) { Log("observe[%u]: flames on it: %s", s.id, fl.why); StartBurning(s, s.rt, Rnd01()); }
		}
		ProcessHits(s);
		while (s.tlNext < s.tl.size() && s.rt >= s.tl[s.tlNext].t) { DoAct(s, s.tl[s.tlNext].a, s.tl[s.tlNext].v); s.tlNext++; }   // scripted flailing, curling, bracing
		if (s.lodFrame-- <= 0) {                                                                       // step rate by distance to the player, every 20 frames
			s.lodFrame = 20; const float d = DistToPlayer(s.actor); s.lodRate = 0;
			if (g_x.lod && d >= 0) s.lodRate = d < g_x.lodNear ? 0.0f : d < g_x.lodMid ? g_x.lodRateMid : g_x.lodRateFar;
			if (g_x.maxDistance > 0 && d > g_x.maxDistance * 1.3f) { s.endWhy = "being too far from you"; Log("observe[%u]: %.0f units from the player, handing it back to the game", s.id, d); if (s.mode == 1) StopDrive(s); return false; }
		}
		float rate = g_x.simRate > 0 ? g_x.simRate : 120.0f; if (s.lodRate > 0) rate = std::min(rate, s.lodRate);
		if (g_x.frameBudgetMs > 0) rate = std::max(12.0f, rate * g_lodScale);
		s.simAcc += dt; const bool stepNow = (g_x.simRate <= 0 && s.lodRate <= 0 && g_lodScale >= 0.999f) || s.frame <= 2 || s.simAcc >= 1.0f / rate;               // the engine need not run at 144 Hz
		float sdt = dt;
		if (stepNow) { sdt = std::min(s.simAcc, 0.1f); s.simAcc = 0; const double q0 = NowMs(); g_api->nm_agent_step(s.agent, s.world, sdt); if (s.verbose && s.frame <= 2) Log("observe[%u]: engine step on frame %u took %.1f ms", s.id, (unsigned)s.frame, NowMs() - q0); if (s.drown) Buoyancy(s, sdt); if (g_api->nm_agent_get_part_transforms(s.agent, s.tr, 21) < 0) return false; }
		if (s.mode == 1) {
			if ((s.frame & 3) == 0) { const unsigned m = HiddenMask(s) | LimbPartMask(ActorDismemberFlags(s.actor)); if (m & ~s.hiddenMask) { s.hiddenMask |= m; PruneCutOff(s); Log("observe[%u]: part(s) %06X cut off, no longer driven: the game's bodies for them are left alone", s.id, m); } }
			if (s.balancing && !s.headGone && (s.frame & 3) == 0 && (s.hiddenMask & HeadMask())) {
				if (!s.relaxed && g_x.headlessSeconds > 0 && Rnd01() < g_x.headlessChance) { s.headGone = true; s.throes = false; s.gutPain = false; s.balanceFor = std::min(s.balanceFor, s.balanceT + g_x.headlessSeconds * (0.7f + 0.6f * Rnd01())); s.tl.clear(); s.tlNext = 0; Log("observe[%u]: head cut off, stays up for another %.1f s", s.id, s.balanceFor - s.balanceT); } else {   // the head was just shot off: no more balancing
				s.headGone = true; s.gutPain = false; s.balancing = false; s.relaxed = true; s.tl.clear(); s.tlNext = 0;
				const float at[3] = { s.tr[70], s.tr[71], s.tr[72] }, dir[3] = { 0, 0, 0 }; g_api->nm_agent_task_shot(s.agent, s.world, nullptr, 10, at, dir, g_shotHealth);
				Log("observe[%u]: head cut off, collapsing", s.id);
			}
			}
			if (s.balancing && !s.relaxed && !s.legGone && (s.frame & 3) == 0 && (s.hiddenMask & LegMask())) {      // a leg was just cut off: nothing left to stand on
				s.legGone = true; s.gutPain = false; s.balancing = false; s.relaxed = true; s.tl.clear(); s.tlNext = 0;
				g_api->nm_msg_begin(s.agent, "stayUpright"); g_api->nm_msg_set_bool(s.agent, "start", 0); g_api->nm_msg_send(s.agent, s.world);
				g_api->nm_msg_begin(s.agent, "shotRelax"); g_api->nm_msg_set_float(s.agent, "relaxPeriod", 0.2f); g_api->nm_msg_send(s.agent, s.world);
				Log("observe[%u]: a leg was cut off, going down at once", s.id);
			}
			if ((s.frame & 7) == 0) { float c3[3], v3[3]; if (g_api->nm_agent_get_com(s.agent, c3, v3) >= 0) s.peakSpeed = std::max(s.peakSpeed, std::sqrt(v3[0] * v3[0] + v3[1] * v3[1] + v3[2] * v3[2])); }
			if (g_x.groundFollow && s.real) {                                                             // the game's own collision: gathered again once the body has moved on
				if (!s.build && (s.frame & 3) == 0 && s.rt - s.gLast > 0.2f && (std::hypot(s.tr[0] - s.gcx, s.tr[1] - s.gcy) > g_x.realRadius * 0.4f || s.tr[2] < s.gFrom - 2.0f)) {
					float com[3] = { 0, 0, 0 }, cv[3] = { 0, 0, 0 }; g_api->nm_agent_get_com(s.agent, com, cv);
					s.build = BuildBegin(s, s.tr, -cv[2]); if (!s.build) { s.real = false; s.gcx = 1e6f; }
				}
			} else if (g_x.groundFollow && s.meshed && !s.groundFailed && g_groundReady) {                       // keep the ground under the body as it travels (stairs, slopes)
				if (s.gnext) { GroundWork(*s.gnext, 100, GroundRayCb, &s); if (s.gnext->done()) FinishGround(s); }
				else if ((s.frame & 3) == 0 && s.rt - s.gLast > 0.25f) {
					const float px = s.tr[0], py = s.tr[1], pz = s.tr[2], reach = g_groundHalf * g_groundCell, look = 0.4f;
					float com[3] = { 0, 0, 0 }, cv[3] = { 0, 0, 0 }; g_api->nm_agent_get_com(s.agent, com, cv);                    // where the body is heading, not just where it is
					const float qx = px + cv[0] * look, qy = py + cv[1] * look, dx = qx - s.gcx, dy = qy - s.gcy;
					if (std::sqrt(dx * dx + dy * dy) > reach * g_x.groundFollowDist || pz < s.gLow - 0.1f || (s.gOpen && pz < s.gFrom - 2.0f)) {
						float cx = qx, cy = qy; { const float ex = cx - px, ey = cy - py, el = std::sqrt(ex * ex + ey * ey), lim = reach * 0.6f; if (el > lim) { cx = px + ex / el * lim; cy = py + ey / el * lim; } }
						s.gnext = new GroundGrid(); GroundInitFollow(*s.gnext, cx, cy, g_groundCell, g_groundHalf, pz, -cv[2]); s.gFrom = pz; s.gLast = s.rt;   // the surface under the body, not a floor guessed at the body's own height
					}
				}
			}
			if (s.coupled) CoupleBodies(s, dt, stepNow ? sdt : 0.0f); else { PainOldDrive(s, stepNow ? sdt : 0.0f); DriveBodies(s, s.tr, dt); }
			{ static const int spine[3] = { 10, 8, 7 }; if (!s.jitNode) for (int k : spine) { for (auto& d : s.dbodies) if (d.node == s.bone[k]) s.jitNode = d.node; if (s.jitNode) break; } }
			for (auto& d : s.dbodies) if (d.node == s.jitNode) { float c[3], l[3], a[3]; if (!GameGetBodyMotion(d.body, c, l, a)) break; const V3 v = V3{ l[0], l[1], l[2] } * (7.0f * kUnit), da = v - s.jitV; if (s.frame > 5) { s.jitSum += len(da - s.jitA); s.jitN++; } s.jitV = v; s.jitA = da; break; }
			if (s.coupled && s.frame > 10 && s.kind != 3) {                                               // a runaway: the body shoots off (seen once: the player's corpse rising 50 m). Stop it dead and give it back to the game
				float c3[3], v3[3]; const bool got = g_api->nm_agent_get_com(s.agent, c3, v3) >= 0; const float up = got ? v3[2] : 0, sp = got ? std::sqrt(v3[0] * v3[0] + v3[1] * v3[1] + v3[2] * v3[2]) : 0;
				if (s.realFast > 40.0f || up > 8.0f || sp > 30.0f) {
					const float z[3] = { 0, 0, 0 }; for (auto& d : s.dbodies) GameSetBodyVelocity(d.body, z, z);
					s.endWhy = "running away"; Log("observe[%u]: the body is running away (fastest game body %.1f m/s, simulation %.1f m/s, %.1f m/s upwards): stopped and left to the game", s.id, s.realFast, sp, up); Free(&s); return false;
				}
			}
			if (s.coupled) {                                                                              // should not happen: something carried the body off (a teleport)
				if (s.frame > 8 && s.driveErr > 110.0f && s.rt - s.lastResync > 0.5f) { ResyncAgent(s); s.lastResync = s.rt; s.resyncs++; static int said = 0; if (said++ < 12) Log("observe[%u]: the two bodies are %.0f units apart, simulation moved to the game's", s.id, s.driveErr); }
			} else if (g_x.resync && s.frame > 8 && s.letGo >= 1) {                                                               // held back by geometry the simulation does not know: move it to where the bodies are
				const bool high = s.driveErr > g_x.resyncMean || (s.driveMaxErr > g_x.resyncMax && s.driveErr > g_x.resyncMin);
				if (s.driveErr < g_x.resyncMean * 0.6f && s.driveMaxErr < g_x.resyncMax * 0.6f) s.resyncArmed = true;   // the error has to come back down before another resync
				if (high && s.resyncArmed) {
					if (++s.errFrames >= 3 && s.rt - s.lastResync >= g_x.resyncGap) {
						if (s.rt - s.lastResync > 1.5f) s.resyncs = 0;
						ResyncAgent(s); s.errFrames = 0; s.lastResync = s.rt; s.resyncs++; s.resyncArmed = false;
						static int said = 0; if (said++ < 12) Log("observe[%u]: the game's bodies are held back (mean %.0f, worst %.0f units at part %d): simulation moved to where they are (resync %d)", s.id, s.driveErr, s.driveMaxErr, s.driveWorstPart, s.resyncs);
						if (s.resyncs > g_x.resyncGiveUp) { s.endWhy = "being stuck against the world"; Log("observe[%u]: stuck against the world after %d resyncs, leaving the corpse to the game", s.id, s.resyncs); StopDrive(s); Free(&s); return false; }
					}
				} else if (!high) s.errFrames = 0;
			}
			if (s.letGo >= 1 && s.simTime >= g_x.driveGiveUpSeconds && s.driveErr > g_x.driveGiveUpDistance) {                                              // Delirium and the game's bodies have parted ways (blocked, or the bodies are not following): the game carries on alone
				s.endWhy = "the drive giving up"; Log("observe[%u]: the game's bodies are %.0f units from the target after %u frames, leaving the corpse to the game", s.id, s.driveErr, s.frame);
				StopDrive(s); Free(&s); return false;
			}
		} else if (g_drive) Drive(s, s.tr);
		float fastest = s.lastFastest;
		if (stepNow) { fastest = 0;
		for (int i = 0; i < 21; i++) { V3 np{ s.tr[i * 7], s.tr[i * 7 + 1], s.tr[i * 7 + 2] }, op{ s.prev[i * 3], s.prev[i * 3 + 1], s.prev[i * 3 + 2] }; fastest = std::max(fastest, len(np - op) / sdt); s.prev[i * 3] = np.x; s.prev[i * 3 + 1] = np.y; s.prev[i * 3 + 2] = np.z; }
		const bool down = (g_api->nm_agent_has_fallen(s.agent) != 0 || g_api->nm_agent_is_settled(s.agent) != 0) && (!s.balancing || s.relaxed);   // a body that is still balancing (and has not run out of strength) is not at rest, however still it stands
		if (s.simTime >= g_x.restMinSeconds && (fastest < g_restSpeed || (s.coupled && s.realFast < 0.4f)) && down && s.tlNext >= s.tl.size()) s.calmT += sdt; else s.calmT = 0;
		s.errSum += s.driveErr; s.errN++; s.errTop = std::max(s.errTop, s.driveErr);   // calm, fallen, and no flailing still scripted
		s.lastFastest = fastest; }
		if (g_x.detailLog && s.verbose && (s.frame == 1 || s.frame % 60 == 0))
		{ Log("observe[%u] f%03u dt=%.1fms (wall %.1f) pelvis z=%.2f head z=%.2f fastest part %.2f m/s | wrote %u bones + %u below | game moved them %.2f units", s.id, s.frame, dt * 1000, wallMs, s.tr[2], s.tr[12 * 7 + 2], fastest, s.nWritten, s.nPropagated, s.mode == 1 ? s.driveErr : dev);
		  if (s.mode == 1) Log("observe[%u]   body drive: mean distance to the target %.1f units", s.id, s.driveErr);
		  if (dev > 1.0f && s.mode == 0) { std::string nm; NodeName(worstN, nm); Log("observe[%u]   worst bone '%s' off by (%.1f %.1f %.1f)", s.id, nm.c_str(), worstD.x, worstD.y, worstD.z); } }
		const bool agony = s.knock && !s.unconscious && g_x.knockAgony && (s.knockState != 3 || g_x.knockOutAgony);
		if (s.drown ? s.simTime >= g_x.drownSeconds + 6.0f : agony ? s.simTime >= 60.0f : (s.calmT >= g_x.restSeconds || s.simTime >= g_simSeconds || (s.mode == 1 && !s.coupled && s.letGo <= 0))) {
			Free(&s);
			if (s.mode == 1) { s.endWhy = "coming to rest"; StopDrive(s); Log("observe[%u]: at rest after %u frames, the game's bodies carry on from here", s.id, s.frame); return false; }
			if ((g_release || (g_probe && s.id <= 2)) && !s.cos.empty()) {                                    // hand the resting corpse to the game: its bodies become simulated again, so it can be grabbed and dragged like a vanilla one
				int n = 0; g_ours = 1; for (uint32_t co : s.cos) if (GameSetMotionType(co, 1)) n++; g_ours = 0;
				Log("observe[%u]: at rest after %u frames, released %d game bodies back to simulation", s.id, s.frame, n);
				if (g_probe && s.id <= 2) { s.phase = 4; s.frame = 0; return true; }       // keep the session a few frames to watch the now simulated bodies
				return false;
			}
			s.phase = 3; s.hold = 0;
			if (s.verbose) Log("observe[%u]: body at rest after %u frames, now only holding the final pose", s.id, s.frame);
		}
		return true;
	}
	s.hold++;                                                      // phase 3: no simulation; re-assert the pose only if the game moved the bones
	if (Deviation(s) > 0.05f) { if (g_drive) Drive(s, s.tr); s.redrives++; }
	if (s.hold >= (unsigned)(g_holdSeconds * 60)) { if (s.verbose) Log("observe[%u]: hold finished (%u re-writes)", s.id, s.redrives); return false; }
	return true;
}

// ---- where the corpses go: names, and a look at each for 30 s after its session (one was reported to have vanished)
static std::string ActorName(uint32_t actor) {
	uint32_t base = 0, ref = 0, id = 0, np = 0; char n[41] = {}; Rd(actor + 0xC, &ref, 4); if (Rd(actor + 0x20, &base, 4) && base) { Rd(base + 0xC, &id, 4); if (Rd(base + 0xD4, &np, 4) && np > 0x10000) for (int i = 0; i < 40; i++) { char c = 0; if (!Rd(np + i, &c, 1) || !c) break; if ((unsigned char)c < 32 || (unsigned char)c > 126) { n[0] = 0; break; } n[i] = c; } }
	char b[120]; snprintf(b, sizeof b, "%s (ref %08X, base %08X)", n[0] ? n : "no name", ref, id); return b;
}
struct Watched { uint32_t actor, ref, vt, node; float at[3]; DWORD start, next; unsigned id; std::string name; float last[3]; double path; };
static std::vector<Watched> g_watch;
static void WatchAdd(const Session& s) {
	uint32_t ref = 0, vt = 0; WorldXform w; if (s.knock || !s.phase || !Rd(s.actor, &vt, 4) || vt != s.vt0 || !Rd(s.actor + 0xC, &ref, 4) || ref != s.refId || !NodeWorld(s.bone[10], w)) return;
	const float* r = s.rootW.T; const float dx = (w.T[0] - r[0]) * kUnit, dy = (w.T[1] - r[1]) * kUnit, dz = (w.T[2] - r[2]) * kUnit, far_ = std::sqrt(dx * dx + dy * dy);
	if (s.jitN) Log("observe[%u]: trembling: the chest's speed jumped by %.3f m/s a frame on average (%s drive, size %.2f)", s.id, s.jitSum / s.jitN, s.fit ? "one-body, own body" : s.coupled ? "one-body" : "old", s.size);
	Log("observe[%u]: %s: its chest ended %.1f m from where it died, %.1f m above its feet there%s", s.id, ActorName(s.actor).c_str(), far_, dz, far_ > 8.0f || dz < -3.0f || dz > 3.0f ? "  <-- FAR" : "");
	if (g_watch.size() < 40) { const DWORD t = GetTickCount(); g_watch.push_back({ s.actor, ref, vt, s.bone[10], { w.T[0], w.T[1], w.T[2] }, t, t + 1000, s.id, ActorName(s.actor), { w.T[0], w.T[1], w.T[2] }, 0.0 }); }
}
static void WatchTick() {
	const DWORD now = GetTickCount(); static int said = 0;
	for (size_t i = 0; i < g_watch.size();) {
		Watched& a = g_watch[i]; { WorldXform q; uint32_t rf = 0; if (now - a.start < 10000 && Rd(a.actor + 0xC, &rf, 4) && rf == a.ref && NodeWorld(a.node, q)) { const float step = len(V3{ q.T[0] - a.last[0], q.T[1] - a.last[1], q.T[2] - a.last[2] }) * kUnit; if (step < 2.0f) a.path += step; memcpy(a.last, q.T, 12); } }
		if ((int)(now - a.next) < 0) { i++; continue; } a.next = now + 1000;
		uint32_t vt = 0, ref = 0, root = 0, flags = 0, nodeFlags = 0; WorldXform w; const char* why = nullptr; float moved = 0;
		if (!Rd(a.actor, &vt, 4) || vt != a.vt || !Rd(a.actor + 0xC, &ref, 4) || ref != a.ref) why = "the game removed the actor";
		else if (Rd(a.actor + 8, &flags, 4) && (flags & 0x820)) why = (flags & 0x20) ? "the game or another mod's script deleted the actor" : "the game or another mod's script disabled the actor";
		else if (!(root = ActorRoot(a.actor))) why = "its 3D was unloaded";
		else if (Rd(root + 0x30, &nodeFlags, 4) && (nodeFlags & 1)) why = "its 3D was hidden";
		else if (!NodeWorld(a.node, w)) why = "its bones were replaced";
		else { const float d[3] = { w.T[0] - a.at[0], w.T[1] - a.at[1], w.T[2] - a.at[2] }; moved = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * kUnit; if (!(moved < 5.0f)) why = d[2] * kUnit < -3.0f ? "it fell away" : "it moved off"; }
		if (why && said++ < 60) Log("corpse[%u]: %s: %s, %.0f s after it came to rest (%.1f m)", a.id, a.name.c_str(), why, (now - a.start) / 1000.0, moved);
		if ((why || now - a.start > 30000) && a.path > 0.5) { static int said2 = 0; if (said2++ < 40) Log("corpse[%u]: %s: kept moving after it was left to the game: its chest travelled %.2f m in the first 10 s and ended %.2f m away", a.id, a.name.c_str(), a.path, moved); }
		if (why || now - a.start > 30000) { g_watch.erase(g_watch.begin() + i); continue; } i++;
	}
}

static void HurtForget();
void ObserveReset() {
	HurtForget();
	FaceReset();
	g_watch.clear();
	g_pos.clear(); g_gsDirty = true; g_dyingSince.clear(); g_deadSince.clear(); g_recentKnock.clear(); g_refusedLarge.clear();                                          // save load, new game, exit to menu: every actor pointer we hold becomes invalid
	for (Session* s : g_active) { Free(s); delete s; }
	if (!g_active.empty()) Log("observe: game state changed, released %u sessions", (unsigned)g_active.size());
	g_active.clear(); g_recent.clear(); g_qr = g_qw; g_lastQ = 0; g_lastDmgActor = 0;
}

static void PerfLog(const Session& s) {
	if (s.wakes) Log("observe[%u]: the game had put the body to sleep while the simulation still moved: woken %d times", s.id, s.wakes);
	Log("observe[%u]: summary: ended by %s after %.1f s of simulation (%u frames); kill impulse x%.2f, peak speed %.1f m/s, %d resyncs, the two bodies %.1f units apart on average (%.1f at most), %d ground refreshes, %d shots (%d of them reacted to)%s", s.id, s.endWhy ? s.endWhy : "a game state change or reload", s.simTime, s.frame, s.impScale, s.peakSpeed, s.resyncs, s.errN ? s.errSum / s.errN : 0.0, s.errTop, s.nGround, s.hits, s.reacts, s.knock ? (s.unconscious ? ", unconscious" : ", knocked down") : "");
	if (s.couple.shoved) { static int said = 0; if (said++ < 60) Log("observe[%u]: made way for living characters on %d frames", s.id, s.couple.shoved); }
	if (s.rawSet) Log("observe[%u]: the trunk bones' own axes strayed from its joints by up to %.0f (pelvis), %.0f, %.0f, %.0f, %.0f (upper spine) degrees", s.id, s.drift[0], s.drift[1], s.drift[2], s.drift[3], s.drift[4]);
	if (g_x.profile && s.costN) Log("perf[%u]: %u frames, plugin cost avg %.3f ms, max %.2f ms; start-up: Begin %.1f ms, engine %.1f ms", s.id, s.costN, s.costSum / s.costN, s.costMax, s.beginMs, s.startMs);
}
static void PollReloadKey() {
	static bool wasDown = false;
	{ static unsigned n = 0; if (++n % 30 == 0 && g_reloadFn && SettingsChanged()) { g_reloadFn(); return; } }     // saved by the in-game menu or by hand
	if (!g_reloadVk || !g_reloadFn) return;
	DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
	const bool down = pid == GetCurrentProcessId() && (GetAsyncKeyState(g_reloadVk) & 0x8000) != 0;   // only while the game is the front window
	if (down && !wasDown) g_reloadFn();
	wasDown = down;
}


// The game's list of actors it simulates at high detail: ProcessLists (static, 0x11E0E80), its array of actor pointers at +8 with, per detail level,
// the end index at +0x24 (level 0 starts at 0) and the start index of the next level at +0x18.
static int ProcessActors(uint32_t* out, int cap) {
	const uint32_t X = 0x11E0E84; uint32_t arr = 0, c0 = 0, s1 = 0, c1 = 0;
	if (!Rd(X + 4, &arr, 4) || !arr || !Rd(X + 0x20, &c0, 4) || !Rd(X + 0x14, &s1, 4) || !Rd(X + 0x24, &c1, 4)) return 0;
	int n = 0;
	auto take = [&](uint32_t from, uint32_t to) { for (uint32_t i = from; i < to && i < 400 && n < cap; i++) { uint32_t a = 0; if (Rd(arr + i * 4, &a, 4) && a) out[n++] = a; } };
	if (c0 < 400) take(0, c0);
	if (c1 < 400 && s1 <= c1) take(s1, c1);
	return n;
}

// Living actors knocked down (explosion, power attack, push): the process keeps a knock state byte (+0x13C): 1 explode, 3 knocked out. Actors that go down
// unconscious (life state 3) or, being essential, "essential down" (6) are caught when their life state changes. Actors PushActorAway was just called for are looked at
// every frame; the rest of the game's actor list is scanned every few frames.
static void KnockCheck(uint32_t a, std::map<uint32_t, uint32_t>& lastLs) {
	uint32_t vt = 0, ls = 0xFFFF, pr = 0;
	if (!Rd(a, &vt, 4) || (vt != 0x1086A6C && vt != 0x10870AC) || !Rd(a + 0x108, &ls, 4)) return;
	if (ls == 0) g_deadSince.erase(a); else if ((ls == 1 || ls == 2) && !g_deadSince.count(a)) { if (g_deadSince.size() > 2000) g_deadSince.clear(); g_deadSince[a] = GetTickCount(); }
	auto it = lastLs.find(a); const uint32_t prev = it == lastLs.end() ? 0xFFFE : it->second; lastLs[a] = ls;
	if (g_x.deathFallback && (ls == 1 || ls == 2) && prev == 0) g_dyingSince[a] = GetTickCount();
	if (ls == 0) SamplePos(a, GetTickCount());
	for (Session* s : g_active) if (s->actor == a) return;
	if (ls == 3 || ls == 6) { if (g_x.unconscious && prev != 3 && prev != 6 && prev != 0xFFFE) Begin(a, true, 3); return; }      // went down just now (not one found lying there)
	if (ls != 0 || !g_x.knockdown || !Rd(a + 0x68, &pr, 4) || pr < 0x10000) return;
	uint8_t ks = 0; if (!Rd(pr + 0x13C, &ks, 1) || (ks != 1 && ks != 3)) return;
	Begin(a, true, (int)ks);
}
static void KnockWatch() {
	if (!g_x.knockdown && !g_x.unconscious) return;
	static std::map<uint32_t, uint32_t> lastLs; static unsigned tick = 0; static int said = 0;
	if (lastLs.size() > 800) lastLs.clear();
	const DWORD now = GetTickCount();
	for (LONG i = g_pushN > 16 ? g_pushN - 16 : 0; i < g_pushN; i++) if (now - (DWORD)g_pushTick[i & 15] < 3000) KnockCheck((uint32_t)g_pushActor[i & 15], lastLs);
	if (++tick % 6) return;
	for (auto it = g_dyingSince.begin(); it != g_dyingSince.end();) {                               // died with no damage event (console, script, fall, poison): start from the life state
		if (now - it->second < 300) { ++it; continue; }
		const uint32_t a = it->first; it = g_dyingSince.erase(it);
		uint32_t ls = 0xFFFF; bool busy = false; for (Session* s : g_active) if (s->actor == a) busy = true;
		auto rc = g_recent.find(a);
		if (!busy && (rc == g_recent.end() || now - rc->second > 5000) && Rd(a + 0x108, &ls, 4) && (ls == 1 || ls == 2)) { static int said = 0; if (said++ < 8) Log("observe: actor %08X died without a kill burst, starting Delirium from its life state", a); Begin(a, false, 0, true); }
	}
	uint32_t list[256]; const int n = ProcessActors(list, 256);
	if (said < 3 && n > 0) { said++; Log("observe: scanning %d actors from the game's actor list", n); }
	for (int k = 0; k < n; k++) KnockCheck(list[k], lastLs);
}


// The game's own settings (Setting objects: vtable, value at +4, key string at +8), written the way NVSE's SetNumericGameSetting does. The key is checked before anything is written.
static bool ApplyGameSettings() {
	struct G { const char* name; uint32_t addr; float base, last; bool applied; };
	static G g[6] = { { "fExplosionForceMultLinear", 0x11CFF64, 0, 0, false }, { "fExplosionForceMultAngular", 0x11D02EC, 0, 0, false }, { "fGameplayImpulseMultBiped", 0x11D0574, 0, 0, false },
		{ "fBuoyancyMultBody", 0x11D0E64, 0, 0, false }, { "fBuoyancyMultExtremity", 0x11D00CC, 0, 0, false }, { "fZKeyComplexHelperWeightMax", 0x11D037C, 0, 0, false } };
	const float m[6] = { g_x.explosionForce, g_x.explosionForceAngular, g_x.projectileForce, g_x.bodyBuoyancy, g_x.limbBuoyancy, g_x.grabStrength };
	bool ready = true;
	for (int i = 0; i < 6; i++) {
		uint32_t key = 0; char nm[40] = {}; float cur = 0;
		if (!Rd(g[i].addr + 8, &key, 4) || key < 0x10000 || !Rd(key, nm, 39) || strcmp(nm, g[i].name) != 0 || !Rd(g[i].addr + 4, &cur, 4)) { ready = false; continue; }
		if (!g[i].applied || cur != g[i].last) g[i].base = cur;                                    // first time, or another mod changed it: that value is the base
		if (m[i] == 1.0f && !g[i].applied) continue;                                               // never touched, nothing asked for
		const float v = g[i].base * m[i];
		if (v != cur) Wr(g[i].addr + 4, &v, 4);
		if (!g[i].applied || v != g[i].last) Log("game setting %s: %g (as the game loaded it) -> %g", g[i].name, g[i].base, v);
		g[i].last = v; g[i].applied = true;
	}
	return ready;
}

// The player: log what the game does when the player dies, and start Delirium from the life state when no kill burst was seen.
static void PlayerWatch() {
	static uint32_t lastLs = 0xFFFF; static DWORD deathTick = 0; static bool reported = false, forced = false;
	uint32_t pl = 0; if (!Rd(0x011DEA3C, &pl, 4) || !pl) return;
	uint32_t ls = 0xFFFF; if (!Rd(pl + 0x108, &ls, 4)) return;
	const DWORD now = GetTickCount();
	if (ls != lastLs) {
		uint8_t tp = 0; Rd(pl + 0x64A, &tp, 1);
		Log("player: life state %u -> %u (third-person flag %u, player damage hits so far %ld)", lastLs, ls, (unsigned)tp, (long)g_plDmg);
		if ((ls == 1 || ls == 2) && lastLs != 1 && lastLs != 2) { deathTick = now; reported = false; forced = false; }
		if (ls == 0) deathTick = 0;
		lastLs = ls;
	}
	if (!deathTick) return;
	const DWORD dt = now - deathTick;
	if (!forced && g_x.playerDeath && g_x.playerFallback && dt > 300) {
		forced = true;
		if (g_recent.find(pl) == g_recent.end()) { Log("player: no kill burst was seen (a console or script kill?), starting Delirium from the life state"); Begin(pl, false, 0, true); }
	}
	if (!reported && dt > 1500) {
		reported = true;
		std::map<uint32_t, bool> mine; uint32_t root = ActorRoot(pl); int bodies = 0;
		if (root) for (auto& kv : CollectBones(root)) { uint32_t co = 0, vt = 0; if (Rd(kv.second + 0x1C, &co, 4) && co && Rd(co, &vt, 4) && vt == 0x10C53DC) { mine[co] = true; bodies++; } }
		int hit[8] = {}; int others = 0; LONG top = g_mtRingN;
		for (LONG i = top > 128 ? top - 128 : 0; i < top; i++) {
			if (now - (DWORD)g_mtTick[i & 127] > 5000) continue;
			if (mine.count((uint32_t)g_mtPtr[i & 127])) { LONG v = g_mtVal[i & 127]; if (v >= 0 && v < 8) hit[v]++; } else others++;
		}
		Log("player: %d s after dying: root %08X, %d of the player's skeleton nodes carry a collision body; motion-type calls on them in the last 5 s by new type 0..6: %d %d %d %d %d %d %d (other objects: %d); player damage hits %ld",
			(int)(dt / 1000), root, bodies, hit[0], hit[1], hit[2], hit[3], hit[4], hit[5], hit[6], others, (long)g_plDmg);
	}
}
// ---- living NPCs: the upper body flinches from a hit, on top of the animation
struct Flinch { uint32_t actor; DWORD t0; V3 axis; float amp; };
static std::vector<Flinch> g_flinch;
static void FlinchBone(uint32_t n, const float* D) {                      // turn a bone about its own pivot by the world rotation D
	WorldXform l, pw; const uint32_t par = NodeParent(n); if (!par || !NodeLocal(n, l) || !NodeWorld(par, pw)) return;
	float W[9], W2[9]; mulMM(pw.R, l.R, W); mulMM(D, W, W2); mulMTM(pw.R, W2, l.R); NodeWriteLocal(n, l);
}
static void UpdateBelow(uint32_t top) {                                   // world transforms from top down, from the (changed) locals
	WorldXform pw; const uint32_t par = NodeParent(top); if (!par || !NodeWorld(par, pw)) return;
	std::deque<std::pair<uint32_t, WorldXform>> q; q.push_back({ top, pw }); unsigned n = 0;
	while (!q.empty() && n < 400) {
		auto [c, p] = q.front(); q.pop_front(); WorldXform l; if (!NodeLocal(c, l)) continue;
		WorldXform w{}; mulMM(p.R, l.R, w.R); w.S = p.S * l.S; V3 t = mulMV(p.R, V3{ l.T[0], l.T[1], l.T[2] } * p.S); w.T[0] = p.T[0] + t.x; w.T[1] = p.T[1] + t.y; w.T[2] = p.T[2] + t.z;
		if (!NodeWriteWorld(c, w)) continue; n++;
		std::vector<uint32_t> kids; if (NodeIsPlainNode(c) && NodeChildren(c, kids)) for (uint32_t k : kids) q.push_back({ k, w });
	}
}
// A crippled limb: the visible body stumbles with Delirium for a moment, then blends back into the animation.
struct Stagger { Session* s = nullptr; float t = 0, T = 1.5f; int limb = 0; LARGE_INTEGER last{}; };
static std::vector<Stagger> g_stag;
static std::map<uint32_t, std::array<float, 4>> g_limbs;
NVSEConsoleInterface* g_console = nullptr;
struct Crip { int limb; V3 dirW; DWORD t0, wake; bool begun; };
static std::map<uint32_t, Crip> g_crip;                                   // crippled and put down as a ragdoll: wakes up at 'wake'
static bool Unconscious(uint32_t actor, bool on) {
	if (!g_console || !g_console->RunScriptLine) return false; uint32_t id = 0; if (!Rd(actor + 0x0C, &id, 4) || !id) return false;
	char line[64]; sprintf_s(line, "%08X.SetUnconscious %d", id, on ? 1 : 0); return g_console->RunScriptLine(line);
}
static bool StartRagdollStagger(uint32_t actor, int limb, V3 dirW) {
	if (g_crip.count(actor) || (int)g_crip.size() >= 6) return false;
	for (Session* a : g_active) if (a->actor == actor) return false;
	uint32_t vt = 0; if (!Rd(actor, &vt, 4) || vt != 0x1086A6C) return false;
	if (!Unconscious(actor, true)) { static int said = 0; if (said++ < 3) Log("living: could not put actor %08X down (no console interface?)", actor); return false; }
	const DWORD now = GetTickCount(); g_crip[actor] = { limb, dirW, now, now + (DWORD)((g_x.staggerSeconds + g_x.staggerDown) * 1000.0f), false };
	static const char* names[4] = { "left arm", "right arm", "left leg", "right leg" }; static int said = 0; if (g_x.detailLog && said++ < 20) Log("living: actor %08X's %s crippled: ragdoll stagger", actor, names[limb]);
	return true;
}
static bool CripFor(uint32_t actor, int& part, V3& dirW) { auto it = g_crip.find(actor); if (it == g_crip.end()) return false; const int L[4] = { 15, 19, 2, 5 }; part = L[it->second.limb]; dirW = it->second.dirW; return true; }
static void CripTick() {
	const DWORD now = GetTickCount();
	for (auto it = g_crip.begin(); it != g_crip.end();) {
		const uint32_t a = it->first; uint32_t ls = 9; const bool ok = Rd(a + 0x108, &ls, 4);
		if (!ok || ls == 1 || ls == 2 || now - it->second.t0 > 15000) { it = g_crip.erase(it); continue; }            // died meanwhile: the death code has it
		if (ls == 3 && !it->second.begun) { it->second.begun = true; bool busy = false; for (Session* s : g_active) if (s->actor == a) busy = true; if (!busy) Begin(a, true, 3); }
		if ((int)(now - it->second.wake) >= 0) { if (ls == 3) Unconscious(a, false); it = g_crip.erase(it); continue; }
		++it;
	}
}                  // last limb conditions seen: left arm, right arm, left leg, right leg
static bool LimbConditions(uint32_t actor, float out[4]) {
	uint32_t av = actor + 0xA4, vt = 0; if (!Rd(av, &vt, 4) || (vt != 0x10869A4 && vt != 0x1086FE4)) return false;   // ActorValueOwner of a Character or Creature
	typedef float(__thiscall* GetAV)(void*, uint32_t); GetAV f = nullptr; if (!Rd(vt + 12, &f, 4) || !f) return false;
	for (int i = 0; i < 4; i++) out[i] = f((void*)av, 27 + i);                // LeftAttack, RightAttack, LeftMobility, RightMobility condition
	return true;
}
static bool StartStagger(uint32_t actor, int limb, V3 pushW) {
	if ((int)g_stag.size() >= g_x.maxStaggers || !g_rig.ok || !g_api || !g_fit) return false;
	for (auto& g : g_stag) if (g.s->actor == actor) return false;
	for (Session* a : g_active) if (a->actor == actor) return false;
	uint32_t vt = 0; if (!Rd(actor, &vt, 4) || vt != 0x1086A6C) return false;                     // people only for now
	Session* s = new Session(); s->actor = actor; s->root = ActorRoot(actor);
	if (!s->root || !NodeWorld(s->root, s->rootW)) { delete s; return false; }
	auto bones = CollectBones(s->root);
	auto find = [&](const std::string& n) -> uint32_t { auto it = bones.find(n); return it == bones.end() ? 0 : it->second; };
	for (int i = 0; i < 21; i++) { s->bone[i] = find(g_rig.part[i].ref); s->boneA[i] = find(g_rig.part[i].jointA); s->boneB[i] = find(g_rig.part[i].jointB); if (!s->bone[i] || !s->boneA[i] || !s->boneB[i]) { delete s; return false; } }
	for (int i = 0; i < 21; i++) {
		if (!g_rig.part[i].write) continue; uint32_t n = s->bone[i]; if (s->rotPart.count(n)) continue; s->rotPart[n] = i; int pp = i;
		for (int j = 0; j < 21; j++) if (g_rig.part[j].ref == g_rig.part[i].ref && g_rig.part[j].jointA == g_rig.part[j].jointB) { pp = j; break; }
		s->posPart[n] = pp; s->order.push_back(n);
	}
	std::stable_sort(s->order.begin(), s->order.end(), [](uint32_t a, uint32_t b) { return Depth(a) < Depth(b); });
	V3 p[21]; Q q[21]; if (!CapturePose(*s, p, q)) { delete s; return false; }
	s->world = g_api->nm_world_create(); const float floorZ = std::min(p[3].z, p[6].z) - 0.045f; g_api->nm_world_add_floor(s->world, 0, 0, floorZ, 15.0f);
	const float zero[3] = { 0, 0, 0 }; s->agent = g_api->nm_agent_create(g_fit, zero, 0.0f, 0.3f);
	if (!s->agent || !s->world) { Free(s); delete s; return false; }
	g_api->nm_agent_set_mode(s->agent, NM_MODE_LEAD);
	const V3 push = mulMTV(s->rootW.R, pushW); float st[21 * 13], zp[21 * 7];
	const int leg = limb == 2 ? 2 : limb == 3 ? 5 : -1, arm = limb == 0 ? 15 : limb == 1 ? 19 : -1, hitPart = leg >= 0 ? leg : arm;
	for (int i = 0; i < 21; i++) {
		V3 v = push * ((i == hitPart ? 2.5f : 1.0f) * (arm >= 0 ? 2.0f : 1.0f));   /* an arm hit can take a harder shove: it never takes the legs away */ float* o = st + i * 13; const float a[13] = { p[i].x, p[i].y, p[i].z, q[i].x, q[i].y, q[i].z, q[i].w, v.x, v.y, v.z, 0, 0, 0 }; memcpy(o, a, sizeof a);
		float* z = zp + i * 7; z[0] = p[i].x; z[1] = p[i].y; z[2] = p[i].z; z[3] = q[i].x; z[4] = q[i].y; z[5] = q[i].z; z[6] = q[i].w;
	}
	g_api->nm_agent_set_part_states(s->agent, st, 21); g_api->nm_agent_set_zero_pose(s->agent, zp, 21);
	const float pl = len(push); const float at[3] = { p[hitPart].x, p[hitPart].y, p[hitPart].z }, dir[3] = { pl > 0.01f ? push.x / pl : 0, pl > 0.01f ? push.y / pl : 0, 0 };
	g_api->nm_set_task_param("NMShot_Standing", "*", "shotMaxSteps", 6.0f); g_api->nm_set_task_param("NMShot_Standing", "*", "shotLeanAmount", 0.2f); g_api->nm_set_task_param("NMShot_Standing", "*", "shotUprightStiffness", 6.0f);   // a living body keeps its feet (read when the task starts)
	g_api->nm_agent_task_shot(s->agent, s->world, nullptr, hitPart, at, dir, g_balanceHealth);        // stays on its feet: the game decides when it is down, not us
	{ DramaParam dp[16]; const int n = DramaParams(g_x.drama, dp); for (int k = 0; k < n; k++) g_api->nm_set_task_param("NMShot_Standing", "*", dp[k].name, dp[k].value); g_api->nm_set_task_param("NMShot_Standing", "*", "shotMaxSteps", (float)g_balanceSteps); }   // the death reactions' own values back
	g_api->nm_msg_begin(s->agent, "injury"); g_api->nm_msg_set_int(s->agent, "part", hitPart); g_api->nm_msg_set_float(s->agent, "amount", leg >= 0 ? 0.6f : 1.0f); g_api->nm_msg_send(s->agent, s->world);
	Stagger g; g.s = s; g.limb = limb; g.T = std::max(0.6f, g_x.staggerSeconds) * (0.85f + 0.3f * Rnd01()); QueryPerformanceCounter(&g.last); g_stag.push_back(g);
	static const char* names[4] = { "left arm", "right arm", "left leg", "right leg" }; static int said = 0; if (g_x.detailLog && said++ < 20) Log("living: actor %08X's %s crippled: Delirium stagger for %.1f s", actor, names[limb], g.T);
	return true;
}
// A pose onto a living skeleton by turning its bones only: every bone keeps its length and offset from its parent (no stretching), only the topmost one is also moved,
// and everything below is placed again from its parent, the weapon and other attachments included.
static void DriveTurns(Session& s, const float* tr) {
	if (s.order.empty()) return;
	std::map<uint32_t, WorldXform> nw; const uint32_t top = s.order[0];
	for (uint32_t n : s.order) {
		const int rp = s.rotPart[n], pp = s.posPart[n]; const uint32_t par = NodeParent(n); WorldXform pw, l;
		if (!par || !NodeLocal(n, l)) continue;
		auto it = nw.find(par); if (it != nw.end()) pw = it->second; else if (!NodeWorld(par, pw)) continue;
		if (l.S < 0.02f) continue;                                                                   // scaled away (cut off)
		const Q qp = norm(Q{ tr[rp * 7 + 3], tr[rp * 7 + 4], tr[rp * 7 + 5], tr[rp * 7 + 6] });
		float Rb[9], Rw[9]; toMat(norm(mul(qp, g_rig.part[rp].offset)), Rb); mulMM(s.rootW.R, Rb, Rw);
		mulMTM(pw.R, Rw, l.R);
		if (n == top) {                                                                              // the hips also go where the body is
			const float* t = tr + pp * 7; const Q qq = norm(Q{ t[3], t[4], t[5], t[6] }); const V3 joint = V3{ t[0], t[1], t[2] } + rot(qq, g_rig.part[pp].anchor);
			const V3 w = mulMV(s.rootW.R, joint * (s.rootW.S / kUnit)); const V3 d{ s.rootW.T[0] + w.x - pw.T[0], s.rootW.T[1] + w.y - pw.T[1], s.rootW.T[2] + w.z - pw.T[2] };
			const V3 lt = mulMTV(pw.R, d) * (pw.S != 0 ? 1.0f / pw.S : 1.0f); l.T[0] = lt.x; l.T[1] = lt.y; l.T[2] = lt.z;
		}
		if (!NodeWriteLocal(n, l)) continue;
		WorldXform w{}; mulMM(pw.R, l.R, w.R); w.S = pw.S * l.S; const V3 t = mulMV(pw.R, V3{ l.T[0], l.T[1], l.T[2] } * pw.S); w.T[0] = pw.T[0] + t.x; w.T[1] = pw.T[1] + t.y; w.T[2] = pw.T[2] + t.z; nw[n] = w;
	}
	UpdateBelow(top);
}
static bool StepStagger(Stagger& g) {
	Session& s = *g.s; uint32_t ls = 9;
	if (!Rd(s.actor + 0x108, &ls, 4) || ls != 0 || ActorRoot(s.actor) != s.root) return false;                // died (the death code takes over) or unloaded
	LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); const float dt = GameDt((float)((double)(c.QuadPart - g.last.QuadPart) / (double)f.QuadPart)); g.last = c;
	g.t += dt; if (g.t >= g.T) return false;
	V3 pa[21]; Q qa[21]; if (!CapturePose(s, pa, qa)) return false;                                          // this frame's animated pose
	WorldXform rw; if (NodeWorld(s.root, rw)) { const float dx = rw.T[0] - s.rootW.T[0], dy = rw.T[1] - s.rootW.T[1]; if (dx * dx + dy * dy > 60.0f * 60.0f && g.t < g.T - 0.3f) g.t = g.T - 0.3f; }   // it walked off: blend out now
	if (g_api->nm_agent_step(s.agent, s.world, dt) < 0 || g_api->nm_agent_get_part_transforms(s.agent, s.tr, 21) < 0) return false;
	const float in = std::min(1.0f, g.t / 0.08f), out = std::min(1.0f, (g.T - g.t) / 0.35f), w = std::min(in, out) * std::min(in, out) * (3 - 2 * std::min(in, out));
	{ const float dx = s.tr[0] - pa[0].x, dy = s.tr[1] - pa[0].y, d = std::sqrt(dx * dx + dy * dy), lim = 0.45f; if (d > lim) { const float k = (d - lim) / d; for (int i = 0; i < 21; i++) { s.tr[i * 7] -= dx * k; s.tr[i * 7 + 1] -= dy * k; } } }   // the visible body never strays far from where the NPC really is
	float tr[21 * 7];
	for (int i = 0; i < 21; i++) {
		const float* a = s.tr + i * 7; Q qd = norm(Q{ a[3], a[4], a[5], a[6] }); Q qn = qa[i]; if (qd.x * qn.x + qd.y * qn.y + qd.z * qn.z + qd.w * qn.w < 0) qd = { -qd.x, -qd.y, -qd.z, -qd.w };
		const Q qb = norm(Q{ qn.x + (qd.x - qn.x) * w, qn.y + (qd.y - qn.y) * w, qn.z + (qd.z - qn.z) * w, qn.w + (qd.w - qn.w) * w });
		float* o = tr + i * 7; o[0] = pa[i].x + (a[0] - pa[i].x) * w; o[1] = pa[i].y + (a[1] - pa[i].y) * w; o[2] = pa[i].z + (a[2] - pa[i].z) * w; o[3] = qb.x; o[4] = qb.y; o[5] = qb.z; o[6] = qb.w;
	}
	DriveTurns(s, tr);
	return true;
}
// ---- living people who are badly hurt: a hand on the wound and a hunched back, over whatever animation the game plays (the sums are in wounds.h)
struct Hurt {
	uint32_t actor = 0, id = 0, root = 0; DWORD hitT = 0, seenT = 0, healthT = 0, partT = 0; int part = 9, nextPart = -1; float lateral = 0, nextLateral = 0, frac = 1;
	float hand[2] = { 0, 0 }, hunch = 0, clock = 0; bool on = false, together = false; int freeWas = -1;
	struct Was { std::string name; uint32_t node; WorldXform anim, ours; }; std::vector<Was> was;      // the bones we turned: what the animation had, and what we wrote
	std::map<std::string, uint32_t> bones;                                                            // this tick's, empty when not in use
};
static std::vector<Hurt> g_hurt;
static void HurtForget() { g_hurt.clear(); }
static float HealthLeft(uint32_t actor) {                                 // 0 to 1, or -1 when it can't be told
	const uint32_t av = actor + 0xA4; uint32_t vt = 0; if (!Rd(av, &vt, 4) || (vt != 0x10869A4 && vt != 0x1086FE4)) return -1.0f;
	typedef float(__thiscall* GetAV)(void*, uint32_t); GetAV now = nullptr, full = nullptr; if (!Rd(vt + 12, &now, 4) || !Rd(vt + 32, &full, 4) || !now || !full) return -1.0f;      // GetActorValue, GetPermanentActorValue
	const float h = now((void*)av, 16), m = full((void*)av, 16); return std::isfinite(h) && std::isfinite(m) && m >= 1.0f && m < 1e6f && h <= m * 3.0f ? std::max(0.0f, std::min(1.0f, h / m)) : -1.0f;
}
static bool HurtPart(uint32_t actor, int& part, float& lateral) {         // where it was hit: the game's record, else the player's aim
	const uint32_t root = ActorRoot(actor); WorldXform rw; if (!root || !NodeWorld(root, rw) || rw.S < 0.05f) return false; const DWORD now = GetTickCount(); const HitRec hr = RecentHit(actor, now);
	if (hr.flags & 0x2000) { part = 9; lateral = 0; return true; }                                     // a blast: the trunk
	auto bones = CollectBones(root); float pp[21][3]; V3 j[21]; const float k = kUnit / rw.S;
	auto in = [&](const float* w) { return mulMTV(rw.R, V3{ w[0] - rw.T[0], w[1] - rw.T[1], w[2] - rw.T[2] }) * k; };
	for (int i = 0; i < 21; i++) { auto it = bones.find(g_rig.part[i].ref); WorldXform w; if (it == bones.end() || !NodeWorld(it->second, w)) return false; j[i] = in(w.T); }
	for (int i = 0; i < 21; i++) { const bool limb = i == 1 || i == 2 || i == 4 || i == 5 || (i >= 13 && i <= 15) || (i >= 17 && i <= 19); const V3 m = limb ? (j[i] + j[i + 1]) * 0.5f : j[i]; pp[i][0] = m.x; pp[i][1] = m.y; pp[i][2] = m.z; }
	V3 at{ 0, 0, 0 }; bool placed = false; part = -1;
	if (hr.ok) { at = in(hr.at); const float a[3] = { at.x, at.y, at.z }; part = PartOfLocation(hr.loc, a, pp); placed = len(at - j[9]) < 1.5f; }
	if (part < 0) { float ray[6]; if (LastAim(actor, now, ray)) { const V3 o = in(ray), d = mulMTV(rw.R, V3{ ray[3], ray[4], ray[5] }); const float oo[3] = { o.x, o.y, o.z }, dd[3] = { d.x, d.y, d.z }; part = PartOnRay(oo, dd, pp); if (part >= 0) { at = o + d * std::max(0.0f, dot(j[part] - o, d)); placed = true; } } }
	if (part < 0) return false;
	const V3 r = j[18] - j[14]; lateral = placed && len(r) > 0.05f ? std::max(-0.13f, std::min(0.13f, dot(at - j[9], r * (1.0f / len(r))))) : 0.0f; return true;
}
static void HurtHit(uint32_t a, DWORD now) {
	uint32_t vt = 0, id = 0; if (!Rd(a, &vt, 4) || vt != 0x1086A6C || !Rd(a + 0x0C, &id, 4)) return;      // people only
	Hurt* h = nullptr; for (Hurt& x : g_hurt) if (x.actor == a && x.id == id) h = &x;
	if (h && h->hitT == now) return;                                     // more pellets of the same shot
	int part = 9; float lat = 0; const bool known = HurtPart(a, part, lat);
	if (!h) {
		if (g_hurt.size() >= 24) { size_t old = g_hurt.size(); for (size_t i = 0; i < g_hurt.size(); i++) if (g_hurt[i].was.empty() && (old == g_hurt.size() || (int)(g_hurt[old].hitT - g_hurt[i].hitT) > 0)) old = i; if (old == g_hurt.size()) return; g_hurt.erase(g_hurt.begin() + old); }
		g_hurt.emplace_back(); h = &g_hurt.back(); h->actor = a; h->id = id; h->part = part; h->lateral = lat; h->partT = h->seenT = now;
	} else if (known) { if (!h->on) { h->part = part; h->lateral = lat; h->partT = now; h->nextPart = -1; } else if (now - h->partT > 2500 && part != h->part) { h->nextPart = part; h->nextLateral = lat; } }
	h->hitT = now; h->healthT = 0;
}
// Before anything else touches the living: bones that still hold what we wrote get the animation's values back, because the game does not play every bone every frame and our turn must not pile up on itself.
static void HurtUndo() {
	for (Hurt& h : g_hurt) {
		h.bones.clear(); if (h.was.empty()) continue; uint32_t vt = 0, id = 0, ls = 9;
		if (!Rd(h.actor, &vt, 4) || vt != 0x1086A6C || !Rd(h.actor + 0x0C, &id, 4) || id != h.id || !Rd(h.actor + 0x108, &ls, 4) || ls != 0 || ActorRoot(h.actor) != h.root) { h.was.clear(); h.hand[0] = h.hand[1] = h.hunch = 0; continue; }      // died (the ragdoll takes the pose over as it is), or unloaded
		h.bones = CollectBones(h.root);
		for (const Hurt::Was& w : h.was) { auto it = h.bones.find(w.name); WorldXform l; if (it != h.bones.end() && it->second == w.node && NodeLocal(w.node, l) && !memcmp(l.R, w.ours.R, sizeof l.R)) { memcpy(l.R, w.anim.R, sizeof l.R); NodeWriteLocal(w.node, l); } }
		h.was.clear();
	}
}
static bool HurtRead(Hurt& h, WoundSkel& k, uint32_t* node) {
	static const char* const names[W_BONES] = { "Bip01 Spine1", "Bip01 Spine2", "Bip01 Neck1", "Bip01 Head", "Bip01 L Clavicle", "Bip01 L UpperArm", "Bip01 L Forearm", "Bip01 L Hand", "Bip01 R Clavicle", "Bip01 R UpperArm", "Bip01 R Forearm", "Bip01 R Hand" };
	auto find = [&](const char* n) -> uint32_t { auto it = h.bones.find(n); return it == h.bones.end() ? 0 : it->second; };
	auto add = [&](uint32_t n, int par) { if (k.count >= 48) return -1; WorldXform l; if (!NodeLocal(n, l) || l.S < 0.02f) return -1; WoundNode& w = k.n[k.count]; w.par = par; w.l = fromMat(l.R); w.t = { l.T[0], l.T[1], l.T[2] }; w.s = l.S; node[k.count] = n; return k.count++; };
	const uint32_t top = find(names[0]), base = top ? NodeParent(top) : 0; WorldXform bw; if (!base || !NodeWorld(base, bw) || bw.S < 0.02f) return false;
	k.count = 1; node[0] = base; k.n[0].w = fromMat(bw.R); k.n[0].p = { bw.T[0], bw.T[1], bw.T[2] }; k.n[0].ws = bw.S; k.metre = bw.S / kUnit;
	for (int b = 0; b < W_BONES; b++) {
		uint32_t way[16]; int n = 0, par = -1; for (uint32_t x = find(names[b]); x && n < 16; x = NodeParent(x)) { for (int i = 0; i < k.count; i++) if (node[i] == x) par = i; if (par >= 0) break; way[n++] = x; }
		if (par < 0) return false;
		while (n > 0) if ((par = add(way[--n], par)) < 0) return false;
		k.role[b] = par;
	}
	k.update(1);
	WorldXform w; auto at = [&](const char* n, V3& o) { const uint32_t x = find(n); if (!x || !NodeWorld(x, w)) return false; o = { w.T[0], w.T[1], w.T[2] }; return true; };
	if (!at("Bip01 Pelvis", k.pelvis) || !at("Bip01 L Thigh", k.hip[0]) || !at("Bip01 R Thigh", k.hip[1]) || !at("Bip01 L Calf", k.knee[0]) || !at("Bip01 R Calf", k.knee[1])) return false;
	for (int s = 0; s < 2; s++) {                                         // the hand's own directions, from where its fingers start; without them the wrist keeps the animation's bend
		std::vector<uint32_t> kids; if (!NodeChildren(node[k.role[s ? W_RHAND : W_LHAND]], kids)) continue; V3 f{ 0, 0, 0 }, t{ 0, 0, 0 }; bool thumb = false; int nf = 0; std::string low; V3 lowAt{ 0, 0, 0 };
		for (uint32_t c : kids) { std::string n; WorldXform l; if (!NodeName(c, n) || !NodeLocal(c, l)) continue; const V3 o{ l.T[0], l.T[1], l.T[2] }; if (n.find("Thumb") != std::string::npos) { t = o; thumb = true; } else if (n.find("Finger") != std::string::npos) { f = f + o; nf++; if (low.empty() || n < low) { low = n; lowAt = o; } } }
		if (!thumb && nf > 1) { t = lowAt; f = f - lowAt; nf--; thumb = true; }
		if (!thumb || !nf || len(f) < 0.01f) continue;
		k.finger[s] = wnorm(f); const V3 side = wflat(t, k.finger[s]); if (len(side) < 0.01f) continue; k.thumbSide[s] = wnorm(side); k.fingers[s] = true;
	}
	return true;
}
static void HurtTick(float dt) {
	const DWORD now = GetTickCount(); int running = 0;
	for (size_t i = 0; i < g_hurt.size();) {
		Hurt& h = g_hurt[i]; uint32_t vt = 0, id = 0, ls = 9; const float d = DistToPlayer(h.actor);
		if (!Rd(h.actor, &vt, 4) || vt != 0x1086A6C || !Rd(h.actor + 0x0C, &id, 4) || id != h.id || !Rd(h.actor + 0x108, &ls, 4) || (ls != 0 && ls != 3)) { g_hurt.erase(g_hurt.begin() + i); continue; }
		i++;
		if (now - h.healthT > 300) {
			h.healthT = now; h.frac = HealthLeft(h.actor); const bool was = h.on;
			h.on = h.frac > 0 && h.frac < g_x.holdHealth + (h.on ? 0.08f : 0.0f);
			if (h.on && !was) { HitData w; uint8_t out = 0; uint32_t idle = 0; const uint32_t p = ActorProcess(h.actor); const bool has = HeldWeapon(h.actor, w); if (p) { Rd(p + 0x135, &out, 1); Rd(p + 0x10C, &idle, 4); } static int said = 0; if (g_x.detailLog && said++ < 60) Log("living: actor %08X is badly hurt (health %.0f%%), wound in the %s, weapon type %d, %s, idle %d", h.id, h.frac * 100, PartName(h.part), has ? w.type : -1, out ? "out" : "away", idle != 0); }
		}
		int level = 9; uint32_t p = ActorProcess(h.actor); if (p) Rd(p + 0x28, &level, 4);
		bool busy = ls != 0 || level != 0 || !Upright(h.actor) || g_crip.count(h.actor); for (auto& g : g_stag) if (g.s->actor == h.actor) busy = true; for (Session* s : g_active) if (s->actor == h.actor) busy = true;
		if (busy) { h.hand[0] = h.hand[1] = h.hunch = 0; continue; }                                       // on the floor or far off: nothing of ours is on it
		const bool want = h.on && d >= 0 && (g_x.flinchRange <= 0 || d < g_x.flinchRange) && running < 8;
		if (!want && h.hunch <= 0 && h.hand[0] <= 0 && h.hand[1] <= 0) continue;
		running++; h.clock += dt;
		const uint32_t root = ActorRoot(h.actor); if (!root) continue; if (h.bones.empty() || root != h.root) { h.root = root; h.bones = CollectBones(root); }
		WoundSkel k; uint32_t node[48]; if (!HurtRead(h, k, node)) { static int said = 0; if (said++ < 5) Log("living: actor %08X has an unusual skeleton, left alone", h.id); g_hurt.erase(g_hurt.begin() + --i); continue; }
		HitData w; uint8_t out = 0, armour = 0; int16_t action = -1; const bool has = HeldWeapon(h.actor, w); Rd(p + 0x135, &out, 1); Rd(p + 0x128, &armour, 1); Rd(p + 0x2EC, &action, 2);
		const float apart = len(k.at(W_LHAND) - k.at(W_RHAND)) / k.metre; h.together = apart < (h.together ? 0.27f : 0.21f);
		int free = want && h.nextPart < 0 && !armour ? FreeHands(has ? w.type : -1, out != 0, action, h.together) : 0;       // power armour is too bulky to reach across
		if (free) free = HandsFor(h.part, h.lateral, free);
		if (free != h.freeWas) { static int said = 0; if (g_x.detailLog && said++ < 120) Log("living: actor %08X %s (weapon type %d %s, action %d, hands %.2f m apart)", h.id, free == 0 ? "has no hand for the wound" : free == 1 ? "holds the wound with the left hand" : free == 2 ? "holds the wound with the right hand" : "holds the wound with both hands", has ? w.type : -1, out ? "out" : "away", action, apart); h.freeWas = free; }
		for (int s = 0; s < 2; s++) h.hand[s] = std::max(0.0f, std::min(1.0f, h.hand[s] + (free >> s & 1 ? dt / 0.45f : -dt / 0.25f)));
		if (h.nextPart >= 0 && h.hand[0] <= 0 && h.hand[1] <= 0) { h.part = h.nextPart; h.lateral = h.nextLateral; h.nextPart = -1; h.partT = now; }
		h.hunch = std::max(0.0f, std::min(1.0f, h.hunch + (want ? dt / 0.8f : -dt / 0.6f)));
		const float bad = g_x.holdHealth > 0 ? std::max(0.0f, std::min(1.0f, 1.0f - h.frac / g_x.holdHealth)) : 0;
		WoundPlan pl; pl.part = h.part; pl.lateral = h.lateral; pl.level = out != 0; pl.hand[0] = wsteps(0, 1, h.hand[0]); pl.hand[1] = wsteps(0, 1, h.hand[1]);
		pl.hunch = wsteps(0, 1, h.hunch) * (g_x.hunchDegrees * (0.65f + 0.35f * bad) + 1.5f * std::sin(h.clock * 2.6f));       // the worse, the deeper; and it breathes
		HurtPose(k, pl); bool sane = true; for (int n = 1; n < k.count; n++) if (!std::isfinite(k.n[n].l.x + k.n[n].l.y + k.n[n].l.z + k.n[n].l.w)) sane = false; if (!sane) continue;
		for (int n = 1; n < k.count; n++) if (k.n[n].moved) { Hurt::Was x; x.node = node[n]; if (!NodeName(x.node, x.name) || !NodeLocal(x.node, x.anim)) continue; x.ours = x.anim; toMat(k.n[n].l, x.ours.R); if (NodeWriteLocal(x.node, x.ours)) h.was.push_back(x); }
		if (!h.was.empty()) UpdateBelow(node[k.role[W_SPINE1]]);
	}
}
static void LivingTick() {
	HurtUndo();
	static LONG seen = 0; const LONG top = g_dmgN; const DWORD now = GetTickCount(); uint32_t pl = 0; Rd(0x011DEA3C, &pl, 4);
	if (top - seen > 64) seen = top - 64;
	for (; seen < top; seen++) {
		const uint32_t a = (uint32_t)g_dmgActor[seen & 63]; uint32_t ls = 9; if (!a || a == pl || !Rd(a + 0x108, &ls, 4) || ls != 0) continue;
		if (g_x.flinchRange > 0) { const float d = DistToPlayer(a); if (d < 0 || d > g_x.flinchRange) continue; }
		if (g_x.holdWound) HurtHit(a, now);
		float ap[3], vp[3]; if (!AttackerPos(a, ap) || !Rd(a + 0x30, vp, 12)) continue;
		V3 dir{ vp[0] - ap[0], vp[1] - ap[1], 0 }; const float l = len(dir); if (l < 1.0f) continue; dir = dir * (1.0f / l);
		if (g_x.crippleStagger) { float c[4]; if (LimbConditions(a, c)) { auto it = g_limbs.find(a); int hit = -1; if (it != g_limbs.end()) for (int k = 0; k < 4; k++) if (it->second[k] > 0 && c[k] <= 0) hit = k; if (g_limbs.size() > 300) g_limbs.clear(); g_limbs[a] = { c[0], c[1], c[2], c[3] }; if (hit >= 0 && (g_x.staggerOverlay ? StartStagger(a, hit, dir * g_x.staggerPush) : StartRagdollStagger(a, hit, dir))) continue; } }
		bool busy = false; for (auto& g : g_stag) if (g.s->actor == a) busy = true; if (busy) continue;
		if (!g_x.flinch) continue;
		const V3 axis = cross(V3{ 0, 0, 1 }, dir);                                // bends away from the shooter
		const float amp = g_x.flinchDegrees * 0.01745f * (0.75f + 0.5f * Rnd01());
		bool found = false; for (auto& f : g_flinch) if (f.actor == a) { f.t0 = now; f.axis = axis; f.amp = std::min(f.amp * 0.5f + amp, amp * 1.6f); found = true; }
		if (!found && g_flinch.size() < 12) g_flinch.push_back({ a, now, axis, amp });
		static int said = 0; if (g_x.detailLog && said++ < 20) Log("living: actor %08X hit, flinching %.0f degrees away from the shooter", a, amp * 57.3f);
	}
	CripTick();
	for (size_t i = 0; i < g_stag.size();) { if (StepStagger(g_stag[i])) { i++; continue; } Free(g_stag[i].s); delete g_stag[i].s; g_stag.erase(g_stag.begin() + i); }
	for (size_t i = 0; i < g_flinch.size();) {
		Flinch& f = g_flinch[i]; const float t = (now - f.t0) * 0.001f, T = std::max(0.2f, g_x.flinchSeconds);
		uint32_t ls = 9; if (t > T * 1.5f || !Rd(f.actor + 0x108, &ls, 4) || ls != 0) { g_flinch.erase(g_flinch.begin() + i); continue; }
		const float w = 6.2832f * 1.3f / T, k = std::exp(-4.0f * t / T) * std::sin(w * t);   // a quick kick out, then a damped swing back
		const uint32_t root = ActorRoot(f.actor); if (!root) { i++; continue; }
		auto bones = CollectBones(root); const char* names[3] = { "Bip01 Spine1", "Bip01 Spine2", "Bip01 Neck1" }; const float share[3] = { 0.35f, 0.4f, 0.25f }; uint32_t first = 0;
		for (int b = 0; b < 3; b++) {
			auto it = bones.find(names[b]); if (it == bones.end()) continue; if (!first) first = it->second;
			const float ang = f.amp * k * share[b], s = std::sin(ang * 0.5f); float D[9]; toMat(Q{ f.axis.x * s, f.axis.y * s, f.axis.z * s, std::cos(ang * 0.5f) }, D); FlinchBone(it->second, D);
		}
		if (first) UpdateBelow(first);
		i++;
	}
	if (!g_x.holdWound) { g_hurt.clear(); return; }                          // switched off: what we wrote was taken back above
	static double prev = 0; const double n0 = NowMs(); const float wall = prev > 0 ? (float)std::min(0.1, (n0 - prev) / 1000.0) : 0.016f; prev = n0; HurtTick(GameDt(wall));
}
static void FeedFace(const Session& s) {                          // what the face should show, from what the body is doing
	if (s.phase != 2 || s.knock || s.creature) return; if (s.headGone) { FaceDrop(s.actor); return; }
	FaceIn f; f.t = s.rt; f.out = s.kind == 0 && (s.woundPart == 11 || s.woundPart == 12); f.gape = s.kind == 1 || s.kind == 4 || s.kind == 5;
	const bool up = s.balancing && !s.relaxed, script = s.tlNext < s.tl.size();
	f.pain = up || s.rt < 0.6f ? 1.0f : script ? 0.8f : std::max(0.0f, 0.8f - s.calmT * 1.6f - std::max(0.0f, s.rt - s.balanceT - 1.0f) * 0.3f);      // fighting, writhing on the floor, or nothing left to come
	if (s.gutPain && ClutchNow(s) > 0) { f.cramp = up ? 0.6f : 1.0f; f.pain = std::max(f.pain, 0.85f); }
	FaceFeed(s.actor, f);
}
void ObserveTick() {
	if (!g_enabled) return;
	{ static bool done = false; if (!done) { done = true; const bool a = ProbeAddLate("HitRecord_High", 0x01087864, 477), b = ProbeAddLate("HitRecord_MiddleHigh", 0x0108904C, 477); Log("hit record hooks: %s", a && b ? "placed" : "NOT placed, hit locations are guessed"); } }
	const double t0 = NowMs();
	{ static double last = 0; if (last > 0) { const double d = t0 - last; if (d > 0.1 && d < 1000.0) { const float inst = (float)(1000.0 / d); g_fps = g_fps <= 0 ? inst : g_fps * 0.97f + inst * 0.03f; } } last = t0; }
	{   // Profile=1: is it Delirium that costs the frames? The frame time while ragdolls run, next to the frame time just before.
		static double last = 0, before = 0, sum = 0, plug = 0; static unsigned n = 0, peak = 0; static int said = 0; const double d = last > 0 ? t0 - last : 0; last = t0;
		if (g_x.profile && d > 0.5 && d < 250.0) {
			if (!g_active.empty()) { sum += d; plug += g_frameMs; n++; peak = std::max(peak, (unsigned)g_active.size()); }
			else {
				if (n >= 20 && said++ < 60) Log("perf: %.1f ms a frame (%.0f fps) while up to %u ragdoll(s) ran, %.1f ms (%.0f fps) just before; the plugin itself took %.2f ms a frame", sum / n, 1000.0 * n / sum, peak, before, before > 0 ? 1000.0 / before : 0.0, plug / n);
				if (n) { sum = plug = 0; n = peak = 0; }
				before = before <= 0 ? d : before * 0.98 + d * 0.02;
			}
		}
	}
	PollReloadKey();
	if (g_x.flinch || g_x.crippleStagger || g_x.holdWound || !g_hurt.empty()) LivingTick();
	if (g_x.playerDeath) PlayerWatch();
	KnockWatch(); WatchTick();
	while (g_qr != g_qw) { uint32_t a = (uint32_t)g_q[g_qr & 15]; g_qr++; Begin(a); }
	static bool compat = false; if (!compat) { compat = true; if (GetModuleHandleA("InvoluntaryDischargeNVSE.dll")) Log("compat: Involuntary Discharge is loaded: its patches (Actor::Kill, DamageEquipment) do not overlap our hooks, and the recoil it applies to a body is fed into the Delirium simulation (TapImpulses=1)"); }
	{ static unsigned pst = 0; uint32_t pl = 0, pls = 1; if (++pst % 3 == 0 && Rd(0x011DEA3C, &pl, 4) && pl && Rd(pl + 0x108, &pls, 4) && pls == 0) SamplePos(pl, GetTickCount()); if (g_pos.size() > 800) g_pos.clear(); }
	static unsigned gsTick = 0; if (g_gsDirty && ++gsTick % 30 == 0) { if (ApplyGameSettings()) g_gsDirty = false; }
	g_frameMs = 0; g_driven = 0; g_startedNow = false; g_buildLeft = g_x.buildMs; for (Session* a : g_active) if (a->mode == 1 && !a->dbodies.empty()) g_driven++;
	{ static double prev = 0; const double n0 = NowMs(); const float wall = prev > 0 ? (float)std::min(0.1, (n0 - prev) / 1000.0) : 0.016f; prev = n0; PassersTick(GameDt(wall)); g_frameMs += NowMs() - n0; }
	for (size_t i = 0; i < g_active.size();) {
		const bool starting = g_active[i]->phase == 1; const double s0 = NowMs(); g_buildSpent = 0; const bool keep = Step(*g_active[i]); if (keep) FeedFace(*g_active[i]); const double c = NowMs() - s0;
		if (!starting) g_frameMs += c - g_buildSpent; g_active[i]->costSum += c; g_active[i]->costMax = std::max(g_active[i]->costMax, c); g_active[i]->costN++;
		if (keep) { i++; continue; }
		PerfLog(*g_active[i]); WatchAdd(*g_active[i]); Free(g_active[i]); delete g_active[i]; g_active.erase(g_active.begin() + i);
	}
	{ static double prev = 0; const double n0 = NowMs(), wall = prev > 0 ? std::min(0.05, (n0 - prev) / 1000.0) : 0.016; prev = n0;       // the faces go on for a moment after the bodies are let go of
	  if (FaceCount()) { static double sum = 0, top = 0; static unsigned n = 0; static int said = 0; FaceTick(GameDt((float)wall)); const double c = NowMs() - n0; sum += c; top = std::max(top, c); if (++n == 1200 && said++ < 10) { Log("perf: faces cost the plugin %.3f ms a frame on average, %.2f ms at most (what the game takes to redraw them is not in this)", sum / n, top); n = 0; sum = top = 0; } } }
	if (g_x.frameBudgetMs > 0) {                                                                   // over budget: step slower, back up when there is room again
		if (g_active.empty()) g_lodScale = 1.0f;
		static double avg = 0; avg += (g_frameMs - avg) * 0.1;
		if (g_active.empty()) avg = 0;
		else if (avg > g_x.frameBudgetMs) g_lodScale = std::max(0.25f, g_lodScale * 0.95f);
		else g_lodScale = std::min(1.0f, g_lodScale * 1.02f);
	}
}
