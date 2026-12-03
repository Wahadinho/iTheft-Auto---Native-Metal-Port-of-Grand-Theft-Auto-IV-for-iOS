# reliberty

A native Linux port of **Grand Theft Auto IV** (Xbox 360) by static recompilation: the game's
PowerPC code is translated to C++ and its Xenos GPU shaders to SPIR-V, and the console's kernel,
GPU and audio hardware are emulated around them. Runs on x86_64 and aarch64 Linux (developed on a Retroid Pocket 6, Adreno 740 / Turnip).
A Windows x64 build is cross-compiled from the same tree and uses the same Vulkan renderer.

reliberty grew out of [LibertyRecomp](https://github.com/OZORDI/LibertyRecomp) (itself built on the
UnleashedRecomp/MarathonRecomp work) and is now an independent project: a GPU command processor
and Xenos-to-Vulkan bridge, XMA audio hardware, display gamma, and many fixes, with the Sonic-era
installer, menus and assets removed. See [NOTICE](NOTICE) and [docs/engine-notes.md](docs/engine-notes.md).

**Status:** the game boots, loads saves and plays; rendering is close to the console but not
finished, and there are known GPU faults on Turnip (see the engine notes).

## You need your own copy of the game

This repository contains **no game code or data**, and no binaries are published: a reliberty
binary contains code recompiled from your `default.xex`, so it is only for you.

Put the contents of your GTA IV Xbox 360 disc into [`gamefiles/`](gamefiles/README.md).

## Building

Needs only `podman` (everything else runs in a container):

```
git clone --recursive <this repository> reliberty && cd reliberty
# copy your game into gamefiles/ first
tools/build/build.sh linux-x64-prod   # or linux-x64-dev, linux-arm64-prod, linux-arm64-dev,
                                 # windows-x64-prod, windows-x64-dev
```

The binary is `build/<preset>/dist/reliberty` (`reliberty.exe` for the Windows presets). See [docs/building.md](docs/building.md).

| Preset | For |
|---|---|
| `linux-x64-prod`, `linux-arm64-prod`, `windows-x64-prod` | playing: optimised, debug tools compiled out |
| `linux-x64-dev`, `linux-arm64-dev`, `windows-x64-dev` | development: debug info, traces, screenshots, live A/B switches ([docs/debugging.md](docs/debugging.md)) |

## Running

```
build/linux-x64-prod/dist/reliberty
```

The game files are looked up in `--gamefiles <folder>`, `$RELIBERTY_GAMEFILES`, `gamefiles/` next
to the binary, then `~/.local/share/reliberty/gamefiles`. Settings are in
`~/.config/reliberty/config.toml`, saves in `~/.local/share/reliberty/` (a `portable.txt` next to
the binary keeps both beside it instead).

`--skip-intro` (or `SkipIntro = true` under `[System]` in `config.toml`) skips the legal screen
and the logos at boot (about 16 s): the game goes straight to loading the save.

To quit, use **Pause > Game > Exit to Linux** (reliberty adds it to the game's menu), close the window
or send SIGTERM. Each exits cleanly: a save being written is allowed to finish first.

**Pause > Game > Graphics** (also added to the game's menu) changes the display settings during
play: display mode, render resolution, aspect ratio, VSync, frame limit and anisotropic filtering.
Changes apply at once and are saved to `config.toml`.

Settings worth knowing (`config.toml`):

| Setting | Default | |
|---|---|---|
| `[Graphics] ExposureScale` | `1.0` | extra tone-mapping exposure divisor; 1 renders as the console |
| `[Graphics] DisplayGammaRamp` | `true` | apply the gamma ramp the game programs for the TV, as on the console |
| `[Graphics] DisplayGammaType` | `2` | the TV the game is told about: 1 sRGB, 2 BT.709 (HDTV), 3 power 2.22 |
| `[Graphics] AdrenoGmemRendering` | `false` | let Turnip use tiled (GMEM) rendering; direct rendering is faster here |
| `[Video] ResolutionScale` | `1` | internal resolution: 1 = the 360's 1280x720, 1.5 = 1920x1080, 2 = 2560x1440, 3 = 3840x2160 |
| `[Video] AspectRatio` | `Fit` | `Fit` keeps the game's 16:9 with black bars on other screen shapes, `Stretch` fills the window |
| `[Video] SmoothScaling` | `true` | bilinear scaling of the image to the window (nearest when `false`; 1:1 is always exact) |
| `[Video] AnisotropicFiltering` | `16` | 0 = the filtering the game asks for, else 2-16 |
| `[Video] Fullscreen`, `VSync`, `FPS`, `Brightness` | | `FPS` 15-60 (the game runs at most at 60) |
| `[Audio] MasterVolume`, `MusicVolume`, `EffectsVolume` | | |

## Cheats menu

An optional menu for testing and for fun, drawn over the game. **It is off by default.** To turn
it on, add this to `config.toml` (the game writes the file on its first start; add the section
at the end if it isn't there yet):

```toml
[Cheats]
CheatsMenu = true
```

Then **F5** opens and closes the menu during play (`CheatsMenuKey = "F8"` in the same section
picks another key, by its SDL name). While it is open the game gets no input: the menu takes the
mouse, keyboard (arrows, Enter, Esc) and pad (D-pad or left stick, A to select, LB/RB for the tabs,
B or Back to close). The game keeps running behind it.

| Tab | |
|---|---|
| Teleport | save the current position as a bookmark (with the camera's view angle, on foot), go back to one, delete it |
| Misc | god mode, wanted level (set it up or down, lock it, or never get any stars), time of day (stopped or running), weather |
| Weapons | max ammo, infinite ammo, equip any weapon |
| Vehicles | spawn any vehicle (and get in), indestructible cars |

Toggles are off again at every start. Cheats can break missions (a teleport can fail one) and
forced time or weather can end up in a save, so keep a save without them.

Bookmarks are named after the date and time they were saved, such as `2026-12-01 14:05` (then
`2026-12-01 14:05 #2` for a second one in the same minute), and kept in `bookmarks.txt` in the
folder with the saves (`~/.local/share/reliberty/` on Linux, next to the binary in portable mode),
one per line: the name, a tab,
then x, y, z, heading and the view angle. To report a problem at a place, quote the bookmark's
name or line.

## Testing

[`test/`](test/README.md) has input recordings and scripts that run a build headless on the
desktop or on a handheld over ssh, take screenshots and count GPU faults.

## Contributing

Changes go through pull requests; [docs/workflow.md](docs/workflow.md) describes how to pick up an
issue, which docs to read first, and how changes are tested.

## License

GPL-3.0, see [COPYING](COPYING). Grand Theft Auto IV is a trademark of Take-Two Interactive; this
project is not affiliated with or endorsed by Take-Two or Rockstar Games.
