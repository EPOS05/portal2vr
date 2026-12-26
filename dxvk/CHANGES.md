# Changes to DXVK

This folder is a modified copy of [fholger/dxvk_l4d2vr](https://github.com/fholger/dxvk_l4d2vr), branch `msaa`,
commit `75167aa2` (17 September 2023), under its zlib licence (`LICENSE`). It was a git submodule before.

Changed for Portal 2 VR Complete (December 2026):

* `src/d3d9/d3d9_device.cpp`: with `FastSubmit` on, presenting a frame no longer waits for the GPU to finish it.
* `src/d3d9/d3d9_vr.cpp`, `src/d3d9/d3d9_vr.h`: added `LockSubmissionQueue` and `UnlockSubmissionQueue`, so frames
  can be handed to SteamVR while DXVK is kept off the Vulkan queue.
