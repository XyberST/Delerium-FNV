// The settings. Three layers, the first that has a value wins:
//   Data\Config\DeliriumFNV.ini                      what the in-game menu (MCM Extender) shows and saves; written by the plugin on the first start, so an update never overwrites it
//   Data\NVSE\Plugins\DeliriumFNV\DeliriumFNV_advanced.ini   everything else, replaced with every update
//   settings.inc                                     the defaults of the menu's settings (from tools/make_mcm.py)
#pragma once
#include <string>
void SettingsInit(const std::string& user, const std::string& advanced, const std::string& old);   // old: the single ini of v0.56 and before; if it is still there the menu's settings start from it
void SettingsRead();                                                                                 // reads both files again
bool SettingsChanged();                                                                              // cheap; true once after the user's file has changed and settled
int IniInt(const char* sec, const char* key, int def);
void IniStr(const char* sec, const char* key, const char* def, char* out, unsigned long size);
