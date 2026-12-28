# DeliriumFNV

Delirium (Euphoria-style active ragdoll) physics for dying NPCs in Fallout New Vegas 1.4.0.525, as an xNVSE plugin.
Dying people and humanoid creatures stagger, clutch their wounds, curl up when shot in the gut, stumble when shot running, and struggle on the floor
before they go limp. The game's own ragdoll stays the real body: Delirium's muscles push it, so collisions, looting and grabbing work as usual.

## Install
1. Install xNVSE. Put `DeliriumFNV.dll` in `Data\NVSE\Plugins\`.
2. Put the `DeliriumFNV` folder (the ini, the rig, the joints file, `skyrim_character.json` and `delirium_physics.dll`) next to it.
3. Start the game with `nvse_loader.exe`. The log is `Documents\My Games\FalloutNV\NVSE\DeliriumFNV.log` (the previous run is `.prev`).

Releases: every push to `main` is built by GitHub Actions and published as the `latest` release.

## Settings
See `DeliriumFNV.ini`; the settings most people want are listed at its top. When you update, replace the old ini too. `Drive=0` makes the plugin watch only; `Enabled=0` turns it off.

## Build
`cmake -S . -B build -A Win32` then `cmake --build build --config Release` for the plugin; the engine DLL is built from
`YoucefNabil/delirium-physics` (branch `skyrim`) for `i686-pc-windows-msvc`. The workflow in `.github/workflows` does both.

## Source layout
`src/main.cpp` entry points | `probe.*` vtable-slot hooks | `observe.*` death takeover and reactions | `couple.*` the link between Delirium and the game's ragdoll | `actor.*` guarded access to
the skeleton | `pick.*` the game's ray cast | `engine.*` loader for the Delirium DLL | `rig.*` bone mapping | `ingame.*` HUD messages and NVSE messages.

## License
GPL-3.0-or-later (builds on Delirium and skyrim-delirium, both GPL-3.0).
