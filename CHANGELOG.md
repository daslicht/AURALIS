# Changelog

## 0.0.42

- **A preset load renders eight warm notes instead of 32**: `warmGraph()` plays notes through the voice clones so the first real note finds them warm, but the VOICES control ends at eight and the clones themselves already exist from the constructor. The other 24 notes were rendered at every load for nothing.
- **The voice limit is applied only when it changes**: `syncFullControls()` ran `setPolyphony()` in every render block, and that walks the active voices and grows the voice clones. A cached number now skips the call while the limit stays the same.
- **The status-update switch is applied only when it changes**: the render block called `setStatusUpdatesEnabled()` (which also enables or disables the peak meter) in every block, with the same value most of the time.
- **The proxy readouts refresh every fourth block, not in every block**: the banks, the nine effect slots and the routing page were about 80 parameter writes per block, purely for the display. A changed page still refreshes at once.
- **The effect ring is copied in two runs, not one modulo per sample**: the audio thread's read and the worker's write both used `% kFxRing` for every sample; the ring wraps once at most.

## 0.0.41

- **The LIBRARY list now re-filters on screen when the category changes**: the rows' texts are readouts, and publishing their values never told the host, so it kept painting the old names until something else asked it to redraw (the bank switch did, the category did not). `refreshLibrary()` now asks for a display update, and the service loop sends it outside the engine park, so a held note keeps playing while the list changes.

## 0.0.40

- **A first start that is left alone also reads the styles**: the scan runs before the service thread exists, so its request was dropped and a plugin nobody touched never read them (found by a cold probe). The constructor asks again once the thread is up.
- **Setting a category filters the LIBRARY list right away, even on the first start**: when the styles are still being read (0.0.39 left that to the service thread), turning the category cell now reads them on that turn and filters the list at once, instead of showing `All` until the background read is done. A bank switch does the same. The two reads (host and service thread) are serialised, so they cannot write the index at the same time. The checks set a category on a cold instance and prove the list is filtered without forcing a read first.

## 0.0.39

- **The first start no longer waits for the styles**: the Force measured 5.2 s cold for the 425 presets (67–70 ms warm, 4 KB 20 ms), and that read ran inside the plugin's construction. The index is now read on the service thread after the plugin is ready, and the LIBRARY refreshes once when it is done; until then the list shows `All`. A warm index (unchanged size and write time) is still read up front, and the checks drive the read directly (`testScanStyles`).
- **A long comment inside a `.vitalbank` entry cannot hide its style any more**: the archive reader asked for a fixed 16 KiB while the loose reader stopped at the settings; it now grows 16 KiB → 64 KiB → 256 KiB → 1 MiB until `"settings"` or the end of the entry, so the two paths agree.

## 0.0.38

- **The named banks filter by style too**: a sound inside a `.vitalbank` archive gets its style from its own entry — the first 16 KiB are unpacked without the bank's wavetables — so the LIBRARY's named banks and the dice show only the chosen style like the loose presets. An entry without the tag stays in `All`.
- **A long comment cannot hide the style**: the reader stops at the settings instead of a fixed size, so a preset whose comment pushes `preset_style` further down is not cached as typeless forever; a comment that names the key with quotes (escaped) no longer fools it, and the last unescaped tag wins. The check covers a comment containing `\"preset_style\":\"Lead\"` in front of the real `Bass`.

## 0.0.37

- **The style index lives beside the plugin, not in Content**: a build that ships a Content folder wrote its own one-preset index over the device's, so the next start read only Init and had to rebuild while the LIBRARY waited. `PresetStyles.json` now sits next to `Favourites.json`, which a deploy keeps like the other runtime files, and it is ignored by git; deleting it is still safe.

## 0.0.36

- **A sound's category is its style, read from its own file**: the dice and the LIBRARY list — the hearts view too — now filter by the `preset_style` tag in the preset (Vital's nine styles) instead of the name prefix, so `BA Acid Reso` is a Bass sound and a preset without the tag belongs to `All` alone. The LIBRARY rows and its page count narrow to the chosen category, the count reads `N in category`, the empty list says `No presets in this category`, and changing the category moves the list to its first page.
- **The styles are read once, not on every click**: `Content/PresetStyles.json` caches each loose preset's style with its size and write time, so only a new or changed preset is read again; a missing or broken cache is rebuilt, and a `.vitalbank` entry stays in `All` until it is installed loose.
- **A small list no longer confuses the wheel**: the host writes a category as 1/100 of the range, so a lone small turn moves exactly one entry whatever the list length, a whole slot is the host putting an entry in (a project restore) and stays absolute, and a drag follows the rounded travel — the travel of three slots of 1/9 truncated one entry short before.

## 0.0.35

- **INIT clears the author too**: the reset put the macro names, the sample, the comment and the style back, but kept the last preset's author, so an Init sound saved through AURALIS named another designer. The check now covers the author beside the notes.
- **The analysis counts a usable style correctly**: 411 of the 425 presets carry `preset_style`, but one is empty, so 410 name a style and 15 need an "Unknown" slot (14 have no key, one is empty).

## 0.0.34

- **The comment and the style survive a project reload and INIT** (fixes in 0.0.33): the chunk restore copied only `preset_name` and `author` from the project, so a reloaded project dropped the two new fields again and the next SAVE wrote them empty; INIT cleared the macro names, the sample and the curves but kept the previous preset's notes. All preset metadata now goes through one copy in `restoreAssets`, and INIT clears the comment and the style with the rest. The checks cover the project round trip and INIT.
- **A click past the file's list stays on the last category**: the clamp wrote the snapped slot into the list cache while the host counts from its own 1/100 write, so the next click read a jump and fell back to `All`. The cache keeps the host's write.

## 0.0.33

- **A Vital preset keeps its comment and its style when saved** (analysis of the 425 installed presets: 411 name a style, 177 carry a comment, up to 282 characters): loading a `.vital` preset kept only its name and its author, and **LIBRARY > SAVE** wrote `"comments": ""` and no `preset_style`, so the first save erased the author's notes and the style the preset was filed under. Both now travel with the project and are written back beside `preset_name`, where Vital keeps them.
- **The category section says what the host really sees**: the host turns every parameter as a continuous value (1/100 per wheel click) and `host_sim dump` therefore reports the category as `float`, although the SDK descriptor says `int`; the plugin's list step, not the skin, makes a click one category.

## 0.0.32

- **The category steps one entry per wheel click in both directions** (user report on 0.0.31: the cell toggled `All` -> `PAD` -> `All`): 0.0.31 cached the category the plugin had published, but the host turns an int like a continuous parameter and writes its own 1/100 step from the value it holds (0.01, then 0.02, then 0.03), so every step after the first looked like a step back from the whole category the plugin had snapped to. The category caches the host's raw write again, like the PRESET, SAMPLE, TABLE and LFO selectors, and only the list step turns it into a whole entry. The check presses the wheel like the host does: 0.01, 0.02, 0.03, a repeated report, the reverse turn and a jump.

## 0.0.31

- **One wheel click is one category, also when the host's turn is far smaller than a step** (user report on 0.0.30: the category did not advance per click): the list step compared the host's write with the last *raw* write, but the host moves from the value the plugin last told it, which is snapped to a whole category. On four categories a step is a quarter of the range while the host's turn is a hundredth, so the second click read as a jump and changed nothing, and a reverse click stepped forward. The category now caches the value it published, like the host does, so one click steps one category in both directions, a click past the file's list stays on its last category, and a jump (preset load, list change) stays absolute; the PRESET and SAMPLE selectors keep their own raw cache. The checks cover the click, a host that reports it twice, the reverse click, a drag and a jump.

## 0.0.30

- **The categories are a file, not a build** (user request): the random preset's categories (`All`, `BA`, `PA`, `PAD`, `LD`) no longer sit in `src/FullSynth.h`. `Content/PresetCategories.json` holds them, ships with the build and stays on the Force like the presets, and the plugin reads it when the instance is created — editing the file needs only removing and re-adding the plugin on its track or restarting the MPC, no build and no deploy. The cell is an int whose range is exactly the file's list, read before the cell is created; one data wheel click moves it exactly one category — the same list step the PRESET and SAMPLE selectors use — and the plugin prints the name in `formatValue()`, as the PRESET cell prints its sounds' names. The skin no longer bakes the names: the surface generator leaves this parameter out of `replacementStrings`, and the dynamic-selector check fails if they come back. A project saved with a longer list is clamped, so the cell never shows a slot no category stands for; a missing, broken or unusable file keeps the built-in list, and a name that is not a run of letters, `All` and a duplicate are ignored. The checks cover a file that reorders the slots, clamps a longer one and falls back. The shipped list is unchanged, so the dice, the status line and the checks behave exactly as 0.0.29 describes.

## 0.0.29

- **The category checks use the Force's own names**: the suite renamed its BA fixture to `BA Acid Reso` and now ships `LD Puffball`, so it proves that LD — the largest group, 40 of the 425 sounds — deals, that `PAD` never matches `PA`, and that a lowercase name (`ba acid reso`) still matches its category. PA holds no sound on the device, so it is the empty category the checks report on. The rule is `presetHasCategory()` in `FullSynth.h`, so the dice and the checks run the same function, and `categoryMatches()` compares in place instead of allocating a substring and an uppercase copy for every one of the 425 candidates on every dice press. The LIBRARY heart checks navigate by name instead of assuming a fixed number of presets per page, and the dice assertion accepts the unsupported fixture keeping its program slot. The tests' program counts moved with the extra sound (14 programs, 15 after a rescan), and the LD status line is asserted as well.

## 0.0.28

- **A preset category finds this library's sounds** (user report: choosing `BA` dealt nothing, though the bank holds BA sounds): the filter read the text in front of a sound's first `_`, which matches `BA_PsyBass1` but none of the installed names, so `BA` dealt nothing while `BA Acid Reso` and the other BA sounds sat in the bank. A category is now the run of letters a name starts with, compared without case: `BA Acid Reso` and `BA_PsyBass1` are both `BA`, `PAD Paradise` is `PAD`, and a name that starts otherwise, like the factory pads' `PD`, is dealt by `All` alone. The checks cover both separators and the case fold, and the cell, its parameter and the rest of the filter stay as 0.0.26 describes.

## 0.0.27

- **The GUI was blank on the Force** (user report of 0.0.26): the category cell wrote its focus frame as a JSON array (`"bounds": [0, 0, 120, 52]`) where every other component in every skin writes the `"x y w h"` string the SDK documents — the only value in 0.0.26 that is not the shape the rest of the file uses, and the host reads a skin as a whole. It writes the string now, `tools/check_surface.py` fails on any bounds object that is not one, and all six skins are regenerated. The category filter, its parameter and the cell stay as 0.0.26 describes.
- Deploy tooling only, nothing on the Force changes: `tools/deploy-force.sh` no longer trusts file times alone. It compares the build's `plugin.json` with the repository's, ignoring the four desktop keys a `--desktop` build appends, so a version, name or description edited without a rebuild stops the run before the upload; and it compares `skins/` with `Plugin Skins/` as a whole folder, so a repainted surface or a theme chosen with `select_skin.py` without the second build stops it too. Neither leaves a source or generator file with a newer time, which is all the two checks before them could see.

## 0.0.26

- **The random preset deals only sounds of one category** (user request): a new `Preset Category` parameter on LIBRARY (`All`, `BA`, `PA`, `PAD`, `LD`) filters the dice, in both modes — every installed sound or the favourites view. A sound's category is the text in front of the first `_` of its name (`BA_PsyBass1` is `BA`, `PAD_Paradise` is `PAD`), compared without case; a name without a prefix is dealt by `All` alone, and the factory pads (`PD`) belong to none of the five, so only `All` deals them. The filter is part of the deck's pool, so switching the category starts a fresh cycle and every sound of the category plays once before any repeats, exactly as `All` does. A category without sounds reports `No presets in this category.`, and one without matching hearts `No favourites in this category.`, instead of dealing.
- **The category is a step cell, not a dropdown** (user request): the MPC opens no ComboBox for a VST parameter (its list is empty), and a `MenuOverlay` list came up empty on the Live II, so the cell shows one line and the data wheel steps through the five categories while it has focus — the same discrete-step control the LIBRARY rows use for their table list. The command row makes room for it: DRIVES, UP, PREV and NEXT narrow to 140, 124, 68 and 68 px, the cell sits between FAVS and INIT (120 x 52 on the MPC, 150 x 52 on the Force, scaled with the row), every button keeps the 64 x 52 touch minimum and the row still ends at 976 on the MPC (on the Force it ends at 1220, inside the 1256 safe edge). The five labels come from the generated `replacementStrings`, so the host steps the parameter exactly as the skin lists it. If the hardware turns out not to step a text cell, the same parameter can drive a visible knob cell instead; the parameter, its parsing and the filter stay as they are.

## 0.0.25

- **The place line above the LIBRARY list is gone** (user request): the command row and the six rows move up into the band it stood in, so the rows are taller and no hole is left. The path reads at the bottom of the page instead, in front of the loaded preset — the line under the list shows only those two: the place (or the favourites count while the filter is on) and the loaded sound's name.
- **The browser's own messages are no longer drawn on LIBRARY** (user request): `Choose a drive`, `OPEN a folder, LOAD a sound`, `Loading sound...`, the page counter and the like still run inside the plugin but have no label any more; the checks now prove the page binds the path and the loaded name and leaves all four message readouts unbound.

## 0.0.24

- **UP and FAVS are icons** (user request): the favourites filter shows the favourite heart — a grey outline while the filter is off, filled in the favourite colour while it is on, exactly the curve and colours of the row markers — and UP shows a folder with two dots (`..`) inside, the browser's own word for the parent folder (no up arrow; measured at 1× so the dots do not merge into a dash). Entry names, touch targets and the `Up Folder` / `Favourites Only` parameters are unchanged. Row markers, the button and the dice share one heart curve and one colour, and the row markers are regenerated so the shipped pixels match it. The checks bind all four icon buttons (PREV, NEXT, UP, FAVS) on both layouts and fail if one of them stops drawing an icon asset.

## 0.0.23

- **PREV and NEXT are arrows** (user request): the two browser steps on LIBRARY show an up arrow for the previous bank and a down arrow for the next one instead of their captions, drawn in the same frame and ink as the dice and the other buttons. The entry names, the touch targets and the `Previous Files` / `Next Files` commands are unchanged, and the checks now bind both steps so a rename cannot slip through.
- Deploy tooling only, nothing on the Force changes: `tools/deploy-force.sh` proves its own work. After the swap it compares every shipped file (both binaries, `plugin.json`, `version.xml`, all skins) with the build and fails on a single difference, `--verify` runs that comparison alone, and `--reboot` waits for the device to actually drop, to come back with the plugin folder and to match again; a reboot that never happened is a failure, not a warning. A warm reboot that left the external drive unpresented used to pass as success.

## 0.0.22

- **The LIBRARY command row no longer carries INSTALLED** (user request). The seven remaining buttons take the width it left, so the row still ends at 992 and no hole appears where INSTALLED stood: DRIVES, UP, PREV, NEXT, the dice, FAVS and the two preset actions. The `Installed Banks` parameter keeps its index and stays in projects, but nothing draws or triggers it any more: the full bank list also comes back on a project load, and when a sound from outside the open bank is loaded.
- **The APPEARANCE page is narrower** (user request): the theme buttons, the two MIDI learns, their note readouts and the two hint lines sit in one column that ends where the third cell starts (688 px on the MPC, 860 on the Force) instead of stretching across the screen. The parameter row below keeps the slot grid every other page uses, because those three cells are the shared component.

## 0.0.21

- **The learned-note readouts keep their text short** (audit of 0.0.20): while a learn waits for a key, the readout under its button on APPEARANCE says `PLAY A NOTE` instead of a sentence that filled 177 of its 200 px, and the checks now fail if either note readout grows past 18 characters. The LIBRARY status line still spells out what a learn does.

## 0.0.20

- **The LIBRARY command row closes the hole the two learns left** (audit of 0.0.19): DRIVES, UP and INSTALLED take the freed width, so PREV, NEXT, the dice, FAVS, INIT and SAVE keep their places and the row still ends at 992. README names the APPEARANCE page for the learns and for the parameter browser.
- The skin check now proves that the moved learns and their readouts still bind their own parameters, and runs it on the Force document as well as the MPC one; the MIDI learn block on APPEARANCE derives its position from the theme column instead of a fixed 536 px.

## 0.0.19

- **The MIDI learns for the random preset and the favourite marker moved to the APPEARANCE page** (user request). `LEARN RANDOM` and `LEARN FAV` left the LIBRARY command row for the right of the skin theme block, and the note each one learned now reads under its own button instead of in the LIBRARY header line. The parameters, the one-shot write and the learned keys in `MidiLearn.json` are untouched: only the place on the screen changed. LIBRARY keeps DRIVES, UP, INSTALLED, PREV, NEXT, the dice, FAVS, INIT and SAVE; FAVS follows the dice, and the free band before INIT and SAVE separates the list commands from the preset actions.

## 0.0.18

- **The BLUE theme is complete again** (0.0.17 shipped it without its caption images): the cleanup of the unused caption images counted only the four documents that were active at the time, and after the gold theme was selected those all named the gold images, so the plain ones the BLUE variant still names were removed. All six shipped skins are generated again, and the cleanup now takes its reference set from every one of them.
- **`tools/check_skin_refs.py`** makes that class of mistake impossible to ship: it fails when any of the six skins names an image the folder does not have, for both layouts and both themes, not only the active one. `--prune` deletes the caption images no skin names and nothing else, because the Force layout reads images the MPC run produced.

## 0.0.17

- **The Q-Link frame keeps up with the APPEARANCE controls** (audit of 0.0.16): the controls on that page are unconditional since they left ADVANCED, but their frame was still gated on `UI Section`, so opening the page from a section other than the first drew the knobs without the outline that shows which Q-Link bank they belong to. Frame and controls now share one visibility.
- **The cog no longer renames every button asset**: a caption without an icon keeps the name it had before the icon existed, so the gear on the APPEARANCE tab does not change the file name of the other ~650 captions. That rename had doubled the skin folder (3617 → 6239 files); the unused caption images are removed, so the deploy payload is back to its old size.
- The checks now assert that **LIVE GRAPHICS really starts off** before they switch it on for the display measurements.

## 0.0.16

- **LIVE GRAPHICS starts off** (user request): both devices now boot with the live graphs disabled, which is the state that saves the engine's status work and the 30 Hz redraws. The switch on APPEARANCE turns them on; nothing else changed about the feature, and the checks that measure the displays switch them on first.
- **The APPEARANCE page has no title any more** (user request): the word in the page header is gone, and its tab button carries a cog instead, drawn into the button's own two state images — so the lit state still shows which page is open. `AURALIS <version>` moved to the top right of that page.

## 0.0.15

- **No product-specific default for LIVE GRAPHICS** (user request): `visualsEnabled()` and `waveVisualsEnabled()` answered "off" behind a `VITALEON_FORCE` branch that no build defines, so the code pretended a Force started with the graphs disabled while both devices started with them on. The dead branch and the dead default are gone; the switch on **APPEARANCE** is the only thing that turns the graphs on or off.

## 0.0.14

- **The APPEARANCE page is marked by a gear** (user request): the word in the page header is gone and a cog icon stands there, with the version line beside it. The tab button keeps its caption, because the Force's tab bar is the host's and can only draw text.

## 0.0.13

- **The ADVANCED tab is gone** (user request): its content — the Parameter/Value browse pair and LIVE GRAPHICS — now sits on **APPEARANCE**, under the skin switch, so the one visual page of the plugin also holds the switch for the live graphs. The ADVANCED page and the device-only diagnostic readouts it drew (never part of a release build) are removed with it; those figures already appear on HOME's status line. The pages after ADVANCED moved up by one index, so a project saved on one of them opens its neighbour once.

## 0.0.12

- **The press flash can no longer come back lit**: a project saved while SAVE was glowing stored the pressed frame, and restoring it left the button lit until the next tap. The restore path now releases both press flashes (SAVE and the dice); a check applies exactly such a project and asserts the button is released.
- The generated surface is now gated on the SAVE press pair (same box, three frames, transparent at rest, lit while pressed) for both layouts, before the layout-specific assertions run.

## 0.0.11

- **SAVE lights up when it is tapped** (user request): the button now shows the pressed look like INIT, for as long as the write runs plus a short flash. Its command handle still returns to 0 inside the tap, so a quick second tap is never swallowed; the lit frame comes from its own display readout on the button filmstrip, the same mechanism the dice uses.

## 0.0.10

- **A long preset name keeps the page number**: the SAVE confirmation elides a very long file name in the middle, so `Saved: <file>` and the page suffix still fit the four 28-character parts of the status line.

## 0.0.9

- **The SAVE confirmation fits the line** (follow-up to 0.0.8): it named the whole path, and a deep folder pushed the file name past the four 28-character parts the page shows. It now names only the file, so the file and the page number are always readable. A list refresh a save queues keeps that message whatever it re-lists, and the checks now read the text the page draws (`Saved: <file>`) instead of the internal string.

## 0.0.8

- **SAVE now keeps its confirmation** (user report): the tap wrote the file, but the folder refresh the save queued reset the LIBRARY status line to `OPEN a folder, LOAD a sound.`, so it looked as if nothing had been written. That refresh now keeps `Saved: <file>`, and it brings the list back to the saved file's row and page instead of jumping to page 1.

## 0.0.7

- **The favourite markers sit at the right edge of the LIBRARY row** (user request). Since the page took the full width, the heart column floated in the middle of a Force row and left an empty band to its right. The marker now ends 8 px short of the row edge on both screens, and OPEN moves in front of it, so a folder row still ends in a tap target.

## 0.0.6

- **The LIBRARY page uses the full screen width** (user request). The six rows already reached the right edge on both screens, but the directory header line and the command row (DRIVES … SAVE) were written in MPC pixels and stopped at x = 992, so a Force left a 260 px band empty next to them. Both are now measured from the left margin and scaled with the screen; at 1000 px the layout is unchanged.

## 0.0.5

- **The skin switch reaches the Force**: choosing BLUE on the Force left the gold skin drawn however often the plugin was reloaded (user report). The choice was copied only over `Plugin Skins/TUI.json`, while the Force draws `Plugin Skins/TUI - Force.json` — the deployed build carries no product macro, so the plugin took the MPC path. The chosen variant is now copied over both active skin files, which is what one folder shipped to either device needs, and a theme counts as active only when every shipped skin file holds it, so a half-switched folder is repaired at the next load.

## 0.0.4

- **Skin theme switch in the plugin**: **HOME > APPEARANCE** chooses between the two skins every build ships, BLUE and GOLD. A skin is a host document that is read when the plugin loads, so the switch cannot repaint the running screen: the choice is written to `Skin.json` next to the plugin and the matching variant is copied over the active skin file at the next load. `Theme Status` names what is drawn (`BLUE ACTIVE`) or that a reload is due (`GOLD - RELOAD PLUGIN`); a read-only install folder reports `- NOT SAVED` instead of failing silently. The two buttons are a radio, so the lit one is always the theme the next load draws. Both variants ship for the MPC and the Force, so switching needs no rebuild; `tools/select_skin.py` still sets the skin a fresh install starts with.

## 0.0.3

- **Macro names reach the screen**: the four HOME knobs kept reading `Macro 1..4` for any preset, because the generated skin put a caption of its own over the parameter name (`WithName[...]`) — the name the plugin set never arrived at the label. Those four cells now take their caption from the parameter itself, and the Q-Link slot of a macro carries the preset's text letter for letter (`CUTOFF` is no longer case-folded to `Cutoff`). A sound such as `TS_OS - Cage.vital` (CUTOFF, DECAY, SUSTAIN, MOD) now names its four macros as Vital Desktop does. Everything 0.0.2 describes otherwise stays as it was.

## 0.0.2

- **Macro names**: a `.vital` preset stores a name for each of its four macros, and Vital Desktop lets you rename them. Auralis reads those names and shows them instead of `Macro 1..4`: on the four HOME knobs, in the Q-Link strip and in the matrix rows and readouts. A name is trimmed to one line and to what a cell shows (18 characters, never cutting a character in half); a preset without names, INIT and older projects keep the built names. The names are stored with the MPC project and written back by **LIBRARY > SAVE**, so a file saved here opens in Vital with the same four names.

## 0.0.1

- **LIBRARY > SAVE** overwrites the loaded `.vital` source in its current folder instead of writing to `Content/Presets/User`.
- The HOME screen identifies the plugin as `AURALIS` and shows its own release version, separate from Vital's engine version.

## 0.3.54

- **LIBRARY > SAVE** writes the sounding state as a `.vital` file into `Content/Presets/User`. Every control comes from its parameter; the three wavetables, the sample, the eight LFO shapes and the 64 mapping curves come from the state the project already stores, so the file holds the whole sound and not only its knobs. It never overwrites: an existing name gets the next free number (`Pad.vital`, `Pad 2.vital`, …), which keeps the factory files safe. The drive browser follows the new file, so it can be loaded back at once; the host's PRESET list is fixed when the plugin is created and lists it after a restart. Writing a `.vitalbank` is still not supported.
- The LIBRARY command row drops the wheel's page label to make room for SAVE. The same page number already ends the status line, and the buttons between it and INIT moved 72 px left; none is narrower than 64 px.

## 0.3.53

- The COMP page's tab row has a gap before `LOW`, so `LEVELS` and `MODE` read as the settings shared by all bands and the three band pages as their own group.

## 0.3.52

- The middle band is labelled `BAND` again, Vital's own name for it; 0.3.50 had changed it to `MID`. The rest of that page stays: the four controls of a band sit as two rows of threshold and ratio, and they drop the band word from their captions.

## 0.3.51

- The controls on the COMP page's LOW, MID and HIGH sections drop the band word: `Upper Thresh.`, `Upper Ratio`, `Lower Thresh.`, `Lower Ratio`. The section already names the band, and the Q-Link strip shows the same short caption. The three gains on LEVELS keep theirs (`Low Gain`, `Band Gain`, `High Gain`), because there the three bands share one section.

## 0.3.50

- The middle band of the COMP page is labelled `MID` (formerly `BAND`, the word Vital also uses for a band in general), and its four controls sit as two rows of threshold and ratio: the upper curve above, the lower curve below. `LOW` and `HIGH` use the same two-column grid. Sections can now ask for two columns; the page grid still holds three. The parameter names and their `Band …` captions are unchanged, they come from the Vital engine port.

## 0.3.49

- The Q-Link slot proxies carry no label list in the skin any more. The parameter dump names a slot after the control it pointed at when it was written and hands over that control's choices, so 14 slots ended up in `replacementStrings`; the host read the 0..1 slot as a two-step switch, and the new COMP page showed `On/Off` for compressor high gain instead of its dB value. The plugin already prints the target's own text for a slot, so every slot (UI Control 1..16, Group N Slot 1..9) drops its entry.

## 0.3.48

- The COMP page follows Vital's multiband compressor instead of the alphabet. LEVELS holds the three band gains (LOW, BAND, HIGH) above mix, attack and release, so the three band levels sit side by side and on Q-Link 1 to 3. MODE keeps the band selector and the on switch, and LOW, BAND and HIGH each get a section with their upper and lower threshold and ratio in the graph's order. Every continuous value on the page is a dial again: the name heuristic had turned mix, attack and release into faders. No parameter index, range or default changed, so saved sounds keep their compressor settings. The other eight effect pages still use the alphabetical chunks.

## 0.3.34

- The envelope time controls use Vital 1.0.6's ranges again: attack, decay and release end at 2.38 s, delay and hold at 1.41 s. 0.3.33 had raised all five to 10 s, which no Vital preset can describe. The quartic knob curve from 0.3.33 stays. Projects store the plain seconds, so a sound saved with a longer time starts at the range end.

## 0.3.33

- Envelope times reach 10 s instead of 2.38 s (attack, decay, release) and 1.41 s (delay, hold). Saved projects keep their times: the plugin state stores the plain seconds next to the normalised value and uses them whenever a range changed.
- The six time controls of each envelope follow Vital's quartic curve, so the short times sit under the first part of the knob travel instead of the first four percent. The ENV proxies and the HOME Attack/Release knobs share that curve because they copy the engine parameters.

## 0.3.32

- 0.3.31 is reverted. The Force skin's seven native tabs never wrote `UI Page`, `UI Group` or `UI Section`, and the plugin derives its navigation from exactly those: `updateNavigation()` turns the current page and section into the parameter each of the 16 Q-Link slots edits and into the ENV/LFO selection. After a tab switch the knobs kept editing the previous page, and PICK/BACK did nothing. The native tab bar cannot replace the skin's navigation until the host tells the plugin which tab is shown, which the SDK does not offer.
- The footer row of group buttons is back, so the 56 px band at the bottom of the Force screen is filled again.

Device results refer to an MPC Live II with MPC OS 3.10.1.

## 0.3.30

- The Force skin draws no Q-Link bank frames. The Force has eight Q-Links in two banks, so its knobs address the eight visible slots of a page directly; a four-slot outline (matrix included) suggested a grouping the hardware does not have. MPCs keep their frames.

## 0.3.29

- The modulation matrix uses the Force width: source, amount and target columns and the PICK/BIP/STER/MUTE buttons spread to x = 1237.
- The matrix Q-Link frame surrounds the whole four-row block of the active bank. Around the amount column only it read like a stray box under the AMOUNT caption.

## 0.3.28

- The Force layout is designed at Force size instead of being a stretched MPC skin: three 394 px columns at x 24, 442 and 860, its own knob (120 px), fader (372 x 64), switch (168 x 88) and segment button (186 x 56) artwork behind the `-f` asset names, 26 px slot captions, and graphs, envelope, library, browser panel and footer buttons widened to match.
- Both skins pass the same six checks; `surface_states.py` and `check_surface.py` audit either file through `VITALEON_SKIN` and `VITALEON_SAFE_RIGHT`.

## 0.3.27

- The Force gets its own skin, `Plugin Skins/TUI - Force.json`. The Force has no Q-Link sidebar over the right edge, so the MPC layout ends at x = 1000 and leaves a black strip; the Force layout scales every column, graph and frame out to x = 1256. The firmware prefers the product-specific file, so MPCs keep the untouched `TUI.json`.

## 0.3.26

- Controls take the hardware focus again. Every page was wrapped in a container marked `acceptsHWFocus: "No"`, and the MPC gives nothing inside such a container any focus, so neither a touch nor the data wheel reached a control. The wrapper is `"Children"` now, which the SDK reference (7.3) describes for a panel that shows and hides its contents. This was wrong since the pages got their own wrapper, not only since 0.3.25.
- The oscillator sub-tabs (SOUND, PHASE, UNISON, ...) can be tapped again. The graph container that 0.3.25 added covered the whole page and was drawn above them; it is drawn below them now.
- No preset or bank file ships with the plugin: `Content/` holds the README files only. Replace the plugin folder instead of deleting it, or copy your own `Content/` back afterwards.

## 0.3.25

- Every control answers the data wheel. A slot takes the hardware focus itself and its knob, fader or buttons do not, which is the pattern the SDK's own generator uses. Before, a value pair, a switch or a route amount could not be focused at all.
- Slots are 308 by 156 px (was 296), in three columns at x 24, 356 and 688; the last one ends at 996, clear of the sidebar that starts at 1025. A fader is 300 by 56 px and a segment button 148 by 52 so that they fit this width.
- A page holds at most six controls per section. Sections that held more continue with a second one (PLAY 2, EXPRESSION 2, ...) instead of squeezing a seventh control in.
- The oscillator wave frame appears once, next to the oscillator graph on SOUND, and no longer sits in the OSC pages.
- `tools/check_touch_targets.py` fails when a slot does not take the hardware focus, or when a knob, fader or button inside a slot does. The slot pattern of 0.3.23 gives 619 findings, this skin gives none.

Not yet tried on a device.

## 0.3.24

- The voice control ends at eight voices (was 32).

## 0.3.23

- Controls respond directly again. While a control moves, the plugin no longer calls into the MPC; 0.3.22 did so on every movement and the controls felt sluggish on the device.
- Small Q-Link turns on a control with fixed steps (voices, lists) add up instead of being lost.

## 0.3.22

- Knobs and faders follow the Q-Links smoothly. They are now bound to the Q-Link slots themselves, so the MPC moves the control that its knob writes.
- A frame marks the four controls that the Q-Links currently reach. It follows the knob group turned last.
- Removed the display refresh of 0.3.21: on the device it made every control stutter.

## 0.3.21

- Not released. It refreshed the whole display after every Q-Link move, which made the controls stutter on the device.

## 0.3.20

- The PRESET list holds the installed sounds and nothing else. The eight basic built-in sounds are gone.
- A new instance starts with the first sound of the list loaded.
- A plugin without any installed sound (a build from source) has one sound named Init.
- A sound with more voices than the one before gets all its voices at once. Before, the voice limit rose over several seconds.

## 0.3.19

- Library page reworked. Removable drives are listed right after Plugin Content. Rows show kind, name and one button: OPEN for a drive, folder or bank, LOAD for a sound.
- A bank opens like a folder and lists its sounds with LOAD. UP returns to the bank's folder.
- Library buttons no longer stay lit after a tap.

## 0.3.18

- Fixed audio dropouts while a live graph was moving. Measured on the device: announcing each graph value to the host delayed the MPC's audio callback (240 late callbacks in 10 s). The plugin now asks for one display update per picture; with that, no late callback was measured at up to 30 pictures a second.
- Finer graphs: oscillator wave 128 columns by 108 levels, LFO and modulation curve 192 by 96.

## 0.3.17

- Modulation matrix as a table: source, amount, target, with BIPOLAR, STEREO and MUTE per row. PICK opens a target chooser, first the group, then the entry.
- 32 factory wavetables, 256 frames of 2048 samples each.
- Factory bank with 32 sounds, each built on one of the factory wavetables.
- Table, sample and LFO-shape selectors can be set by touch.

## 0.3.16

- The effect chain runs on a second processor core. Adds 128 samples of latency, reported to the host.

## 0.3.15

- Effects whose mix is zero behind a macro are not processed.
- CPU guard: under sustained overload the voice limit steps down in pairs and recovers afterwards.

## 0.3.10 to 0.3.13

- Choice fields are faders with a value overlay. The SDK's menu overlay shows an empty list on MPC OS 3.10.1 and is not used.
- Live graphs follow the playing sound. The LFO playhead rests when the LFO is not routed.

## 0.3.4 to 0.3.7

- Tolerant import: settings this engine does not know are skipped and reported instead of rejecting the sound.
- Single `.vital` files can be loaded from the library.
- Imported sounds start at 1x oversampling and at most eight voices.
- The engine sleeps when silent.
- Duplicate controls removed; oscillator, envelope and LFO pages with larger graphs.

## 0.3.2 and 0.3.3

- Section buttons inside a page switch their content.

## 0.3.1 and earlier

- First port of the engine, the importer and the touch surface.
