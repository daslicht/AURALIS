# Building Auralis

Auralis is built with Akai's MPC Plugin Builder SDK. The SDK compiles the 32-bit and 64-bit ARM libraries for the MPC, a native library for tests on the build computer, and with `--desktop` the libraries for the MPC software.

## 1. Get the SDK snapshot and patch it

Auralis uses MPC Plugin Builder SDK **1.2-dev** (`.sdk/VERSION`). It includes the desktop/VST2 build, local MPC software installer, preset tools and signing support, along with the newer UI preview and desktop layout tools.

`.sdk/` holds the SDK as a local, git-ignored copy. It is not part of this repository, so a fresh clone needs the matching SDK snapshot copied there. Keep the Auralis patch applied; the unmodified SDK does not provide the state-restore and dynamic-program hooks Auralis requires.

To work inside an SDK checkout instead, put this repository at `plugins/Auralis` in the SDK folder and apply the patch:

```
git clone https://github.com/daslicht/AURALIS.git plugins/Auralis
git apply plugins/Auralis/sdk-patches/sdk-local-changes.patch
```

The patch adds hooks to the SDK framework that Auralis needs (state restore as one transaction, a program list that can change, parameter writes without callbacks). [sdk-patches/README.md](sdk-patches/README.md) explains each change. Without it Auralis does not compile.

Follow the SDK's own `GETTING_STARTED.md` to install its toolchain.

## 2. Build

From this repository, with `.sdk/` as the SDK:

```
python3 tools/build.py . --desktop
```

`tools/build.py` is the Auralis build entry point. Every run increments the last number of the plugin version in `plugin.json` (for example 0.0.42 → 0.0.43), regenerates all skins so the `AURALIS <version>` label on the HOME tab and the other version lines show the new number, runs the skin checks, and then calls `.sdk/tools/build.py` with the same options. Calling `.sdk/tools/build.py` directly still works, but leaves the HOME label at the previous version until you bump `plugin.json` and run the generator yourself.

That writes `build/AnSolas - VST - Auralis/` with the two ARM libraries for the MPC — and with `--desktop` also the four desktop libraries (macOS arm64 and Intel, Windows Intel and ARM), which the output `plugin.json` lists as `macOS-arm64`, `macOS-intel64`, `windows-intel64` and `windows-arm64`. A build without `--desktop` removes those libraries and their keys again. The native test library is separate, at `build/native/auralis.dylib`. A full `--desktop` build takes about 80 seconds on Apple silicon (measured).

The desktop libraries need MPC software 3.10.2 or later. Built on a Mac, the macOS bundles are ad-hoc signed; the Windows DLLs and the ARM libraries are unsigned, which is how the MPC and the MPC software load them. Off a Mac the build summary says which of the four are signed and which are not. The desktop builds have not been tested in the MPC software yet; the ARM libraries are the tested target.

Inside an SDK checkout, from the SDK folder, the same command is `python3 plugins/Auralis/tools/build.py --desktop` (the wrapper finds the SDK two levels above the plugin).

The result is ready to copy into `VST2 Plugins` on a drive, or to install into the MPC software with `python3 .sdk/tools/mpc_local.py install .` (MPC 3.10.2 or later), then *Tools > Rescan 'External' Plugins*.

## 3. Tests

All from the project folder. They need a C++17 `clang++` or `g++` and Python 3 with Pillow. `tests/run_full_checks.py` looks for the SDK two levels above the project, which is the layout inside an SDK checkout; from this repository point `MPC_SDK` at `.sdk`, as the first row below does.

| Command | What it checks |
|---|---|
| `MPC_SDK=$PWD/.sdk python3 tests/run_full_checks.py` | The plugin through its exported entry point: import, banks, library, state save and restore, graphs, matrix, CPU guard |
| `python tools/check_surface.py` and the other `tools/check_*.py` | The generated skin: bindings, step counts, touch targets, duplicates, no baked run-time lists |
| `python tools/check_skin_refs.py` | Every image the eight shipped TUI documents name exists, for both layouts and all themes, not only the active one |

The SDK's `host_sim <plugin> test` exercises the native library. It plays with every parameter, including `library_save`, and can rewrite `Content/Presets/User/Init.vital` in the folder it runs against; set `MPC_PLUGIN_FOLDER` to a copy if the tree has to stay clean. With a real `Content/` installed it can also report an extra failure on a status proxy (for example `display_load_text_0`); that is a timing artefact, not a state loss.

## Content

A build made from this repository has an empty `Content` folder apart from short notes: the factory wavetables and sounds of the official release are not part of the source and may not be redistributed (see [FACTORY-CONTENT-LICENSE.txt](FACTORY-CONTENT-LICENSE.txt)). The plugin works without them; it starts with one sound named Init and loads any Vital preset, bank or wavetable you add.

## The skin

`skins/TUI.json` (MPC) and `skins/TUI - Force.json` (Force) are generated by `tools/generate_surface.py`, with their images and the Q-Link maps `skins/Q-Links.json` and `skins/Q-Links - Force.json`. The generator reads `build/params.json`, which a build writes. So: build once, run the generator, run the `check_*.py` tools, build again. Do not run the generator while a build is compiling; it also writes `src/SurfaceMap.h`, which the plugin compiles in, so a changed slot list needs the second build.

```
export PYTHONPATH=tools:.sdk/tools
python tools/generate_surface.py                                           # MPC, 1000 px safe area
VITALEON_VARIANT=force VITALEON_SAFE_RIGHT=1256 python tools/generate_surface.py
```

It also rewrites `tools/surface-pages.json` and `tools/button-captions.json`, both of which are committed. Both layouts are generated in blue; `tools/generate_skin_variants.py` derives `TUI Gold.json` / `TUI - Force Gold.json` and the `gold-*.png` set from them. `tools/generate_skin_plain.py` writes the third, image-free skin `TUI Plain.json` / `TUI - Force Plain.json` with generic host controls only, plus its native Q-Link maps `Q-Links Plain.json` / `Q-Links - Force Plain.json`. `tools/select_skin.py blue|gold|plain` copies the chosen variants over the active TUI and Q-Link files. All variants ship in `Plugin Skins`, because the plugin's **APPEARANCE** page switches the device between them without a rebuild: it stores the choice in `Skin.json` and copies the chosen variant (and its Q-Link maps) over the active skin at the next load. `LiveGraphics.json` stores the persistent graph preference; `tools/deploy-force.sh` keeps both settings beside `Content/`, `Favourites.json` and `MidiLearn.json`.

`python tools/check_skin_refs.py --prune` runs after `select_skin.py` and before the second build: it proves all eight shipped TUI documents can draw every image they name and deletes the caption images none of them uses. It prunes `nav-*.png` / `gold-nav-*.png` only, because the Force layout reads images the MPC run produced.

The eight TUI documents and six Q-Link maps are written minified, with no spaces or newlines (`tools/skin_json.py`). The values, key order and repeated keys are the same as in the SDK's indented output; only the whitespace is gone (0.0.47: `TUI Gold.json` went from 4.7 MiB to 2.1 MiB). `generate_surface.py` also leaves out the local definitions and `replacementStrings` entries that no tab or definition can reach, because the host never reads them. `python tools/check_skin_json.py` (run by `tools/build.py`) proves all eight TUI documents and six Q-Link maps are in canonical minified form, every custom component has a definition, and no definition or choice list is dead.

The checks below audit one skin at a time:

```
VITALEON_SKIN="skins/TUI - Force.json" VITALEON_SAFE_RIGHT=1256 python tools/check_surface.py
```

Without `VITALEON_SKIN` they read `skins/TUI.json` and a 1000 px right edge.

## Preset categories

The random preset's categories come from `Content/PresetCategories.json`, which ships with the build and stays on the Force like the presets: the deploy keeps `Content/`. The file lists the categories after `All`, the filter itself, which is always the first slot and is not listed; a category is a Vital style, the `preset_style` tag in the preset's own file, compared whole and without case. The nine styles Vital writes ship as the built-in list: `Bass`, `Lead`, `Keys`, `Pad`, `Percussion`, `Sequence`, `Experiment`, `SFX`, `Template`.

```json
{"categories": ["BA", "PA", "PAD", "LD", "SFX"]}
```

The plugin reads the list when the instance is created, not while it runs, so an edited file needs no build: change it, then remove and re-add the plugin on its track (or restart the MPC) and the category cell shows the new list. The cell is an int whose range is exactly the file's list (read before the cell is created); one data wheel click moves it exactly one category, and `formatValue()` prints the name. The host itself turns every parameter as a continuous 0..1 value and moves it 1/100 of the range per click, so `host_sim dump` reports this parameter as `float` although its descriptor says `int`: the dump infers kinds from the display text, and the text only changes when the plugin's list step turns a click into a whole category. The MPC steps one category per click because the plugin turns the host's 1/100 turn, not because the skin names the steps; a write a whole slot away is the host putting an entry in (a project restore) and stays absolute. A project saved with a longer list is clamped in `FullLibrary.inc`, and a missing, broken or unusable file keeps the built-in nine styles. An entry that is not a run of letters, `All`, and a duplicate are ignored. The skin does not bake the names: `tools/generate_surface.py` leaves this parameter out of `replacementStrings`, and `tools/check_dynamic_selectors.py` fails if they ever come back.
The plugin reads each loose preset's `preset_style` once, on the service thread when the instance is created (the Force measured 5.2 s cold, so the host does not wait), and keeps it in `PresetStyles.json` beside `Favourites.json` (a preset's path, its size and write time, and its style): the next start reads only a new or changed preset, a missing or broken index is rebuilt, and `Content/` survives a deploy. A sound inside a `.vitalbank` archive gets its style from its own entry (the first 16 KiB are unpacked), so the named banks filter like the loose presets; a long comment cannot hide the tag, because the reader stops at the settings rather than at a fixed size.

If the hardware turns out not to print the slot's name (the value cell stays a number), the same parameter can drive a tap-to-cycle readout instead; the list, its parsing and the filter stay as they are.

## Parameter rules

The plugin has 2084 parameters. Projects store them by ID. Never change the ID, order or meaning of an existing parameter and never change the plugin's unique ID. New parameters are appended at the end.
