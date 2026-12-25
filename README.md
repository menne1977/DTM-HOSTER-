# DTM Hoster

Schlanker VST3/AU-Host mit Aufnahme fuer Band-Sessions (Schlagzeug, Gitarre, Bass ...).
Bis zu 10 Spuren, Plugins laden (NAM Player, Superior Drummer), Eingang pro Spur waehlen,
aufnehmen, abspielen, als WAV und MP3 exportieren (je Spur mono + stereo, plus Mixdown).

## Bauen
GitHub -> Actions -> "Build DTM Hoster" -> Run workflow. Danach unter "Artifacts":
- DTM-Hoster-Mac (Universal, Intel + Apple Silicon)
- DTM-Hoster-Windows

## Mac starten
Zip entpacken, App nach Programme ziehen. Beim ersten Mal Rechtsklick -> Oeffnen,
oder im Terminal: `xattr -cr "/Applications/DTM Hoster.app"`.
MP3-Export: einmal `brew install lame` im Terminal.

## Windows
ASIO ist ab Version 0.11 eingebaut (auch fuer ASIO4ALL): "Audio" -> "Audio device type" -> ASIO, dann den Treiber
des Interfaces waehlen. MP3: `lame.exe` liegt dem Zip bei oder neben die .exe legen.

## Zwei Interfaces gleichzeitig
"Audio" -> Reiter "2: Zweites Interface" -> Geraet waehlen. In jeder Spur stehen danach die Eingaenge beider Geraete
(1 = Haupt-Interface, 2 = zweites Interface). Geht auf Mac und Windows, auch mit zwei verschiedenen ASIO-Treibern.
- Ausgang und Takt bleiben beim Haupt-Interface. Der Takt des zweiten wird laufend angeglichen.
- Das zweite Interface hat etwas mehr Verzoegerung (bei Puffer 128 und 48 kHz ca. 4,4 ms zusaetzlich).
- Auf Wunsch kommt der Master auch am zweiten Interface heraus (zweiter Kopfhoerer).
- Wird es abgezogen, bleibt die Wahl in den Spuren gemerkt; nach dem Anstecken verbindet sich das Programm wieder.

| Beispiel | MOTU M2 | ESI Neva Uno |
|---|---|---|
| Eingaenge / Ausgaenge | 2 / 2 | 2 / 2 |
| Buchsen | 2x Kombi (Mikrofon, Line, Hi-Z) | 1x Kombi (Mikrofon, Line), 1x Klinke (Line, Hi-Z) |
| Samplerate | 44,1 bis 192 kHz | 44,1 bis 192 kHz |
| Mac | ohne Treiber | ohne Treiber |
| Windows | MOTU-Treiber (ASIO) | ESI-Treiber (ASIO 2.0) |

ESI unter Windows: Die Puffergroesse ("Latency") im ESI-Kontrollfeld einstellen, bevor der DTM Hoster startet.

## Bedienung
1. "Audio-Einstellungen": Interface, Samplerate, Puffer (klein = wenig Latenz, z. B. 64 oder 128).
2. "Plugins suchen": Optionen unten links -> VST3/AU suchen.
3. Pro Spur: Plugin waehlen, Eingang waehlen (mono oder stereo), MIDI an fuer Instrumente.
4. Rec-Taste an der Spur = scharf. Oben "Rec" startet die Aufnahme, "Stop" beendet sie.
   Leertaste = Play/Stop. Spuren ohne Rec spielen ihre letzte Aufnahme ab (Overdub).
5. Aufnahmen liegen in Musik/DTM Hoster/Session_.../ als `_nass.wav` (mit Plugin) und
   `_trocken.wav` (Eingangssignal pur, zum spaeteren Neu-Aufnehmen mit anderem Sound).
6. "Export WAV/MP3": je Spur Mono + Stereo, dazu Mixdown.

Spuren ohne Wiedergabe-Take laufen live ueber das Plugin (zum Spielen ohne Aufnahme).
Tracks mit Aufnahme rechnen waehrend der Wiedergabe das Plugin nicht mit (spart CPU).

## Neu in Version 0.2
- Wellenform + Zeitleiste (Lineal oben): waehrend der Aufnahme waechst die Welle live mit. Klick in die Welle oder ins Lineal setzt die Position. Zoom mit - und + (oben), Strg/Cmd + Mausrad geht noch nicht.
- Metronom: an/aus, BPM (Tap-Taste), Takt 2/4 bis 7/4, Unterteilung (Viertel, Achtel, Sechzehntel), 5 Klicksounds (Klick, Holzblock, Cowbell, Hi-Hat, Piep), Vorzaehler (0, 1, 2 Takte), eigener Klick-Ausgang (z. B. nur Kopfhoerer), Klick-Pegel. Der Klick wird nie mit aufgenommen.
- Visuelle Anzeige: Punkte, Balken, Pendel oder Blitz.
- Pro Spur: Lautstaerke, Pan (Doppelklick = Mitte), Mute, Solo.

## Neu in Version 0.3: Punch In / Out
1. Position setzen (Klick ins Lineal oder in die Welle), Taste **I** = Punch-In, Position weiter, Taste **O** = Punch-Out.
   (Oder die Knoepfe "In = Position" und "Out = Position".)
2. "Punch an/aus" einschalten, die Spur scharf schalten (Rec an der Spur), oben "Rec" druecken.
3. Die App springt um die Pre-Roll-Zeit vor den Punch-In und spielt die alte Aufnahme. Zwischen In und Out hoerst und
   nimmst du live auf, danach hoerst du wieder die alte Aufnahme. 2 Sekunden nach Out stoppt die App selbst und fuegt
   die neue Aufnahme mit kurzen Ueberblendungen in die alte ein (neue Datei `..._zusammen_nass.wav`, die alte bleibt erhalten).
4. Der Punch-Bereich ist rot im Lineal und in den Spuren markiert.

## Live spielen ohne Aufnahme
Alles, was scharf geschaltet ist oder keine Aufnahme hat, laeuft live ueber die Plugins zum Ausgang. Bei gestopptem Transport
hoerst du alle Spuren live. Spuren mit Aufnahme, die nicht scharf sind, spielen waehrend Play ihre Aufnahme ab;
mit scharfer Spur (Rec an der Spur, ohne oben Rec) hoerst du sie live.

## Version 0.4
- Absturz nach der Aufnahme / nach Stop behoben (Wiedergabe-Quelle wurde in falscher Reihenfolge freigegeben).
- Export laeuft ohne Modal-Schleife (stabiler auf dem Mac).
- Rechtsklick auf eine Spur-Welle: Aufnahme entfernen, Aufnahme loeschen (Papierkorb, mit Rueckfrage), im Finder zeigen.
- Drei Designs (Studio-Mischpult, Modern flach, Pro-DAW) oben rechts waehlbar, wird gespeichert.
- Sparmodus: Anzeige mit 15 statt 30 Bildern pro Sekunde.
- Transport-Knoepfe mit Symbolen.

## Version 0.5: Lieder und Vorlagen
- Knopf **Lied**: Neues Lied, Lied oeffnen (Liste), Lied speichern, Lied speichern unter, Lied-Ordner zeigen.
  Jedes Lied ist ein Ordner in `Musik/DTM Hoster/Lieder/<Name>/` mit allen Aufnahmen und der Datei `lied.dtmlied`.
  Nach jeder Aufnahme und vor dem Wechsel wird das aktuelle Lied automatisch gesichert.
- Knopf **Vorlagen**: aktuelle Spuren als Vorlage speichern (Namen, Eingaenge, Plugins mit Einstellungen, Pegel, Pan,
  Metronom - ohne Aufnahmen), Neues Lied aus Vorlage, Vorlage auf das aktuelle Lied anwenden, Vorlage loeschen.
  Vorlagen liegen in `Musik/DTM Hoster/Vorlagen/`.

## Version 0.6
- Regler zeigen Prozent (Lautstaerke, Master, Klick-Pegel) bzw. L/Mitte/R beim Pan; Doppelklick setzt auf den Ausgangswert
  (Spur 80 %, Master 90 %, Klick 60 %, Pan Mitte, Tempo 100 BPM).
- Eigene Farbe je Spur: Klick auf die Spurnummer oder Rechtsklick auf die Welle -> Spurfarbe. Wird im Lied und in Vorlagen gespeichert.
- Absturzschutz: alle 60 s automatisches Sichern; laufende Aufnahmen werden nach einem Absturz beim naechsten Start repariert und wieder in die Spur geladen.
- App-Icon "DTM DAW".

## Version 0.7
- Latenz-Anzeige korrigiert: Puffer mit ms und Gesamt-Latenz rein+raus (vorher wurde der Puffer doppelt gezaehlt).
- Audio-Einstellungen werden sofort gespeichert.
- MIDI ohne Speicher-Anforderung im Audio-Thread (weniger Knackser).
- Wellen werden als Bild zwischengespeichert: deutlich weniger CPU fuer die Anzeige.
- 7 Designs (Studio-Mischpult, Modern flach, Pro-DAW, Nachtblau, Hell, Metal Rot, Retro LCD) und "Eigenes Design bearbeiten..." mit Farbwaehler fuer alle Farben, Ecken-Rundung und Verlauf.

## Version 0.8: Navigation in der Zeitleiste
- Unter den Spuren: Pfeile < > (Ansicht nach links/rechts), Zoom -, Zoom +, "Alles zeigen", "Folgen" (Ansicht laeuft beim Abspielen mit) und eine Bildlaufleiste.
- Mausrad: Cmd (Mac) / Strg (Windows) + Mausrad = Zoom an der Mausposition; Umschalt + Mausrad oder seitlich wischen (Trackpad) = links/rechts; normales Mausrad = Spuren hoch/runter.
- Tasten: Pfeil links/rechts = Ansicht verschieben, Pos1 = zum Anfang.

## Version 0.9: weniger CPU-Last
- Schutz vor "Denormals" im Audio-Thread (auf Intel-Macs ein haeufiger Grund fuer hohe CPU-Last).
- Warnung, wenn Eingang und Ausgang verschiedene Geraete sind (macOS rechnet dann einen Zwischen-Puffer: viel CPU und Latenz).
- Das im Audio-Fenster gewaehlte Interface bleibt gespeichert. Fehlt es beim Start (z. B. USB ab), nimmt die App es automatisch wieder, sobald es da ist.
- Pegel- und Metronom-Anzeige werden nur neu gezeichnet, wenn sich etwas aendert.

## Version 0.10: Plugins ruhen ohne Signal
- Ein Plugin wird nicht gerechnet, wenn kein Signal anliegt und sein Ausgang still ist (nach 5 s, bei MIDI/Instrument nach 30 s).
  Es wacht im selben Audio-Block wieder auf. Wach bleibt es bei offenem Plugin-Fenster und waehrend der Aufnahme.
  Pro Spur abschaltbar: Rechtsklick auf die Welle -> "Plugin ohne Signal ruhen lassen".
- Rechts neben dem Pegel steht die Last des Plugins jeder Spur bzw. "ruht".
- Plugins bekommen die echte Puffergroesse statt fest 4096 (spart CPU bei Plugins mit Faltung).
- Pan zeigt "Mitte" statt "0.00".

## Version 0.11: ASIO und zwei Interfaces
- ASIO unter Windows eingebaut.
- Zweites Interface mit eigenem Reiter im Audio-Fenster (siehe oben).
- Latenz-Ausgleich: Aufnahmen sitzen jetzt genau auf dem Klick und auf den alten Spuren. Vorher lagen sie um die
  Gesamt-Latenz (rein + raus) zu spaet. Aufnahmen aus aelteren Versionen bleiben unveraendert.
- Behoben: Eingangs-Wahl der Spuren ging verloren, wenn das Interface beim Start fehlte.
- Behoben: Zwei Aufnahmen in derselben Sekunde landeten in derselben Datei.
- Behoben: Punch, der waehrend des Abspielens nach dem In-Punkt gestartet wurde, sass an der falschen Stelle.
- Behoben: Wellenform war weg, wenn eine Aufnahme im Vorzaehler oder vor dem Punch-In gestoppt wurde.
- Behoben: Rec an der Spur waehrend der Aufnahme ausschalten riss eine Luecke in die Aufnahme.
- Springen in der Zeitleiste ist waehrend der Aufnahme gesperrt.
- Ein haengendes Interface wird erkannt und neu geoeffnet, mit wachsender Pause zwischen den Versuchen.
- Warnung, wenn Aufnahmen eine andere Samplerate haben als das Interface oder die Festplatte nicht mitkommt.

## Tests
`cmake -B build -DDTM_TESTS=ON`: Taktabgleich, zwei nachgebaute Interfaces und (Windows, in GitHub Actions)
zwei echte ASIO-Treiber gleichzeitig.

## Lizenz
Copyright (C) 2026 menne1977

DTM Hoster ist freie Software unter der GNU General Public License Version 3 (GPLv3), siehe `LICENSE`.
Du darfst das Programm nutzen, aendern und weitergeben. Wer es weitergibt, auch veraendert, muss den Quellcode
unter derselben Lizenz mitgeben. Es gibt keine Garantie.

Mitverwendet:
- JUCE (juce.com), verwendet unter AGPLv3
- Steinberg ASIO SDK, verwendet unter GPLv3 (siehe `asiosdk/LICENSE.txt`)

## Rechtliches
ASIO is a trademark and software of Steinberg Media Technologies GmbH. Die Dateien in `asiosdk` stammen aus dem
Steinberg ASIO SDK und werden unter GPLv3 verwendet (siehe `asiosdk/LICENSE.txt`).

## Neu in Version 0.12: Drumcomputer startet mit
1. DTM Drumcomputer (VST3) in eine Spur laden, Eingang "keiner".
2. Im Drumcomputer den Schalter **DAW-Sync** anlassen.
3. "Rec" oder "Play" im DTM Hoster startet den Drumcomputer gleichzeitig, "Stop" haelt ihn an.
   Tempo und Vorzaehler kommen vom DTM Hoster.
4. Sollen die Drums mit aufgenommen werden, die Spur scharf schalten (rote Taste).
