# Auralis

Auralis is a fork of [vitaleon](https://github.com/Andersson-Audio/vitaleon) by AnSolas, with a focus on performance instead of eye candy.

The current vitaleon version is very slow on the Akai Force. That is why this fork exists.

## Changes from vitaleon

- **Performance.** The oscillator images are off by default, and the plugin does no display work while they are off. Repeated engine work in each render block is skipped.
- **Focus on every control.** In vitaleon the controls are laid out for the 8 Q-Links only. In Auralis every control can get the focus, and the data wheel of the Akai Force can change it.
- **Random load and favourites by MIDI.** A MIDI note triggers the dice (random preset load), and a second note toggles the favourite of the loaded sound. Both notes are learned in the plugin and kept in `MidiLearn.json`.
- **Preset library.** A favourites list with a heart, a random preset that never repeats a sound until all have played, and a filter by category (the preset's style tag). The browser follows the loaded sound. The category list is `Content/PresetCategories.json`.
- **Save.** LIBRARY > SAVE writes the sound back to the loaded `.vital` file.
- **Skins.** Blue, gold and an image-free plain skin, switchable inside the plugin.
- **Macro names.** The macro names a preset carries are shown on HOME.

## Status

Work in progress. Tested on the Akai Force only. Suggestions are welcome.

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE).
