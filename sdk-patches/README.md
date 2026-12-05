# Local changes to the MPC Plugin Builder SDK

Auralis does not build against an unmodified SDK. `sdk-local-changes.patch` holds the two local changes.

- SDK: https://github.com/inmusic-software/mpc-plugin-builder-sdk
- Current Auralis SDK snapshot: **1.2-dev**. The project keeps its SDK copy in the ignored `.sdk/` directory; the Auralis patch must be applied to that snapshot before building.
- The local patch originated against the desktop/VST2 1.1-dev snapshot (base commit `febd2ca5bd9eb16c4a412837196e145566bc981b`, 2026-11-07). It has been checked and applied to the 1.2-dev snapshot as well.
- SDK licence: MIT, Copyright (c) 2026 inMusic Brands, Inc. The patch contains SDK code; keep the MIT notice with it.

## Apply

From the SDK root, with this repository at `plugins/Auralis`:

```
git apply plugins/Auralis/sdk-patches/sdk-local-changes.patch
```

Checked: the patch applies cleanly (`git apply --check`) to a pristine copy of that snapshot, and reverse-applies to the working tree it was taken from (`.sdk/`).

## What it changes

### `framework/mpc_plugin.h` (required)

The stock framework restores state by calling `set()` per parameter, which runs `parameterChanged` each time, and its program list is fixed at construction. Auralis needs hooks around both:

- `publishNormalised(i, norm)`: writes a parameter value without calling `parameterChanged`. Used for every readout and proxy (graph columns, library rows, status texts).
- `numPrograms()`, `programName()`, `setProgram()` are virtual, so the PRESET list can follow the opened bank or folder.
- `restoreParameter()`, `stateRestored()`, `programSelected()`, `beginStateTransaction()` / `endStateTransaction()`: a chunk or program restore is one transaction; the plugin stages the expensive work (tables, samples, routes) once instead of per parameter.
- `internalLoadState` validates before it changes anything: chunk version 1 or 2 only, at most 100000 entries, finite values, extra-state length inside the buffer. A rejected chunk leaves the current sound untouched.
- `currentProgram_` is atomic: the VST dispatcher reads it while the service thread changes it.

Auralis overrides all eight hooks (`src/FullSynth.h`); without this patch it does not compile.

### `tools/build.py` (optional)

Two lines: extra compiler flags from the environment variable `MPC_EXTRA_CXXFLAGS`, for measured A/B builds, e.g. `MPC_EXTRA_CXXFLAGS="-O3 -ffast-math" python3 .sdk/tools/build.py . --desktop`. They come after the build's own `-O2`, so they win. Release builds do not set it.

## What the upstream snapshot adds on top

The local change uses none of the snapshot's new features; it sits on top of them. Auralis uses these parts of the snapshot:

- `build.py --desktop`: macOS (arm64, Intel) and Windows (Intel, ARM) libraries through zig, listed in the output `plugin.json` as `macOS-arm64`, `macOS-intel64`, `windows-intel64` and `windows-arm64`.
- `tools/mpc_local.py`: install, list and remove the built plugin in the MPC software's `VST2 Plugins` folder.
- `tools/signing.py` and the build's signing summary: ad-hoc signing on macOS.
- `framework/mpc_plugin.h` SDK-tools channel (`effVendorSpecific` with `kSdkToolsMagic`) and the matching `host_sim describe` / `host_sim state` commands.
- The stricter `tools/validate.py` (Q-Link geometry, desktop keys, presets).
