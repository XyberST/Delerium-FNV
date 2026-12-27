// Single-slot vtable hooks used for death detection and for finding the physics world.
#pragma once
// Reads [SlotProbes] (Label=0xVTABLE,slot) from the ini and installs the hooks. Returns how many were installed.
int ProbesInstall(const char* iniPath);
// Hooks one more slot once the game runs, on top of whatever another plugin has put there (the thunk continues to it).
bool ProbeAddLate(const char* label, unsigned vtable, unsigned slot);
