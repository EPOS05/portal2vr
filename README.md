<p align="center"><img src="imgs/icon.png" width="128" alt="Portal 2 VR icon"></p>

# Portal 2 VR

Play Portal 2 in VR with a headset and motion controllers (SteamVR / OpenVR). This repository holds everything in one
place: the **mod** (C++), the **launcher** that installs and starts it (Python), and the **files the launcher installs**.

> This game contains flashing lights and fast motion sequences.
>
> Always start the game with the `-insecure` launch option. Portal 2 doesn't appear to use VAC, but the flag is a cheap safety
> measure while a modified DLL is loaded. The mod refuses to start without it.

[![Portal 2 VR Mod First 20 Minutes (YouTube)](https://img.youtube.com/vi/nQZ601kEDFI/0.jpg)](https://www.youtube.com/watch?v=nQZ601kEDFI)

## Things that work
* Singleplayer
* 6DoF VR view
* Motion controls for the portal gun and grabbable objects
* Portal gun sits in your hand out of the box, with offsets to fine-tune it
* Laser pointer or aim dot that shows where your portal will land
* The gun in your hand stops at walls instead of going through them
* Room-scale walking with wall collision (the view fades to black if you look into a wall)
* Peeking, shooting and walking through portals with your own movement, including floor and ceiling portals
  (the view turns with the exit portal)
* With your head through a portal, you can look back and see your body standing where you really are
* Workshop content
* VR settings inside the game's own pause menu (see below)

## Things that need fixing
* Use the game's own haptic feedback
* In-game UI and pause menu are still flat (not a VR-native UI)
* CPU is underutilized

## How to use
1. Download **[Portal2VR.zip](https://github.com/EPOS05/portal2vr/releases/latest/download/Portal2VR.zip)** and unzip it anywhere.
2. Run `portal2_vr_launcher.exe` and press **INSTALL VR MOD**. If it can't find Portal 2, press **BROWSE** and pick the folder first.
3. Connect your headset and press **PLAY IN VR**.
4. To recenter the camera height, press down on the left stick.

**Playing without VR:** set **VR mod switch** to **Disabled**, then start Portal 2 from Steam as usual.

**Updating:** when a newer launcher is out, an update button appears in the launcher. UPDATE MOD appears for a newer mod only
while the mod is not installed: press **REMOVE VR MOD** first, then update and install again. When replacing the launcher folder
with a newer one, unzip it into a new folder and copy everything in the old `data` folder **except `modfiles`** into the new
`data` folder to keep your settings and backups.

<details>
<summary>Manual install (without the launcher)</summary>

1. Copy the contents of [`modfiles/`](modfiles) (or the mod zip from a release) into `steamapps\common\Portal 2`.
2. Connect your headset and launch Portal 2 with these launch options:

   ```
   -insecure -window -novid +mat_motion_blur_percent_of_screen_max 0 +mat_queue_mode 0 +mat_vsync 0 +mat_antialias 0 +mat_grain_scale_override 0 -width 1280 -height 720
   ```
3. Load into a chapter. Recentering works the same as above.
</details>

## Room-scale and portals
Walk around your room to move in the game. At a portal:

* **Peek:** move your head a little way into the portal to look around on the other side.
* **Shoot through:** reach the portal gun through and fire. Your head can stay behind, and you see the gun come out of
  the other portal, with its laser and lights.
  Walls in front of that portal hide the parts of the gun you couldn't see.
* **Walk through:** keep stepping forward and your body follows. Stepping over a floor portal drops you in.

Peeking into a floor portal means getting your head below the game's floor, which your real floor mostly prevents, and a
ceiling portal has to be within reach of your head. Shooting through is the easier option there.

A portal does not stop you from walking into your real walls, so clear enough space first.

These options are in `VR/config.txt`:

| Option | What it does |
|---|---|
| `RoomScale` | Walking in your room moves you (needs 6DOF) |
| `RoomScalePortals` | Walk, peek and shoot through portals. Set to `false` if it misbehaves |
| `AimMode` | `0` = none, `1` = dot where the shot lands, `2` = laser |
| `CrosshairSize` | Size of the aim dot. A `VR/crosshair.png` with a transparent background replaces the dot |
| `GunEffectFix` | Keeps the laser and gun effects attached to the gun |
| `GunCollision` | Walls stop the gun in your hand; its laser and shots move with it (on by default) |
| `SteadyGun` | Keeps the gun still in your hand: no bob while walking, no trailing behind turns (on by default) |
| `ApplyPitchAndRollPortalRotationOffset` | After going through, tilt the view with the exit portal and then level out |
| `ViewmodelPosCustomOffsetX`, `Y`, `Z` | Nudge the portal gun's position. `0.0` is the built-in position |

## VR settings (in-game)
Open Portal 2's pause menu (or main menu) in VR: a small **VR SETTINGS** tab appears next to it. Point a controller at it
and pull the trigger to open the panel; **BACK** closes it. Turning and comfort vignettes, controls (left-handed, aim
indicator and dot size, recenter, room-scale walking and portals), portal gun offsets and collision, and visuals (world scale, IPD, anti-aliasing, tilt through
portals, steady gun) are all there. Changes apply immediately and are saved to
`VR/config.txt` (comments and unknown options are kept). You can still edit that file by hand.
Source: [`L4D2VR/menu/`](L4D2VR/menu) and [`L4D2VR/vr_settings.cpp`](L4D2VR/vr_settings.cpp).

## Repository layout
```
L4D2VR/      the mod (C++, Visual Studio). Building it copies d3d9.dll into modfiles/bin
  menu/      the in-game settings panel (platform independent: renderer, config patcher, tests)
modfiles/    exactly what gets installed into the Portal 2 folder (d3d9.dll, VR/config.txt, DLC vpk, ...)
imgs/        icon used by the README, the launcher and the exe
launcher/    the Python launcher: installs / updates modfiles, switches the mod on or off, starts VR
dxvk/, thirdparty/   git submodules and vendored SDKs (dxvk, MinHook, OpenVR)
```

## How the launcher works
* **Install / update / remove:** copies the files of `modfiles/` into the Portal 2 folder, verified by hash. `VR/config.txt` is
  never overwritten; new options are merged in.
* **VR mod ON / OFF:** renames the mod's files to `*.vr_off` and back, so Portal 2 starts normally from Steam while it is off.
* **Updates** (checked on start, or Advanced -> CHECK UPDATES): looks at the GitHub releases of this repository twice. The newest
  mod release (tag `v0.3.0`, a `.zip` asset) is compared with the `version.json` of the mod files it has and offered when
  newer. The newest launcher release (tag `launcher-v4.0.0`, a `.zip` asset) is compared with the launcher's own version;
  when newer, an UPDATE LAUNCHER button appears that opens the release page. UPDATE MOD appears the same way, only while the
  mod is not installed, and replaces `data/modfiles` as a whole. Settings, logs and mod files live in the
  `data` folder next to the launcher exe (or in `%APPDATA%\Portal2VRLauncher` if that folder isn't writable).

```
launcher/main.py            entry point
launcher/p2vr/__init__.py   version and the GitHub repository (the one place to change if the repo moves)
launcher/p2vr/ui/window.py  the window (plain Tk, drawn on a canvas in the game's menu style)
launcher/p2vr/core.py       UI-independent controller (state, tasks, launching)
launcher/p2vr/installer.py  install / repair / uninstall / switch on+off
launcher/p2vr/updater.py    GitHub release download, verification, staging
launcher/p2vr/modconfig.py  comment-preserving config.txt editor
```

## Uninstall
1. In the launcher press **REMOVE VR MOD** (it removes the mod from your Portal 2 folder).
2. Delete the launcher folder. Its `data` folder is the only place it writes to, so nothing is left behind.

## Releasing
Players only ever download **one file**: `Portal2VR.zip` (the launcher with the current mod files inside). Mod updates after
that arrive through the launcher, so the mod and the launcher have their own releases:

| Release | Tag | Asset | "Latest release"? |
|---|---|---|---|
| Launcher | `launcher-v4.0.0` | `Portal2VR.zip`: the zipped `dist/portal2_vr_launcher/` folder | **yes** |
| Mod | `v0.3.0` | `portal2vr-mod.zip`: the contents of `modfiles/` (must contain `bin/d3d9.dll`) | **no** |

* The download link above is `releases/latest/download/Portal2VR.zip`. GitHub's "latest" is the newest release marked as latest,
  so mod releases must be published with **"Set as the latest release" turned off** (`gh release create ... --latest=false`).
  Otherwise the link breaks as soon as a mod release comes after a launcher release.
* Name mod releases clearly ("Mod files v0.3.0 - installed by the launcher, you don't need to download this").
* Tick "pre-release" for previews. Pre-releases are never "latest", so the download link needs at least one normal launcher release.
* Set `__version__` in `launcher/p2vr/__init__.py` to the launcher tag. Each release has exactly one `.zip`.
* Why a folder and not one exe: a one-file exe unpacks itself into the temp folder on every start. The folder has no such cost,
  so the mod files can safely be bundled in it.

## Troubleshooting
If the portal gun is not in your hand after updating from an older version:
* Set `ViewmodelPosCustomOffsetX`, `Y` and `Z` in `VR/config.txt` to `0.0`. The correction is now built in, and your
  old values are added on top of it.

If you have no audio:
* Go to `steamapps\common\Portal 2\portal2_dlc3` and run `UpdateSoundCache.cmd`.

If the game isn't loading in VR:
* Try opening SteamVR before the game.
* Disable SteamVR theater in [Steam settings](https://external-preview.redd.it/1WdLExouo_YKhTGT6C5GGrOjeWO7qNdIdDRvIRBhw-0.png?auto=webp&s=0d4447a9d954e1ec15b2c010cf50eeabd51f4197).

If the game is stuttering, try:
* Steam Settings -> Shader Pre-Caching -> Allow background processing of Vulkan shaders.

If the game is crashing, try:
* Lowering video settings.
* Disabling all add-ons, then verifying integrity of game files.
* Re-installing the game.

## Build

**Mod** (Windows, Visual Studio 2026 (platform toolset v145) with the "Desktop development with C++" workload)
1. `git clone --recurse-submodules https://github.com/EPOS05/portal2vr.git`
2. Open `l4d2vr.sln`, set the configuration to **x86** Debug or Release.
3. Build -> Build Solution. The post-build step copies `d3d9.dll` to `modfiles\bin\`.

**Launcher** (Python 3.9+; running it needs nothing but the standard library)
```
cd launcher
pip install -r requirements.txt   # pytest + pyinstaller, only for tests and building the launcher
python main.py                    # run it
python -m pytest tests            # installer, switch on/off, launching, updater, Steam detection, menu widget
pyinstaller build.spec            # dist/portal2_vr_launcher/ (a folder, zip it for the release; UPX is off on purpose: antivirus)
```
**Settings-panel tests** (no headset or Windows needed)
```
cd L4D2VR/menu
g++ -std=c++17 -w -c canvas.cpp -o canvas.o
g++ -std=c++17 test_menu.cpp settings_panel.cpp config_patch.cpp canvas.o -o test_menu && ./test_menu
```

> The `d3d9.dll` checked in under `modfiles/bin/` is a build output. Rebuild the mod before cutting a release so the DLL
> matches the source.

## License
* The mod (`L4D2VR/`, `modfiles/`) is licensed under the **GNU GPL v3**, see [`COPYING`](COPYING).
* The launcher (`launcher/`) is Copyright (C) 2026 EPOS05 and licensed under the **GNU GPL v3** too, see
  [`launcher/LICENSE`](launcher/LICENSE). If you reuse it, keep that notice and release your version under the GPL v3.
* Third-party code, fonts and SDKs keep their own licenses, see [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).

Fan-made. Not affiliated with or endorsed by Valve. Portal and Portal 2 are trademarks of Valve Corporation.

## Credits
* [Gistix/portal2vr](https://github.com/Gistix/portal2vr): the Portal 2 VR mod this project continues.
* [l4d2vr](https://github.com/sd805/l4d2vr), which that mod is based on.
* Utilizes code from [VirtualFortress2](https://github.com/PinkMilkProductions/VirtualFortress2),
  [gmcl_openvr](https://github.com/Planimeter/gmcl_openvr/),
  [dxvk](https://github.com/TheIronWolfModding/dxvk/tree/vr-dx9-rel) and
  [source-sdk-2013](https://github.com/ValveSoftware/source-sdk-2013/).
* Built with the [dxvk VR fork](https://github.com/fholger/dxvk_l4d2vr) (fholger),
  [MinHook](https://github.com/TsudaKageyu/minhook) and the [OpenVR SDK](https://github.com/ValveSoftware/openvr).
* The in-game panel uses [stb_truetype](https://github.com/nothings/stb) and the
  [Barlow Semi Condensed](https://github.com/jpt/barlow) font.
* Launcher by EPOS05.
* Room-scale collision movement and portal tilt options adapted from
  [Spencer0187/portal2vr-roomscale](https://github.com/Spencer0187/portal2vr-roomscale).
* Aim dot, comfort vignettes and gun bob/lag fixes adapted from
  [portal_reloaded_vr](https://github.com/stsichler/portal_reloaded_vr) (GPL v3), originally from Portal: Revolution VR.
* Gun effect position fix from
  [BurntToast33/portal2vr_dxvk2.7.1](https://github.com/BurntToast33/portal2vr_dxvk2.7.1).

## Support me
[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/epos05)