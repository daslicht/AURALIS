# Vital preset compatibility

Auralis uses the publicly available Vital **1.0.6** synthesis source. It is not a reimplementation of later Vital versions. A sound that imports can be represented by this engine; that is not a promise that it sounds identical to the same preset in a current Vital release.

## What can be loaded

| File | Use |
|---|---|
| `.vital` | Single sounds |
| `.vitalbank`, `.zip` | Banks. Only the index is read when a bank is opened; a sound is unpacked when it is loaded. |
| `.vitaltable`, `.wav` | Wavetables. WAV files are read as frames of 2048 samples, up to 256 frames. |
| `.vitallfo` | LFO shapes |
| `.wav` | Samples, PCM or float, 8 kHz to 384 kHz, up to 4,194,304 frames per channel |

Embedded wavetables, samples, the eight LFO curves and all 64 modulation mappings of a sound are stored with the Force project. A saved project does not need the original files any more.

The four macro names a sound carries (`macro1`…`macro4`, renamed in Vital Desktop) are read as well and shown as the names of the macro knobs. Each name is trimmed to one line and to 18 characters, the width of one HOME cell; a sound without names, INIT and older projects keep the names the controls were built with.

## How newer presets are handled

The importer loads everything this engine can represent and tells you what it left out. A sound with omissions shows **Loaded with changes** and the first reason in the status line.

- **Newer spectral morph modes** (numbered 12 and above) do not exist in this engine. That oscillator loads without spectral morphing; it is never mapped to a different mode.
- **Spectral phase** settings other than the default are ignored.
- **Modulation ramps** from Vital 1.6 are ignored. Sounds that leave them at their minimum are unaffected.
- **Unison stack types** from Vital 1.5 are translated to this engine's numbering, including Three Octaves and Subharmonics.
- **LFO Point Cycle** is supported.
- **Unknown settings**, modulation sources or targets are skipped.

## What is rejected

A file is refused, and the current sound stays untouched, when:

- it was saved by a Vital version before 1.0,
- a value lies outside the range of a control this engine has,
- the file or bank is damaged, or
- a sample is longer than the limit above.

## Settings applied on import

Every imported sound starts at **1x oversampling** and with at most **eight voices**, because most presets are saved with 2x oversampling and the processor of the Force is small. Oversampling can be raised under HOME > VOICES and is saved with the project; eight voices is the limit of the voice control. The preset file itself is never changed by loading it.

## What can be written

**LIBRARY > SAVE** writes the sounding state back to the `.vital` file the loaded sound came from. The file describes the sound as it plays here and carries what a Vital preset carries: every control value, the tempo, the 64 modulation routes with their sources, targets and mapping curves, the eight LFO shapes, the three wavetables and the embedded sample. It names `1.0.6` as its synth version and the 1.0 numbering for unison stacks, which is what this engine stores.

`preset_name`, `author`, `comments` and `preset_style` are kept from the loaded sound, and the four macro names are written beside the preset name, as Vital does, so a file saved here opens in Vital with the same names and notes.

The Force has no text field and no file dialog, so three rules follow:

- **A sound from a bank cannot be replaced.** SAVE stops with `Save failed: a preset inside a bank cannot be replaced.`
- **A built-in sound or a sound from a project file** has no `.vital` file on disk. SAVE writes it to `Content/Presets/User/<name>.vital`; the name comes from the loaded sound.
- **Oversampling** is written as it stands. A sound saved with raised oversampling keeps that value in the file, while this plugin reads every preset back at 1x.

## Not available

- Text-to-wavetable, online services and account downloads
- Custom tuning files
- FLAC and MP3
- Writing a `.vitalbank` (single `.vital` files only)
- The desktop interface, the 3D wavetable view and the wavetable component editor
