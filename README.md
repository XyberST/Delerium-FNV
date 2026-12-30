# DeliriumFNV

Delirium (Euphoria-style active ragdoll) physics for dying NPCs in Fallout New Vegas 1.4.0.525, as an xNVSE plugin.
Dying people and humanoid creatures stagger, clutch their wounds, curl up when shot in the gut, stumble when shot running, and struggle on the floor
before they go limp. The game's own ragdoll stays the real body: Delirium's muscles push it, so collisions, looting and grabbing work as usual.

## Install
1. Install xNVSE. Put `DeliriumFNV.dll` in `Data\NVSE\Plugins\`.
2. Put the `DeliriumFNV` folder (the advanced ini, the rig, the joints file, `skyrim_character.json` and `delirium_physics.dll`) next to it, and `MCM\DeliriumFNV.json` in `Data\MCM\`.
3. Start the game with `nvse_loader.exe`. The log is `Documents\My Games\FalloutNV\NVSE\DeliriumFNV.log` (the previous run is `.prev`).

Releases: every push to `main` is built by GitHub Actions and published as the `latest` release.

## Settings
In the game: pause menu, Mod Configuration, DeliriumFNV. That needs [MCM](https://www.nexusmods.com/newvegas/mods/42507) and [MCM Extender](https://www.nexusmods.com/newvegas/mods/93642); the mod works without them.
Changes apply when you close the pause menu. They are saved in `Data\Config\DeliriumFNV.ini`, which the mod makes at its first start, so updates do not reset them; you can also edit that file by hand,
even while the game runs. Everything else is in `DeliriumFNV_advanced.ini` in the plugin's folder, which every update replaces.

## Build
`cmake -S . -B build -A Win32` then `cmake --build build --config Release` for the plugin; the engine DLL is built from
`YoucefNabil/delirium-physics` (branch `skyrim`) for `i686-pc-windows-msvc`. The workflow in `.github/workflows` does both.

## Source layout
`src/main.cpp` entry points | `probe.*` vtable-slot hooks | `observe.*` death takeover and reactions | `couple.*` the link between Delirium and the game's ragdoll | `actor.*` guarded access to
the skeleton | `pick.*` the game's ray cast | `settings.*` the settings files | `engine.*` loader for the Delirium DLL | `rig.*` bone mapping | `ingame.*` HUD messages and NVSE messages.

## License
GPL-3.0-or-later (builds on Delirium and skyrim-delirium, both GPL-3.0).
