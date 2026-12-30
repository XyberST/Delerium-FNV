// The settings files (src/settings.cpp), without the game. Not part of the plugin.
// g++ -std=c++17 -Isrc tools/settings_test.cpp src/settings.cpp -o st && ./st <empty folder>
// Also checked: every line of the menu (data_mcm/DeliriumFNV.json) against src/settings.inc, by running tools/make_mcm.py and seeing no difference in git.
#include "settings.h"
#include "log.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
static int bad; static std::string last;
void Log(const char* f, ...) { char b[1200]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); last = b; printf("     log: %s\n", b); }
static void Put(const std::string& p, const std::string& t) { std::ofstream(p, std::ios::binary) << t; }
static std::string Get(const std::string& p) { std::stringstream s; s << std::ifstream(p, std::ios::binary).rdbuf(); return s.str(); }
static void Is(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static float F(const char* s, const char* k, const char* d) { char b[32]; IniStr(s, k, d, b, sizeof b); return (float)atof(b); }
static std::string Swap(std::string t, const std::string& a, const std::string& b) { const size_t i = t.find(a); if (i == std::string::npos) { Is(false, a.c_str()); return t; } return t.replace(i, a.size(), b); }
int main(int, char** v) {
	const std::string d = std::string(v[1]) + "/", u = d + "user.ini", a = d + "advanced.ini", o = d + "old.ini";
	remove(u.c_str()); remove(o.c_str()); Put(a, "[Drive]\r\nPush=18\r\n[General]\r\nReloadKey=0x79\r\n[Reactions]\r\nFireWeapons=\r\n");
	SettingsInit(u, a, o);
	Is(F("General", "BalanceSeconds", "9") == 1.6f && F("Drive", "Push", "0") == 18 && F("Drive", "Nothing", "7") == 7 && IniInt("general", "enabled", 0) == 1, "first start: menu defaults, the advanced file, the code's own default, any case");
	{ char b[8] = "x"; IniStr("Reactions", "FireWeapons", "none", b, sizeof b); Is(b[0] == 0, "a key without a value stays empty"); IniStr("General", "ReloadKey", "0", b, sizeof b); Is(strtoul(b, nullptr, 0) == 0x79, "a hex value"); }
	const std::string first = Get(u); Is(first.find("[General]\r\n; ") != std::string::npos && first.find("\r\nBalanceSeconds=1.6\r\n") != std::string::npos, "the file was made, with comments");
	SettingsInit(u, a, o); Is(Get(u) == first, "second start: the file is not touched"); Is(!SettingsChanged() && !SettingsChanged(), "nothing changed");
	// the way MCM Extender leaves it: whole numbers as integers, others with more digits
	Put(u, Swap(Swap(first, "BalanceSeconds=1.6", "BalanceSeconds = 2.500000"), "MakeWay=1", "MakeWay = 0"));
	Is(!SettingsChanged() && SettingsChanged() && !SettingsChanged(), "a save is noticed once, after it has settled"); SettingsRead();
	Is(F("General", "BalanceSeconds", "0") == 2.5f && IniInt("Drive", "MakeWay", 1) == 0 && last.find("2 of the menu") != std::string::npos, "the new values count");
	Put(u, "\xEF\xBB\xBF; mine\r\n[Drive]\r\nHoldUp=1.2\r\nPush=30\r\n\r\n[Mine]\r\nx=1\r\n"); SettingsInit(u, a, o); const std::string t = Get(u);
	Is(F("Drive", "HoldUp", "0") == 1.2f && F("Drive", "Push", "0") == 30 && F("Drive", "MakeWay", "0") == 1 && t.find("; mine") != std::string::npos && t.find("[Mine]\r\nx=1") != std::string::npos, "an older file: missing settings are added, the rest stays; an advanced setting may be written here too");
	Is(t.find("[Drive]") == t.rfind("[Drive]") && t.find("MakeWay=1") < t.find("[Mine]"), "added in its own section");
	remove(u.c_str()); Put(o, "[General]\nBalanceSeconds=3.1\nMaxActors=6\n[Face]\nStrength=\n"); SettingsInit(u, a, o);
	Is(F("General", "BalanceSeconds", "0") == 3.1f && IniInt("General", "MaxActors", 0) == 6 && F("Face", "Strength", "0") == 1, "values from the ini of v0.56 are taken over");
	SettingsInit(d + "no/such/folder/user.ini", a, o); Is(F("General", "BalanceSeconds", "0") == 1.6f && !SettingsChanged(), "a folder that cannot be written: the defaults");
	printf("%d failed\n", bad); return bad != 0;
}
