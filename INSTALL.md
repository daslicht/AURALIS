# Installing Auralis

[Deutsch weiter unten](#installation-auf-deutsch)

## What you need

- An Akai Force in standalone mode with MPC OS 3.10.1 or later. Check **Preferences > Info** and update if it is older.
- A release package of Auralis, or your own build from this repository (see [BUILDING.md](BUILDING.md)). The plugin folder inside is named `AnSolas - VST - Auralis`.

Tested on the Akai Force only.

## Steps

1. Unzip the package. Keep the folder name `AnSolas - VST - Auralis` exactly as it is.
2. Put that folder inside a folder named exactly `VST2 Plugins` at the top level of a drive. The Force shows its drives as `/media/<name>`, where `<name>` is the name you gave the drive. On my Force the internal SSD is named `FORCE SSD`, so the place is `/media/FORCE SSD/VST2 Plugins` (recommended: the internal SSD is faster). A USB stick or SD card works too, but the drive must stay plugged in: if you remove it, the Force stops the plugin. With Auralis on the Force this way is not tested yet.
3. On the Force open **Preferences > Enhancements (Beta)** and switch on **Enable Enhancements** and **External Plugin Support**.
4. Restart the Force if the plugin does not appear.
5. Create a plugin track and choose **Auralis** under External Plugins.

The result looks like this (with the internal SSD named `FORCE SSD`):

```
/media/FORCE SSD/VST2 Plugins/AnSolas - VST - Auralis/plugin.json
/media/FORCE SSD/VST2 Plugins/AnSolas - VST - Auralis/VST/...
/media/FORCE SSD/VST2 Plugins/AnSolas - VST - Auralis/Plugin Skins/...
/media/FORCE SSD/VST2 Plugins/AnSolas - VST - Auralis/Content/...
```

## Skins

Three skins ship: Blue, Gold and Plain. Plain uses no images and is the lightest to draw. Choose one in **HOME > APPEARANCE**; the choice is saved in `Skin.json` next to the plugin and drawn the next time the plugin loads (remove and re-add it on the track, or restart the Force). The plugin folder has to be writable for that, so on a read-only drive the choice lasts only for the session.

## Your own sounds

- Load sounds from any drive with **HOME > LIBRARY** in the plugin.
- Or copy them into the plugin's `Content` folder: `Presets` for `.vital`, `Banks` for `.vitalbank` and ZIP, `Wavetables` for `.vitaltable` and WAV, `Samples` for WAV, `LFOs` for `.vitallfo`. They are read when the plugin is loaded.

## Updating

Replace the folder with the new one. If you put your own files into its `Content` folder, copy them out first and back in afterwards.

## Removing

Delete the folder `AnSolas - VST - Auralis`.

## If it does not appear

- Is the folder directly inside `VST2 Plugins`, and is `VST2 Plugins` at the top level of the drive?
- Are both switches under Enhancements (Beta) on?
- Try the internal SSD instead of a USB stick.
- Restart the Force.

---

# Installation auf Deutsch

## Voraussetzungen

- Eine Akai Force im Standalone-Betrieb mit MPC OS 3.10.1 oder neuer. Unter **Preferences > Info** nachsehen und bei Bedarf aktualisieren.
- Ein Release-Paket von Auralis oder ein eigener Build aus diesem Repository (siehe [BUILDING.md](BUILDING.md)). Der Plugin-Ordner darin heißt `AnSolas - VST - Auralis`.

Nur auf der Akai Force getestet.

## Schritte

1. Das Paket entpacken. Den Ordnernamen `AnSolas - VST - Auralis` nicht ändern.
2. Diesen Ordner in einen Ordner mit dem exakten Namen `VST2 Plugins` legen, der auf der obersten Ebene eines Laufwerks liegt. Die Force zeigt ihre Laufwerke als `/media/<name>`, wobei `<name>` der Name ist, den du dem Laufwerk gegeben hast. Auf meiner Force heißt die interne SSD `FORCE SSD`, der Ort ist also `/media/FORCE SSD/VST2 Plugins` (empfohlen: die interne SSD ist schneller). Ein USB-Stick oder eine SD-Karte geht auch, aber das Laufwerk muss stecken bleiben: Wird es entfernt, stoppt die Force das Plugin. Mit Auralis auf der Force ist dieser Weg noch nicht getestet.
3. Auf der Force **Preferences > Enhancements (Beta)** öffnen und **Enable Enhancements** sowie **External Plugin Support** einschalten.
4. Die Force neu starten, falls das Plugin nicht erscheint.
5. Eine Plugin-Spur anlegen und unter External Plugins **Auralis** wählen.

## Skins

Drei Skins liegen bei: Blue, Gold und Plain. Plain nutzt keine Bilder und ist am leichtesten zu zeichnen. Die Auswahl steht unter **HOME > APPEARANCE**; sie wird in `Skin.json` neben dem Plugin gespeichert und beim nächsten Laden des Plugins gezeichnet (auf der Spur entfernen und neu hinzufügen oder die Force neu starten). Dafür muss der Plugin-Ordner beschreibbar sein; auf einem schreibgeschützten Laufwerk gilt die Auswahl nur für die laufende Sitzung.

## Eigene Sounds

- Sounds von jedem Laufwerk im Plugin über **HOME > LIBRARY** laden.
- Oder in den Ordner `Content` des Plugins kopieren: `Presets` für `.vital`, `Banks` für `.vitalbank` und ZIP, `Wavetables` für `.vitaltable` und WAV, `Samples` für WAV, `LFOs` für `.vitallfo`. Sie werden beim Laden des Plugins eingelesen.

## Aktualisieren

Den Ordner durch den neuen ersetzen. Eigene Dateien aus dem Ordner `Content` vorher herauskopieren und danach wieder hineinlegen.

## Entfernen

Den Ordner `AnSolas - VST - Auralis` löschen.

## Wenn das Plugin nicht erscheint

- Liegt der Ordner direkt in `VST2 Plugins`, und liegt `VST2 Plugins` auf der obersten Ebene des Laufwerks?
- Sind beide Schalter unter Enhancements (Beta) eingeschaltet?
- Die interne SSD statt eines USB-Sticks versuchen.
- Die Force neu starten.
