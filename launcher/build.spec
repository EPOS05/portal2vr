# -*- mode: python ; coding: utf-8 -*-
# Portal 2 VR Launcher. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
import os
import shutil

# Build with:  pyinstaller build.spec
# Output:      dist/portal2_vr_launcher/  (a folder: zip it as Portal2VR.zip and attach it to a `launcher-vX.Y.Z` release)
#
# A folder build (not one-file) on purpose: a one-file exe unpacks itself into %TEMP% on every start.
# The current mod files are bundled in the folder (no cost: nothing is unpacked at start). If the mod has been updated
# since, the launcher uses the newer files it downloaded; the bundle only has to be good enough for a first install.
a = Analysis(
    ['main.py'],
    pathex=[],
    binaries=[],
    datas=[
        ('icon.ico', '.'),
        ('../imgs/*.png', 'imgs'),
        ('assets/fonts/*', 'assets/fonts'),     # the game-style font and its licence
    ],
    hiddenimports=[],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=['numpy', 'PIL', 'openvr'],
    noarchive=False,
    optimize=0,
)
pyz = PYZ(a.pure)

exe = EXE(
    pyz,
    a.scripts,
    [],
    exclude_binaries=True,
    name='portal2_vr_launcher',
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    # UPX-packed, unsigned exes that drop a d3d9.dll into a game folder are a classic antivirus
    # false-positive. Keep it off.
    upx=False,
    runtime_tmpdir=None,
    console=False,
    disable_windowed_traceback=False,
    argv_emulation=False,
    target_arch=None,
    codesign_identity=None,
    entitlements_file=None,
    icon=['icon.ico'],
)

coll = COLLECT(
    exe,
    a.binaries,
    a.datas,
    strip=False,
    upx=False,
    name='portal2_vr_launcher',
)

# What the launcher installs goes next to the exe, not into _internal (where `datas` would put it),
# so people installing by hand can find it. d3d9.dll comes from building L4D2VR.
shutil.copytree(os.path.join(SPECPATH, '..', 'modfiles'), os.path.join(coll.name, 'modfiles'))

# A release has to carry its licences: ours (GPL v3, mod and launcher) and those of what is built into d3d9.dll.
shutil.copy(os.path.join(SPECPATH, '..', 'COPYING'), os.path.join(coll.name, 'COPYING'))
shutil.copy(os.path.join(SPECPATH, '..', 'THIRD_PARTY_NOTICES.md'), os.path.join(coll.name, 'THIRD_PARTY_NOTICES.md'))
os.makedirs(os.path.join(coll.name, 'licenses'))
for source, name in (('dxvk/LICENSE', 'DXVK.txt'), ('thirdparty/minhook/LICENSE.txt', 'MinHook.txt'),
                     ('thirdparty/openvr/LICENSE', 'OpenVR.txt'), ('L4D2VR/sdk/LICENSE.txt', 'SourceSDK.txt')):
    # fails the build if a submodule wasn't cloned: better than a release without the licence
    shutil.copy(os.path.join(SPECPATH, '..', *source.split('/')), os.path.join(coll.name, 'licenses', name))
