# Mod-Pakete

Ein Paket ist ein Ordner in `mods/` neben dem Spiel oder im Benutzerordner (`%APPDATA%\Torqueline\mods`, `~/.local/share/torqueline/mods`). Pakete im Benutzerordner haben Vorrang.

```
mods/mein-pack/pack.ini            optional: name, author, enabled = 0/1
mods/mein-pack/bikes/mx450f.ini    vorhandener Name: überschreibt nur die genannten Werte
mods/mein-pack/bikes/eigene.ini    neuer Name: zusätzliches Motorrad
```

`mods/beispiel-pack` zeigt beides und ist ausgeliefert abgeschaltet. Unvollständige oder unsinnige Dateien lehnt das Spiel ab und nennt sie in `torqueline.log`.

Das Hauptspiel enthält nur erfundene Marken. Wer Pakete mit echten Marken weitergibt, braucht dafür die Rechte.

## Eigenes 3D-Modell

1. Modell besorgen oder bauen: `.glb` (empfohlen) oder eine `.zip` mit glTF oder OBJ samt Bildern.
2. Im Hauptmenü auf das Fenster ziehen (Windows) oder unter „Mods“ den Ordner öffnen, Datei hineinlegen, „Neu einlesen“.
3. Unter „Mods“ mit links/rechts wählen, wie es fahren soll, mit Enter in die Garage.

Das Spiel legt dazu `bikes/mod_<name>.ini` an:

```
[bike]
base = mx450f        Motor und Fahrwerk von diesem Motorrad; jedes Feld unten lässt sich zusätzlich überschreiben
brand = Mods
model = Mein Motorrad
[model]
file = scene.glb     Pfad ab dem Paketordner
turn = 0             Drehung in Grad, auch in der Garage einstellbar
up = y               z, wenn das Modell auf der Seite liegt
```

Größe und Lage passt das Spiel an: Beide Achsen landen auf den Achsen der Physik. Bewegliche Teile erkennt es an Form und Lage, sicherer mit Namen wie `wheel_front`, `wheel_rear`, `fork`, `handlebar`, `swingarm`. Sind die Räder fest mit dem Rahmen verschmolzen, drehen sie sich nicht.

Gelesen werden PNG und JPEG als Farbbild, Rauheit und Metall je Material. Nicht gelesen: Draco- und Meshopt-Kompression, Normalmaps, Animationen, mehr als 3 Millionen Dreiecke.

**MX Bikes:** `.pkz`-Dateien sind verschlüsselt, das Spiel öffnet sie nicht. Hast du die Rechte an einem Modell oder die Ausgangsdatei vom Ersteller, exportiere sie in Blender als GLB.

## Felder

| Schlüssel | Bedeutung | Einheit |
|---|---|---|
| `[bike] brand, model, year, number` | Anzeige und Startnummer | |
| `category` | Motocross, Enduro, Supermoto, Superbike, Naked, Adventure, Trial, Stunt | |
| `[chassis] mass, rider_mass` | Masse ohne Fahrer, Fahrer | kg |
| `wheelbase, cg_height, seat_height, trail` | Geometrie | m |
| `front_weight` | Anteil auf dem Vorderrad | 0–1 |
| `rake, steer_lock` | Lenkkopfwinkel, Lenkanschlag | Grad |
| `anti_squat` | Anteil des Kettenzugs, der das Heck stützt | |
| `cda` | Luftwiderstandsfläche | m² |
| `inertia` | Nicken, Gieren, Rollen | kg m² |
| `[front]/[rear] wheel` | Radius, Kronenradius, Breite, Trägheit, ungefederte Masse | m, kg m², kg |
| `suspension` | Federweg, Rate, Vorspannung, Druckstufe, Zugstufe | m, N/m, N, Ns/m |
| `brake` | größtes Bremsmoment | Nm |
| `[tyre] type` | slick, sport, street, dual, knobby, trial | |
| `[engine] rpm, nm` | Stützpunkte der Drehmomentkurve, aufsteigend | U/min, Nm |
| `idle, redline, inertia, engine_brake` | Leerlauf, Begrenzer, Kurbelwelle, Bremsmoment | |
| `crank_reverse` | 1 = gegenläufige Kurbelwelle | |
| `[drivetrain] gears, primary, final` | Übersetzungen | |
| `[audio] cylinders, strokes, displacement` | Zylinder, Takte, Hubraum | cm³ |
| `firing` | Zündzeitpunkte im Arbeitsspiel | Grad Kurbelwelle |
| `exhaust_len, volume, brightness` | Auspuffklang | m |
| `[livery] primary, secondary, accent` | Farben | RRGGBB |

## Katalog

`data/catalog/*.csv` enthält Modelljahre als Tabelle: eine Zeile je Maschine, Spalten siehe erste Zeile. Alles, was nicht in der Tabelle steht, kommt vom ähnlichsten Motorrad aus `data/bikes` und wird nach Hubraum, Leistung und Gewicht umgerechnet. Die Spalte `estimated` nennt geschätzte Werte (`all` = alle). Erzeugt werden die Dateien mit `scripts/make_catalog.py` und `scripts/make_brands.py`.
