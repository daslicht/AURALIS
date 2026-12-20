# Auralis

A wavetable synthesizer plugin for Akai MPC and Force standalone, by AnSolas.

Auralis runs the sound engine of Matt Tytel's Vital 1.0.6 (GPLv3) inside the MPC's plugin format, with a touch interface built for the MPC screen. It is an independent project and is **not affiliated with or endorsed by Matt Tytel or Vital Audio**.

**Download:** the ready-to-install package, with the factory wavetables and sounds, is on [dreyandersson.com/vitaleon](https://dreyandersson.com/vitaleon/). This repository holds the source code.

- Three wavetable oscillators, a sampler, two voice filters, six envelopes, eight LFOs, four random sources, four macros
- A 64-route modulation matrix shown as a table: source, amount, target
- Nine effects: distortion, chorus, flanger, phaser, delay, reverb, compressor, EQ, filter
- Imports Vital presets (`.vital`), banks (`.vitalbank`, ZIP), wavetables (`.vitaltable`, WAV), LFO shapes (`.vitallfo`) and WAV samples; a bank preset's embedded wavetables and sample load with it and appear by name in the pickers, and matching files in the same bank or pack are selected
- The release package adds 32 factory wavetables and a bank of 32 factory sounds
- Live oscillator and LFO graphs, Q-Link mapping per page, host tempo sync
- Two skins: the MPC layout, and a wider layout for the Akai Force that the firmware picks automatically. Both come in blue and gold; **HOME > APPEARANCE** switches between them on the device

## Status

Version 0.0.1. This is a young project.

| | |
|---|---|
| Tested on | MPC Live II with MPC OS 3.10.1 and an Akai Force, the 32-bit build |
| Not tested | Other MPC and Force models. The package also contains a 64-bit build that has not run on a device yet. |
| Requires | MPC OS 3.10.1 or later with **Enhancements (Beta)** and **External Plugin Support** switched on |

If you try it on another model, a report of what works is welcome.

## Install

Download the release ZIP from [dreyandersson.com/vitaleon](https://dreyandersson.com/vitaleon/), unzip it and copy the folder `AnSolas - VST - Auralis` into a folder named `VST2 Plugins` at the top level of a drive the MPC can read. The MPC's internal storage is the recommended place. Full steps in English and German: [INSTALL.md](INSTALL.md).

## First steps

1. Create a plugin track and choose **Auralis** under External Plugins.
2. The plugin starts with the first factory sound loaded. Pick another in the MPC's **PRESET** list: it holds the 32 factory sounds (BA bass, LD lead, PD pad, KY keys, PL pluck, SQ sequence, FX).
3. The footer switches between HOME, OSC, FILTER, ENV, LFO, FX and OTHER; on the Force, LFO and OTHER share the MOD tab. Each group has its pages across the top. **HOME > APPEARANCE** (the cog on its tab) holds the page settings: the blue, gold or plain skin (the choice is saved in `Skin.json` next to the plugin and drawn the next time the plugin loads, so remove and re-add it on the track or restart the MPC to see it), LIVE GRAPHICS, OSC IMAGES and the two MIDI learns. **LEARN RANDOM** binds the dice to a MIDI note (any channel): that note then deals the next card instead of sounding. **LEARN FAV** binds a second note that switches the favourite of the loaded sound. Each learned note reads under its button, and both are stored in `MidiLearn.json` next to the plugin, so every new instance starts with the same remote controls.
4. **HOME > LIBRARY** opens in the plugin's `Content/Presets` folder. **PRESETS** jumps back to that folder from anywhere. The bent arrow goes up one level and stops at the plugin `Content` root, so the `Content/Banks` folder is reachable (choose `All` in CATEGORY to see folders). **OPEN** enters a folder or bank, and a sound loads when the data wheel rests on it. After a successful plugin-initiated preset load, the browser follows that sound: it opens the containing folder or bank when needed and frames the loaded row. The dice deals a random preset, never repeating one until every installed sound has played. The **CATEGORY** cell between FAVS and INIT picks a Vital style: a sound's category is the `preset_style` in its own file (`Bass`, `Lead`, `Keys`, `Pad`, `Percussion`, `Sequence`, `Experiment`, `SFX`, `Template`), so `All` deals every installed sound and a style only the sounds whose file names it (`BA Acid Reso` is `Bass` although its name starts with `BA`; a sound without the tag is dealt by `All` alone). A category filters the dice and rebuilds the list from page one. The list shows matching presets in the current folder and its subfolders, and FAVS narrows those results to favourites. The path below the list shows where the search starts. Choose `All` to see folders again. The list itself is `Content/PresetCategories.json`: edit it, then remove and re-add the plugin on its track (or restart the MPC) and the cell shows the new styles — no build is needed. A category without sounds reports `No presets in this category.`. With FAVS on, the dice deals only hearted presets and reports when there are none, or `No favourites in this category.` when none of the hearts match the chosen style.
The style tags are read from the preset files on the service thread when the instance is created (a warm index comes up front; if no category is set the LIBRARY shows `All` until that read is done and refreshes once — setting a category or a bank reads it then and filters the list at once); `PresetStyles.json` beside `Favourites.json` caches each loose preset's style with its size and write time, so only a new or changed preset is read again. Deleting that file is safe: it is rebuilt. A sound inside a `.vitalbank` archive gets its style from its own entry too (the first 16 KiB are unpacked, not the wavetables), so the named banks filter like the loose presets; an entry without the tag is dealt by `All` alone. A long comment cannot hide the tag: the reader stops at the settings, not at a fixed size. The heart in front of OPEN/LOAD marks a preset as a favourite; the **heart button** switches the LIST to a view of the hearted presets only — its heart is an outline while the filter is off and fills while it is on (with `All` selected, the first field of the bottom line shows the number of favourites). The bottom line under the list shows the place you are in and, next to it, the sound that is loaded; in that view the LIST works like the wavetable list: the page cell is a wheel, one click is one favourite, the highlighted row is where LOAD takes the sound from, and the page follows the cursor. With FAVS off the same wheel walks the drive browser: a tap on a row gives the list the data wheel and puts the cursor on that row (there is no separate wheel tile), the frame follows the entry, and a sound under the resting wheel loads; the data wheel push opens or loads the entry the frame stands on. The hearts follow the rows the list shows: a drive, folder or bank carries none, a preset an outline until it is marked. Favourites are stored in `Favourites.json` next to the plugin (key: the preset's path inside `Content/Presets`, or `<bank> / <entry>` for an archive), so they survive projects and reboots; a renamed preset file loses its heart.
5. **OTHER > MATRIX** holds the modulation routes. PICK on a row opens the target chooser.
6. Macros 1 to 4 are assigned in every factory sound. [FACTORY.md](FACTORY.md) lists all tables, sounds and macro names. A `.vital` preset carries a name for each of its four macros (renamed in Vital Desktop); Auralis shows those names on the HOME knobs, in the Q-Link strip and in the matrix, cuts them to one cell (18 characters), keeps them with the MPC project and writes them back on SAVE. Only named inside a preset, because the MPC and the Force have no text field.

Save your edits with the MPC project. The plugin state, including imported tables and samples, is stored in the project.

**LIBRARY > SAVE** writes the sounding state back to the loaded `.vital` source file, replacing the original in its current folder. It saves everything a Vital preset holds: its 772 controls, the three wavetables, the sample, the eight LFO shapes, the 64 modulation mappings, and its comment and style (kept from the file it was loaded from). Presets inside `.vitalbank` archives cannot be overwritten directly. The browser refreshes the source folder after a save; the host's PRESET list is fixed when the plugin is created and reflects file changes after a restart.

## Performance

The MPC has a small processor for a synth of this size. Auralis is set up around that:

- A sound has at most eight voices. Imported sounds start at 1x oversampling, which can be raised under **HOME > VOICES**.
- The effect chain runs on a second processor core. This adds 128 samples of latency, which is reported to the MPC.
- Effects whose mix sits at zero behind a macro are skipped until the macro opens them.
- If the audio load stays too high, the plugin lowers the voice limit in pairs and raises it again when the load falls.

On the test device, at buffer size 128, one held note of a heavy third-party preset used about 30 % of the audio block time. Dense sounds with many unison voices and long chords can still overload the device.

## What it does not do

- Features added to Vital after 1.0.6. Newer spectral modes are switched off on import, and the import tells you so. Details in [COMPATIBILITY.md](COMPATIBILITY.md).
- The original desktop interface, the full wavetable editor, text-to-wavetable, custom tunings.
- FLAC or MP3 files. Samples and wavetables must be WAV.
- Saving sounds back to `.vital` files. Sounds are saved with the MPC project.

## Factory content

The release package contains 32 factory wavetables and a bank of 32 factory sounds, created by Drey Andersson. The wavetables are synthesised; no samples or ROM data are used. Each sound is built on one of the tables. [FACTORY.md](FACTORY.md) lists them.

The factory content is **not part of this repository and not under the GPL**. You may use it with Auralis and in your own music; you may not redistribute it or ship it with another product. If you make your own port or build, please create your own wavetables and sounds. Terms: [FACTORY-CONTENT-LICENSE.txt](FACTORY-CONTENT-LICENSE.txt).

## Build from source

Auralis builds with Akai's MPC Plugin Builder SDK plus a small patch. See [BUILDING.md](BUILDING.md).

## Licence

The Auralis program, meaning everything in this repository, is free software under the **GNU General Public License, version 3 or later**. See [LICENSE](LICENSE) and [THIRD-PARTY.txt](THIRD-PARTY.txt).

The factory wavetables and factory sounds in the release package are a separate work with their own licence, [FACTORY-CONTENT-LICENSE.txt](FACTORY-CONTENT-LICENSE.txt). All rights in them are reserved.

The source of the sound engine is Vital by Matt Tytel, https://github.com/mtytel/vital. "Vital" is a trademark of its owner. This project uses the name only to say where the engine comes from.

History of changes: [CHANGELOG.md](CHANGELOG.md).
