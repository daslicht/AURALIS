# Vital presets in this library — what they carry

Measured on the Force, read-only, in `Content/Presets` of the installed plugin
(`/media/FORCE SSD/VST2 Plugins/AnSolas - VST - Auralis`), 2026-12-04.

**425 `.vital` files**: 113 lie directly in `Content/Presets`, 312 inside the
preset folders (the banks the LIBRARY walks). Every one is plain JSON; the
metadata sits beside the `settings` block, not inside it.

## Fields

| Key | Where | What it holds |
| --- | --- | --- |
| `synth_version` | top level | the Vital version that wrote the file |
| `preset_name` | top level | the name Vital Desktop shows |
| `author` | top level | the sound designer |
| `comments` | top level | free text, `\n` for line breaks (the MW/PRESS notes) |
| `preset_style` | top level | the style Vital's browser files the preset under |
| `macro1` … `macro4` | top level | the four macro names |
| `settings` | top level | the 772 controls, wavetables, sample, LFOs, modulations |

## Styles

411 presets carry the `preset_style` key, one of them empty — 410 usable styles; 14 files have no key at all, so 15 presets would need an "Unknown" slot:

| Style | Count | | Style | Count |
| --- | ---: | --- | --- | ---: |
| Lead | 148 | | Experiment | 14 |
| Sequence | 75 | | Percussion | 11 |
| Bass | 50 | | Template | 4 |
| Pad | 47 | | Pluck | 3 |
| SFX | 37 | | FX | 1 |
| Keys | 20 | | *(empty)* | 1 |

The style is not the same axis as the name prefix the dice filters by: most
Lead presets start with `TS` (54) or `LD` (40), Bass is mostly `BS` (9) and only
8 start with `BA`, Pad splits into `PA` (10) and `PD` (8), Sequence is mostly
`SE` (34), Keys `KY` (5), and SFX is mostly `TS` (21) with `SF` (11).

## Comments

- 177 presets carry a comment (42 %), 248 have `"comments": ""`.
- Lengths: minimum 0, median 0, third quartile 20, maximum 282 characters.
- They are performance notes, not descriptions: 10 name a mod wheel
  (`MW: Filter`), 4 name the aftertouch pressure (`PRESS: Sustain Amp`).
  Example: `Mallet sound.\nPRESS: Sustain Amp.\nMW: Vibrato`.

## Authors

No preset has an empty author. The largest groups: Sonicspore 118,
Dash Glitch 100, Nate Raubenheimer 64, Andersson Audio 32, Mute Production 31,
Yuli Yolo 10, Mr. Bill 8, Matt Tytel 7, then Navi Retlav, Level 8, Kyurumi and
Databroth with 6 each; the rest are smaller.

## Versions

`1.0.8` 104, `1.0.5` 100, `1.0.3` 64, `1.0.0` 50, `1.0.6` 46, `1.0.7` 32,
`0.8.6` 10, `0.8.5` 4, `0.8.1` 4, `1.5.5` 2, plus nine older singles. The engine
already translates the newer stack types on import (see `CHANGELOG.md`, 1.5
stack IDs).

## What AURALIS does with them

- The LIBRARY lists file names and the dice filters by the name prefix
  (`BA`, `PA`, …). It does not read `preset_style`, and it never shows
  `comments` anywhere.
- `0.0.33`/`0.0.34` keep both when a preset is saved: they travel in the project
  chunk and are written back beside `preset_name`. Before that, **SAVE wrote
  `"comments": ""` and no `preset_style`**, so the first save erased the notes
  and the style.
- A project reload and INIT keep or clear them with the other preset metadata.

## What could come next

1. **Done in 0.0.36: the dice and the LIBRARY list filter by style.** A
   sound's category is now `preset_style` from its own file, read once into
   `Content/PresetStyles.json` (path, size, write time, style), so the Force does
   not parse 425 files at every start. A second cell or a picked-card browser
   page that browses by style would still be cheap on top of that index.
2. **Show the comment when a sound loads** — it is already parsed at load, so
   the status line could print the first line (`MW:`/`PRESS:` notes are short).
   The four status cells hold 28 characters each; a comment needs the second
   line or a scrolling field.
3. **Search by style/comment** in the browser would need an index: parsing 425
   files on every folder open is too slow on the Force; the loader already
   walks them once for the list, so a small cache beside `Favourites.json`
   (`name`, `style`, `comment` first line) would be the place.

The number that matters for (1): 410 of 425 presets have a usable style today, and
15 would need an "Unknown" slot (14 without the key, one with an empty string).
