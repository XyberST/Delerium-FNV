#include "settings.h"
#include "log.h"
#include <sys/stat.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

struct MenuSetting { const char *sec, *key, *def, *note; };
static const MenuSetting kMenu[] = {
#include "settings.inc"
};
typedef std::map<std::string, std::string> Values;
static std::string g_user, g_advanced; static Values g_u, g_a, g_d;

static std::string Trim(const std::string& s) { size_t a = 0, b = s.size(); while (a < b && isspace((unsigned char)s[a])) a++; while (b > a && isspace((unsigned char)s[b - 1])) b--; return s.substr(a, b - a); }
static std::string Id(const std::string& sec, const std::string& key) { std::string s = sec + "\n" + key; for (char& c : s) c = (char)tolower((unsigned char)c); return s; }
static bool ReadLines(const std::string& path, std::vector<std::string>& out) {
	out.clear(); FILE* f = path.empty() ? nullptr : fopen(path.c_str(), "rb"); if (!f) return false;
	std::string all; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0 && all.size() < (1u << 20)) all.append(b, n); fclose(f);
	if (all.compare(0, 3, "\xEF\xBB\xBF") == 0) all.erase(0, 3);
	for (size_t i = 0; i < all.size();) { size_t e = all.find('\n', i); if (e == std::string::npos) e = all.size(); std::string l = all.substr(i, e - i); if (!l.empty() && l.back() == '\r') l.pop_back(); out.push_back(l); i = e + 1; }
	return true;
}
static bool ReadValues(const std::string& path, Values& out) {
	out.clear(); std::vector<std::string> lines; if (!ReadLines(path, lines)) return false; std::string sec;
	for (const std::string& raw : lines) {
		const std::string l = Trim(raw); if (l.empty() || l[0] == ';' || l[0] == '#') continue;
		if (l[0] == '[') { const size_t e = l.find(']'); sec = Trim(l.substr(1, e == std::string::npos ? e : e - 1)); continue; }
		const size_t q = l.find('='); if (q == std::string::npos) continue;
		std::string v = Trim(l.substr(q + 1)); if (v.size() > 1 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
		out.insert({ Id(sec, Trim(l.substr(0, q))), v });                 // the first of two equal keys counts, as Windows has it
	}
	return true;
}
static const std::string* Find(const std::string& id) { for (const Values* v : { &g_u, &g_a, &g_d }) { auto it = v->find(id); if (it != v->end()) return &it->second; } return nullptr; }
int IniInt(const char* sec, const char* key, int def) { const std::string* v = Find(Id(sec, key)); return v ? atoi(v->c_str()) : def; }
void IniStr(const char* sec, const char* key, const char* def, char* out, unsigned long size) { const std::string* v = Find(Id(sec, key)); if (size) snprintf(out, size, "%s", v ? v->c_str() : def); }

void SettingsRead() {
	Values u; if (ReadValues(g_user, u)) g_u = u;                           // locked for a moment: keep what we have
	ReadValues(g_advanced, g_a); std::string diff; int n = 0;
	for (const MenuSetting& m : kMenu) { auto it = g_u.find(Id(m.sec, m.key)); if (it != g_u.end() && atof(it->second.c_str()) != atof(m.def)) { n++; diff += std::string(n > 1 ? ", " : "") + m.sec + ":" + m.key + "=" + it->second; } }
	Log("settings: %d of the menu's settings changed from the default%s%.900s", n, n ? ": " : "", diff.c_str());
}
static bool Stamp(long long& t, long long& z) { struct stat s; if (stat(g_user.c_str(), &s) != 0) return false; t = (long long)s.st_mtime; z = (long long)s.st_size; return true; }
static long long g_t, g_z; static bool g_moving;
bool SettingsChanged() {
	long long t = 0, z = 0; if (g_user.empty() || !Stamp(t, z)) return false;
	if (t != g_t || z != g_z) { g_t = t; g_z = z; g_moving = true; return false; }                           // wait until it is written out
	if (!g_moving) return false;
	g_moving = false; Values u; return ReadValues(g_user, u) && u != g_u;    // saved without a change: nothing to do
}

// Puts the menu's settings the file does not have yet into their sections; everything already in it stays as it is.
static bool AddMissing(const Values& start) {
	std::vector<std::string> lines; Values have; const bool fresh = !ReadLines(g_user, lines); ReadValues(g_user, have); int added = 0;
	if (fresh) lines = { "; DeliriumFNV settings. The in-game menu (MCM, needs MCM Extender) changes this file; you can also edit it yourself, even while the game runs: it is read again within a second.",
		"; Delete a line, or the whole file, to get the defaults back at the next start. Everything else is in NVSE\\Plugins\\DeliriumFNV\\DeliriumFNV_advanced.ini." };
	for (const MenuSetting& m : kMenu) {
		const std::string id = Id(m.sec, m.key); if (have.count(id)) continue;
		auto it = start.find(id); const std::string want = std::string(m.key) + "=" + (it != start.end() && !it->second.empty() ? it->second : m.def), head = Id(std::string("[") + m.sec + "]", "");
		size_t at = lines.size(); for (size_t i = 0; i < lines.size(); i++) if (Id(Trim(lines[i]), "") == head) { at = i + 1; while (at < lines.size() && Trim(lines[at])[0] != '[') at++; while (at > i + 1 && Trim(lines[at - 1]).empty()) at--; break; }
		if (at == lines.size() && (lines.empty() || std::none_of(lines.begin(), lines.end(), [&](const std::string& l) { return Id(Trim(l), "") == head; }))) { lines.push_back(""); lines.push_back(std::string("[") + m.sec + "]"); at = lines.size(); }
		lines.insert(lines.begin() + at, { std::string("; ") + m.note, want }); added++;
	}
	if (!added) return true;
	FILE* f = fopen(g_user.c_str(), "wb"); if (!f) { Log("settings: could not write %s; the defaults are used", g_user.c_str()); return false; }
	std::string all; for (const std::string& l : lines) all += l + "\r\n";
	const bool ok = fwrite(all.data(), 1, all.size(), f) == all.size(); fclose(f);
	Log("settings: %s %s (%d settings added)%s", fresh ? "made" : "added to", g_user.c_str(), added, ok ? "" : ", NOT written completely"); return ok;
}
void SettingsInit(const std::string& user, const std::string& advanced, const std::string& old) {
	g_user = user; g_advanced = advanced; g_d.clear(); g_u.clear(); for (const MenuSetting& m : kMenu) g_d.insert({ Id(m.sec, m.key), m.def });
	Values o; ReadValues(old, o); AddMissing(o); Stamp(g_t, g_z); g_moving = false; SettingsRead();
}
