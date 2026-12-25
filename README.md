# Auralis

Auralis is a fork of [vitaleon](https://github.com/Andersson-Audio/vitaleon) by AnSolas, with a focus on performance instead of eye candy.

The current vitaleon version is very slow on the Akai Force. That is why this fork exists.

## Download

Ready builds are on the [Releases](https://github.com/daslicht/AURALIS/releases) page. Unzip the release ZIP and copy the folder `AnSolas - VST - Auralis` into `VST2 Plugins` at the top level of a drive on the Force. The internal SSD appears as `/media/<name>`, where `<name>` is the name you gave the drive; on my Force it is `FORCE SSD`, so the place is `/media/FORCE SSD/VST2 Plugins`. That is all: no SSH, no build and no extra tool is needed. See [INSTALL.md](INSTALL.md) for the steps and the switches on the Force.

## Changes from vitaleon

- **Performance.** The oscillator images are off by default, and the plugin does no display work while they are off. Repeated engine work in each render block is skipped.
- **Focus on every control.** In vitaleon the controls are laid out for the 8 Q-Links only. In Auralis every control can get the focus, and the data wheel of the Akai Force can change it.
- **Random load and favourites by MIDI.** A MIDI note triggers the dice (random preset load), and a second note toggles the favourite of the loaded sound. Both notes are learned in the plugin and kept in `MidiLearn.json`.
- **Preset library.** A favourites list with a heart, a random preset that never repeats a sound until all have played, and a filter by category (the preset's style tag). The browser follows the loaded sound. The category list is `Content/PresetCategories.json`.
- **Save.** LIBRARY > SAVE writes the sound back to the loaded `.vital` file.
- **Skins.** Blue, gold and an image-free plain skin, switchable inside the plugin.
- **Macro names.** The macro names a preset carries are shown on HOME.

## Presets

Auralis reads Vital presets (`.vital`), banks (`.vitalbank` and ZIP), wavetables and LFO shapes. LIBRARY > SAVE writes `.vital` files that name `1.0.6` as their synth version, so Vital Desktop opens them with the same macro names and notes. What loads, what is left out and what gets written is in [COMPATIBILITY.md](COMPATIBILITY.md).

## Build and deploy

Auralis is built with Akai's MPC Plugin Builder SDK 1.2-dev. Copy the SDK to `.sdk/` and apply the patch in `sdk-patches/` (without it Auralis does not compile). Then, from the repository:

```
python3 tools/build.py .
```

This writes the ready plugin folder to `build/AnSolas - VST - Auralis/`. Add `--desktop` to also get the desktop VST2 libraries. Details on the SDK, the build and the tests are in [BUILDING.md](BUILDING.md).

To install your own build, copy that folder into the `VST2 Plugins` folder of a drive on the Force (see above and [INSTALL.md](INSTALL.md)).

Or deploy over SSH with the helper script:

```
tools/deploy-force.sh
```

The script replaces the plugin folder on the Force, keeps `Content/` and the runtime files (`Favourites.json`, `MidiLearn.json`, `LiveGraphics.json`, `Skin.json`, `PresetStyles.json`), and compares every shipped file with the build after the upload. It stops before the upload when the build is older than the sources or does not match `plugin.json` and `skins/` in the repository.

- `tools/deploy-force.sh --reboot` also reboots the Force and waits until it is back.
- `tools/deploy-force.sh --verify` only compares the installed plugin with the build.
- `tools/deploy-force.sh --dry-run` only shows what would be copied.
- Defaults: host `192.168.178.23`, SSH key `~/.ssh/akai-force`, drive `/media/FORCE SSD` (the name of my internal SSD; your Force can use another name). Change them with `VITALEON_FORCE_HOST`, `VITALEON_FORCE_KEY` and `VITALEON_FORCE_DRIVE`.

## Status

Work in progress. Tested on the Akai Force only. Suggestions are welcome.

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE).
