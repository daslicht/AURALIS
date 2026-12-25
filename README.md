# Auralis

Auralis is a fork of [vitaleon](https://github.com/Andersson-Audio/vitaleon) by AnSolas, with a focus on performance instead of eye candy.

The current vitaleon version is very slow on the Akai Force. That is why this fork exists.

## Changes from vitaleon

- **Random load and favourites by MIDI.** A MIDI note triggers the dice (random preset load), and a second note toggles the favourite of the loaded sound. Both notes are learned in the plugin and kept in `MidiLearn.json`.
- **Focus on every control.** In vitaleon the controls are laid out for the 8 Q-Links only. In Auralis every control can get the focus, and the data wheel of the Akai Force can change it.

## Status

Work in progress. Tested on the Akai Force only. Suggestions are welcome.

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE).
