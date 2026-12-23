# -*- mode: python ; coding: utf-8 -*-
# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
import os
import shutil

# Build with:  pyinstaller build.spec
# Output:      dist/portal2_vr_complete/  (a folder: zip it as Portal2VRComplete.zip and attach it to a `launcher-vX.Y.Z` release)
#
# A folder build (not one-file) on purpose: a one-file exe unpacks itself into %TEMP% on every start.
# The current mod files are bundled in data/modfiles (no cost: nothing is unpacked at start). A mod update replaces
# that folder as a whole.
a = Analysis(
    ['main.py'],
    pathex=[],
    binaries=[],
    datas=[
        ('icon.ico', '.'),
        ('../imgs/*.png', 'imgs'),
        ('assets/fonts/*', 'assets/fonts'),     # the game-style font and its licence
    ],
    hiddenimports=['PIL._tkinter_finder'],     # ImageTk asks for it from C, where the analysis can't see it
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=['numpy', 'openvr'],
    noarchive=False,
    optimize=0,
)
pyz = PYZ(a.pure)

exe = EXE(
    pyz,
    a.scripts,
    [],
    exclude_binaries=True,
    name='portal2_vr_complete',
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
    name='portal2_vr_complete',
)

# The mod files go in the data folder, the only place the launcher looks for them (not into _internal, where `datas`
# would put them). d3d9.dll comes from building L4D2VR.
shutil.copytree(os.path.join(SPECPATH, '..', 'modfiles'), os.path.join(coll.name, 'data', 'modfiles'))

# A release has to carry its licences: ours (GPL v3, mod and launcher) and those of what is built into d3d9.dll.
shutil.copy(os.path.join(SPECPATH, '..', 'COPYING'), os.path.join(coll.name, 'COPYING'))
shutil.copy(os.path.join(SPECPATH, '..', 'THIRD_PARTY_NOTICES.md'), os.path.join(coll.name, 'THIRD_PARTY_NOTICES.md'))
os.makedirs(os.path.join(coll.name, 'licenses'))
for source, name in (('dxvk/LICENSE', 'DXVK.txt'), ('thirdparty/minhook/LICENSE.txt', 'MinHook.txt'),
                     ('thirdparty/openvr/LICENSE', 'OpenVR.txt'), ('L4D2VR/sdk/LICENSE.txt', 'SourceSDK.txt')):
    # fails the build if a submodule wasn't cloned: better than a release without the licence
    shutil.copy(os.path.join(SPECPATH, '..', *source.split('/')), os.path.join(coll.name, 'licenses', name))

# Pillow is bundled too; its licence comes with the installed package
from importlib.metadata import distribution

pillow = distribution('pillow')
licence = next(f for f in pillow.files if f.name == 'LICENSE')
shutil.copy(str(pillow.locate_file(licence)), os.path.join(coll.name, 'licenses', 'Pillow.txt'))
