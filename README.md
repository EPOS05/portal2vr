<p align="center"><img src="imgs/icon.png" width="128" alt="Portal 2 VR Complete icon"></p>

# Portal 2 VR Complete

**A continuation of the Portal 2 VR mod that greatly improves on the original, with its own launcher, all in one.**

Portal 2 VR Complete picks up where [Gistix/portal2vr](https://github.com/Gistix/portal2vr) left off.

| Compared with the original | What you get here |
|---|---|
| Room-scale | Reworked: walk in your room with wall collision |
| Portals | Peek, shoot and walk through them with your own movement |
| Aiming | Portal gun fitted to your hand, laser or aim dot, the gun stops at walls |
| Menus | VR main menu and pause menu in Portal 2's style, with its menu video, sounds and tile transition, and VR settings in them |
| Comfort | Turning and comfort vignettes, steady gun |
| Setup | A launcher that installs, updates, switches off and removes the mod |

Several of these build on other community projects, listed in [Credits](#credits).

Play Portal 2 in VR with a headset and motion controllers (SteamVR / OpenVR). This repository holds everything in one
place: the **mod** (C++), the **launcher** that installs and starts it (Python), and the **files the launcher installs**.

> This game contains flashing lights and fast motion sequences.
>
> Always start the game with the `-insecure` launch option. Portal 2 doesn't appear to use VAC, but the flag is a cheap safety
> measure while a modified DLL is loaded. The mod refuses to start without it.

[![Portal 2 VR Mod First 20 Minutes (YouTube)](https://img.youtube.com/vi/nQZ601kEDFI/0.jpg)](https://www.youtube.com/watch?v=nQZ601kEDFI)

## The launcher and the in-game VR menu
**The launcher** installs the mod, keeps it up to date and starts Portal 2 in VR. Launcher and mod versions are shown at the top.

<p align="center"><img src="imgs/launcher.png" width="480" alt="The Portal 2 VR Complete launcher"></p>

**ADVANCED** and **REMOVE VR MOD** open inside the same window, with tiles turning between the screens. Press CANCEL or
Escape to go back.

**The VR menus** take the place of Portal 2's main menu and pause screen. They hang within easy reach in front of you and use
the game's own menu sounds. Behind the main menu plays the same video as on the flat screen, so it fits the music, and while
you pause the level stays around you. Going from the main menu to another screen and back, tiles turn over as they do in
Portal 2.

<p align="center"><img src="imgs/main-menu.jpg" width="800" alt="The VR main menu over Portal 2's menu video"></p>

<p align="center"><img src="imgs/pause-menu.jpg" width="800" alt="The VR pause menu and its load game screen"></p>

**VR SETTINGS** is part of both, so you can change comfort, controls, weapon and visual
options without leaving the game. Four of its five pages are shown here.

<p align="center"><img src="imgs/vr-settings.jpg" width="800" alt="The four pages of the in-game VR SETTINGS panel"></p>

## Things that work
* Singleplayer
* 6DoF VR view
* Motion controls for the portal gun and grabbable objects
* Portal gun sits in your hand out of the box, with offsets to fine-tune it
* Laser pointer or aim dot that shows where your portal will land
* The gun in your hand stops at walls instead of going through them
* Carried objects turn with your hand, not your head, so you can aim a redirection cube's laser
* Carried objects are drawn right at your hand, without trailing behind or stuttering when you move
  (single player and hosting)
* Room-scale walking with wall collision (the view fades to black if you look into a wall)
* Controller vibration from the game's own patterns, plus pulses for shots, portal travel, picking up and dropping, and landing, and taps in the VR menus
* Physical crouch: duck in real life to duck in the game
* Left-handed mode moves the portal buttons to the left trigger and grip
* Co-op gesture: press `X` to wave
* Subtitles and hints on a panel in front of you, with hints naming your controller buttons instead of keys
* A GAME page in VR settings for captions, portal funneling, game hints and volume, showing Portal 2's own current values
* Use picks up and presses what the portal gun points at
* Snap turning by default (smooth turning can be chosen in VR settings)
* Peeking, shooting and walking through portals with your own movement, including floor and ceiling portals
  (the view turns with the exit portal)
* With your head through a portal, you can look back and see your body standing where you really are
* Workshop content
* VR main and pause menus with new game, save, load and VR settings (see below)

## Things that need fixing
* Portal 2's other screens (co-op, community test chambers, options, add-ons) are still flat; the VR menus open them
* CPU is underutilized

## How to use
1. Download **[Portal2VRComplete.zip](https://github.com/EPOS05/Portal2VR-Complete/releases/latest/download/Portal2VRComplete.zip)** and unzip it anywhere.
2. Run `portal2_vr_complete.exe` and press **INSTALL VR MOD**. If it can't find Portal 2, press **BROWSE** and pick the folder first.
3. Connect your headset and press **PLAY IN VR**.
4. To recenter the camera height, press down on the left stick.

**Playing without VR:** set **VR mod switch** to **Disabled**, then start Portal 2 from Steam as usual.

**Updating:** when there is something newer, press **UPDATE**. The launcher updates only what changed (mod, launcher or both),
keeps your settings and backups, reinstalls the mod if it was installed, and restarts itself if the launcher changed.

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
| `HapticStrength` | Controller vibration, `0` (off) to `1` |
| `HeldObjectGap` | How far from your hand carried objects sit (`-12` closer to `40` further, default `20`) |
| `PhysicalCrouch` | Duck in real life to duck in the game (on by default; recentre while standing) |
| `CrouchDepth` | How far down counts as ducking, in metres (`0.35` by default) |
| `FastSubmit` | Don't wait for the GPU each frame, for a higher frame rate (on by default) |
| `CrosshairSize` | Size of the aim dot. A `VR/crosshair.png` with a transparent background replaces the dot |
| `GunCollision` | Walls stop the gun in your hand; its laser and shots move with it (on by default) |
| `PauseMenuVR` | The VR main and pause menus instead of Portal 2's (on by default) |
| `MenuDistance` | How far away the VR menu is, in metres (`1.3` by default, `0.8` to `2.5`) |
| `ApplyPitchAndRollPortalRotationOffset` | After going through, tilt the view with the exit portal and then level out |
| `ViewmodelPosCustomOffsetX`, `Y`, `Z` | Nudge the portal gun's position. `0.0` is the built-in position |

## VR menus and settings
Point either controller at a row and pull the trigger (`A` also works on the right hand). The menu button (`Y`, or the
left `B` on Index) or `B` goes back one screen, and on the first screen closes the menu. The left stick switches between
the settings tabs. The screen you are on is in the middle and help for the row you point at is on the right; for Load game
and New game that includes the save's or chapter's picture. A screen you
came to from another one, such as from the pause menu, leaves that one waiting dimmed on the left (click it to go back).
Screens opened from the main menu have nothing on the left.

<p align="center"><img src="imgs/menu-panels.jpg" width="800" alt="The three panels of the VR menu"></p>

**Main menu** (when the game starts, and after leaving a level):

| Row | What it does |
|---|---|
| Continue | Loads your newest save (shown once you have one) |
| New game | Starts a chapter. Lists the chapters you have reached |
| Load game | Lists your saves with chapter and date, newest first |
| VR settings | The five settings pages |
| Portal 2 menu | Switches to Portal 2's own menu: co-op, community test chambers, options, add-ons |
| Quit game | Asks first |

**Pause menu** (the pause button on your controller):

| Row | What it does |
|---|---|
| Return to game | Resumes |
| Save game | Makes a new save |
| Load game | Lists your saves |
| Recenter | Brings you and the menu to where you are looking |
| VR settings | The five settings pages |
| Portal 2 menu | Switches to Portal 2's own pause screen until you resume |
| Exit to main menu | Asks first, then leaves the map |

**BACK**, or the controller's menu back button while you are not pointing at the menu, goes one screen up. If the menu
ends up out of view (the headset was on your desk when the game started, or you turned round), it moves back in front of
you after a moment.

On Portal 2's own menus a small tab sits next to them: **VR MENU** takes you back to the VR menu. The settings cover
turning, positional tracking, comfort vignettes and menu distance, controls (left-handed, aim indicator and dot size, room-scale walking and
portals), portal gun offsets and collision, and visuals (world scale, IPD, anti-aliasing, desktop mirror, tilt through
portals, VR menus on/off). The GAME page shows Portal 2's own captions, portal funneling, game hints and volume settings as
they are now, and changes them in the game. Changes apply immediately, except menu distance, anti-aliasing and VR menus, and are saved to
`VR/config.txt` (comments and unknown options are kept). You can still edit that file by hand.

The main menu video is the one Portal 2 shows for how far you have come. To have a still picture of your own there
instead, put it in the Portal 2 folder as `VR/menu_background.tga`.

To use Portal 2's own menus, turn **VR menus** off under VISUALS or set `PauseMenuVR=false`; a **VR SETTINGS** tab next to
them then opens the settings. The mod also falls back to this by itself if a game update changes the parts of Portal 2's
menu system it relies on.

Source: [`L4D2VR/menu/`](L4D2VR/menu), [`L4D2VR/vr_settings.cpp`](L4D2VR/vr_settings.cpp) and
[`L4D2VR/vgui_abi.cpp`](L4D2VR/vgui_abi.cpp).

## Repository layout
```
L4D2VR/      the mod (C++, Visual Studio). Building it copies d3d9.dll into modfiles/bin
  menu/      the in-game VR menus and settings panel (renderer, transition, config patcher, save list, tests)
modfiles/    exactly what gets installed into the Portal 2 folder (d3d9.dll, VR/config.txt, DLC vpk, ...)
imgs/        icon and logo (launcher and exe) and the README screenshots
launcher/    the Python launcher: installs / updates modfiles, switches the mod on or off, starts VR
dxvk/, thirdparty/   DXVK (our copy, see dxvk/CHANGES.md), MinHook (submodule), OpenVR
```

## How the launcher works
* **Install / update / remove:** copies the files of `modfiles/` into the Portal 2 folder, verified by hash. `VR/config.txt` is
  never overwritten; new options are merged in.
* **VR mod ON / OFF:** renames the mod's files to `*.vr_off` and back, so Portal 2 starts normally from Steam while it is off.
* **Updates** (checked on start, or Advanced -> CHECK UPDATES): finds the newest GitHub release that has
  `Portal2VRComplete.zip` and both versions in its tag, and compares the launcher and mod versions separately. Only the newer part is
  applied (the whole zip is downloaded). Settings, logs and mod files live in the `data` folder next to the launcher exe (`launcher/data` when running from
  source, which git ignores).

```
launcher/main.py              entry point
launcher/p2vr/__init__.py     version and the GitHub repository (the one place to change if the repo moves)
launcher/p2vr/ui/window.py    the window and its screens (plain Tk, drawn on a canvas in the game's menu style)
launcher/p2vr/ui/textline.py  typing, cursor and selection in the launch options box
launcher/p2vr/ui/tiles.py     the tile turn between those screens (the same as the VR menu's)
launcher/p2vr/ui/raster.py    draws a picture of the window for the tiles to turn
launcher/p2vr/core.py         UI-independent controller (state, tasks, launching)
launcher/p2vr/installer.py    install / repair / uninstall / switch on+off
launcher/p2vr/updater.py      GitHub release download, verification, staging
launcher/p2vr/modconfig.py    comment-preserving config.txt editor
```

## Log files
| Log | Where | What is in it |
|---|---|---|
| `launcher.log` | the launcher's `data` folder | what the launcher did, warnings and errors |
| `p2vr_mod.log` | the Portal 2 folder | the VR mod's warnings and errors |
| `portal2_d3d9.log` | the Portal 2 folder | DXVK, the graphics layer (rewritten every game run) |

## Uninstall
1. In the launcher press **REMOVE VR MOD** (it removes the mod from your Portal 2 folder).
2. Delete the launcher folder. Its settings, logs and downloaded files are all in there.

## Troubleshooting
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
1. `git clone --recurse-submodules https://github.com/EPOS05/Portal2VR-Complete.git`
2. Open `l4d2vr.sln`, set the configuration to **x86** Debug or Release.
3. Build -> Build Solution. The post-build step copies `d3d9.dll` to `modfiles\bin\`.

**Launcher** (Python 3.9+; `pip install -r requirements.txt` for Pillow, which draws the tile turn)
```
cd launcher
pip install -r requirements.txt   # Pillow, plus pytest + pyinstaller for tests and building
python main.py                    # run it
python -m pytest tests            # installer, switch on/off, launching, updater, Steam detection, menu widget
pyinstaller build.spec            # dist/portal2_vr_complete/ (a folder, zip it for the release; UPX is off on purpose: antivirus)
```
**Menu tests** (no headset or Windows needed)
```
cd L4D2VR/menu
g++ -std=c++17 -w -c canvas.cpp -o canvas.o
g++ -std=c++17 test_menu.cpp settings_panel.cpp save_list.cpp config_patch.cpp canvas.o -o test_menu && ./test_menu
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
  [Barlow Condensed](https://github.com/jpt/barlow) font.
* The VR menus follow the idea of [Portal 2 VR Enriched](https://github.com/oxenar7/portal2-vr-enriched) (oxenar7,
  GPL v3). The pause screen detection, menu sounds and save listing are adapted from its code.
* Launcher by EPOS05.
* Room-scale collision movement and portal tilt options adapted from
  [Spencer0187/portal2vr-roomscale](https://github.com/Spencer0187/portal2vr-roomscale).
* Aim dot, comfort vignettes and gun bob/lag fixes adapted from
  [portal_reloaded_vr](https://github.com/stsichler/portal_reloaded_vr) (GPL v3), originally from Portal: Revolution VR.
* Gun effect position fix from
  [BurntToast33/portal2vr_dxvk2.7.1](https://github.com/BurntToast33/portal2vr_dxvk2.7.1).

## Support me
[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/epos05)