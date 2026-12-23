# GM64 Original Sandbox Asset Pack v0.1

Original, procedurally-created starter assets for the GM64 homebrew sandbox project.

## Contents
- `assets/textures/`: 10 tileable 16x16 PNG pixel textures.
- `assets/models/`: simple low-poly Wavefront OBJ props (crate, barrel, traffic cone, chair, table, toolgun, sandbox buggy) and shared MTL.
- `assets/sounds/`: short original mono 22050 Hz, 16-bit PCM WAV sound effects.

## Texture conversion for Nintendo 64
Libdragon's `mksprite` converts PNG images to `.sprite` assets. Example:
`mksprite --format CI4 --compress 2 assets/textures/concrete_16x16.png`

For a 16x16 tile, CI4 is a compact option when the palette is 16 colors or fewer.
See the Libdragon docs: https://libdragon.dev/

## Audio conversion
Libdragon's `audioconv64` can convert WAV effects to `.wav64`. Example:
`audioconv64 assets/sounds/`

## Models
The OBJ files are starter geometry, not yet converted into a project-specific runtime model format.
They need to be imported/converted and connected to the game's renderer and collision system.

## Integration status
These assets are NOT yet wired into `src/main.c` or the ROM build. Add this folder to the GM64 repository, then ask Copilot to integrate them into the existing Libdragon build without claiming a successful ROM build until CI actually passes.

All assets in this pack were generated for this project and are original.
