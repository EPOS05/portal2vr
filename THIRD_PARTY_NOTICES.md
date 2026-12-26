# Third-party notices

This project bundles or builds against the following components. Each keeps its own license; the full texts are in the
paths listed (or in the upstream repository for submodules).

| Component | Used for | License | Where |
|---|---|---|---|
| [l4d2vr](https://github.com/sd805/l4d2vr) (sd805) and [Gistix/portal2vr](https://github.com/Gistix/portal2vr) | the mod this project is derived from | GPL v3 | `COPYING` |
| [portal2vr-roomscale](https://github.com/Spencer0187/portal2vr-roomscale) (Spencer0187) | room-scale movement and portal tilt options | fork of Gistix/portal2vr (GPL v3) | upstream |
| [portal_reloaded_vr](https://github.com/stsichler/portal_reloaded_vr) (stsichler) | aim dot, vignettes, gun bob/lag fixes | GPL v3 | upstream |
| [portal2-vr-enriched](https://github.com/oxenar7/portal2-vr-enriched) (oxenar7) | menu detection, menu sounds, save and chapter listing of the VR menus (`L4D2VR/vgui_abi.*`, `L4D2VR/menu/save_list.*`) | GPL v3 | upstream, `COPYING` |
| [portal2vr_dxvk2.7.1](https://github.com/BurntToast33/portal2vr_dxvk2.7.1) (BurntToast33) | gun effect position fix | check upstream | upstream |
| [VirtualFortress2](https://github.com/PinkMilkProductions/VirtualFortress2), [gmcl_openvr](https://github.com/Planimeter/gmcl_openvr/) | code the mod reuses (via l4d2vr) | no license found | upstream |
| [DXVK (VR fork)](https://github.com/fholger/dxvk_l4d2vr) | Direct3D 9 translation, built into `d3d9.dll` | zlib | `dxvk/LICENSE` (modified copy, see `dxvk/CHANGES.md`) |
| [MinHook](https://github.com/TsudaKageyu/minhook) | function hooking | BSD 2-Clause | `thirdparty/minhook/LICENSE.txt` (submodule) |
| [OpenVR SDK](https://github.com/ValveSoftware/openvr) | SteamVR API (`openvr_api.dll`, headers) | BSD 3-Clause (Valve) | `thirdparty/openvr/LICENSE` |
| [Source SDK 2013](https://github.com/ValveSoftware/source-sdk-2013/) | engine interface headers in `L4D2VR/sdk/` | Source 1 SDK License (Valve) | `L4D2VR/sdk/LICENSE.txt` |
| [stb_truetype](https://github.com/nothings/stb) (Sean Barrett) | font rasterizer of the in-game panel | MIT or public domain | `L4D2VR/menu/stb_truetype.h` |
| [Barlow Condensed and Semi Condensed](https://github.com/jpt/barlow) (The Barlow Project Authors) | font of the in-game panel (subset embedded) and of the launcher | SIL Open Font License 1.1 | `L4D2VR/menu/LICENSE-Barlow-OFL.txt`, `launcher/assets/fonts/LICENSE-Barlow-OFL.txt` |

The launcher is built with Python and Tk (PSF License), uses [Pillow](https://github.com/python-pillow/Pillow)
(MIT-CMU License) for the turn between its screens, and is packaged with PyInstaller (GPL v2+ with a bootloader
exception that allows distributing the resulting executables under any license).

The launcher (`launcher/`) is Copyright (C) 2026 EPOS05, licensed under the GNU GPL v3. Release downloads carry the
license texts of the bundled components in the `licenses` folder.

Portal and Portal 2 are trademarks of Valve Corporation. This project is not affiliated with or endorsed by Valve.