# Torqueline

Open-World-Motorradsimulation für Windows und Linux. Eigene C++17-Engine ohne Fremdbibliotheken: Alles, vom Reifenmodell über die Landschaft bis zum Motorklang, entsteht zur Laufzeit aus Code.

**[Installer für Windows herunterladen](https://github.com/cheatkurtl/torqueline/releases/latest/download/Torqueline-Setup.exe)** · [Alle Dateien, auch Linux](https://github.com/cheatkurtl/torqueline/releases/latest)

![Rennen auf dem Ringkurs Falkenau](docs/images/ring.jpg)

| | |
|---|---|
| ![Enduro](docs/images/enduro.jpg) | ![Regen auf der Passstraße](docs/images/pass.jpg) |
| ![Motocross](docs/images/mx.jpg) | ![Garage](docs/images/garage.jpg) |
| ![Hafenstadt Sundhafen](docs/images/stadt.jpg) | |

## Was drin ist

- **17 eigene Motorräder in 8 Klassen und ein Katalog mit über 1600 Modelljahren von 17 Marken**, darunter die KTM EXC von 2000 bis 2026. Namen und Baujahre im Katalog sind echt, fehlende technische Daten geschätzt (im Spiel gekennzeichnet). Form und Dekor sind eigene Entwürfe ohne Logos. Daten und Lackierungen liegen als Textdateien vor und lassen sich über [Mod-Pakete](docs/MODDING.md) ändern oder ergänzen.
- **Eigene 3D-Motorräder:** GLB oder ZIP auf das Hauptmenü ziehen, fertig. Das Spiel trennt Räder, Gabel, Lenker und Schwinge selbst ([Anleitung](docs/MODDING.md#eigenes-3d-modell)).
- **Fahrphysik mit 1000 Hz:** Kombinierter Reifenschlupf, Federung mit Zug- und Druckstufe, Kettenzug, Kreiselkräfte, Kupplung, Schaltvorgang, Fahrergewicht. Wheelie, Stoppie, Drift, Highsider und Lenkerschlagen folgen aus dem Modell und sind keine Skripte.
- **Offene Welt, 8 × 8 km:** Rundkurs, Motocross-Strecke, Supermoto-Arena, Stuntpark, Passstraße, Trails, Steinbruch, die Hafenstadt Sundhafen und rund 475.000 Bäume. Tageszeit und Wetter sind frei wählbar, Nässe kostet Grip.
- **Tricks:** Wheelie und Stoppie auf Knopfdruck, Körpertricks, Flips und Kombos mit Punkten.
- **12 Events:** Rennen gegen KI, Zeitfahren mit Geisterfahrer, Trial-Sektionen und Stunt-Show, jeweils mit Medaillen.
- **Synthetischer Klang:** Motoren aus Zündfolge, Auspuffresonanz und Ansauggeräusch, dazu Reifen, Wind, Kette, Regen und Umgebung in 3D.
- **Werkzeuge:** Replay mit freier Kamera, Telemetrie mit CSV-Export und UDP-Ausgabe, Fahrwerks-Setup je Motorrad, eingebauter Profiler (F3).

## Starten

Fertige Pakete stehen unter [Releases](https://github.com/cheatkurtl/torqueline/releases/latest), Entwicklungsstände unter [Actions](https://github.com/cheatkurtl/torqueline/actions).

- **Windows 10/11 x64:** [Torqueline-Setup.exe](https://github.com/cheatkurtl/torqueline/releases/latest/download/Torqueline-Setup.exe) starten und auf „Installieren“ klicken. Administratorrechte sind nicht nötig. Das Programm ist nicht signiert; meldet sich SmartScreen, hilft „Weitere Informationen“ und „Trotzdem ausführen“. Entfernen: Windows-Einstellungen, „Apps“.
- **Linux x64** (glibc 2.35 oder neuer, X11 oder XWayland, ALSA oder PipeWire-ALSA): `tar xzf torqueline-*-linux-x64.tar.gz`, dann `./torqueline-launcher`.

Gibt es eine neue Version, meldet das Spiel beim Öffnen „Neues Update verfügbar“. Nach „Jetzt installieren“ startet es sich mit der neuen Version neu. Spielstände, Einstellungen und eigene Mods bleiben erhalten. Abschalten: im Spiel unter „Ansicht und Spiel“; Einzelheiten in [docs/UPDATES.md](docs/UPDATES.md).

Voraussetzung ist eine Grafikkarte mit OpenGL 3.3. Beim ersten Start wählt das Spiel eine passende Grafikstufe.

| Aktion | Tastatur | Gamepad |
|---|---|---|
| Gas / Vorderbremse | W / S | RT / LT |
| Hinterbremse | Leertaste | A |
| Neigen | A / D | Linker Stick |
| Gewicht vor / zurück | Strg / Umschalt | Linker Stick hoch / runter |
| Schalten | E / Q | RB / LB |
| Kupplung | X | B |

Alle weiteren Tasten und Fahrtipps: [docs/STEUERUNG.md](docs/STEUERUNG.md) oder F1 im Spiel.

## Selbst bauen

```powershell
scripts\build.ps1 -Test -Package
```

```bash
scripts/build.sh --test --package
```

Einzelheiten: [docs/BUILD.md](docs/BUILD.md). Aufbau der Engine: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). UDP-Format: [docs/TELEMETRY.md](docs/TELEMETRY.md).

## Bekannte Grenzen

- Der Renderer nutzt OpenGL 3.3 bis 4.6. Ein Vulkan- oder DirectX-12-Backend gibt es nicht.
- Kein Mehrspielermodus.
- KI-Fahrer nutzen dieselbe Physik wie du, aber dauerhaft die volle Stabilitätshilfe, die Spieler unter „Fahrhilfen“ abschalten können.
- Linux wird automatisch gebaut, getestet und mit Software-Renderer gestartet. Auf echter Linux-Hardware mit Gamepad und Tonausgabe ist es noch nicht geprüft.

## Lizenz

[MIT](LICENSE)

Torqueline ist ein privates Fanprojekt und steht in keiner Verbindung zu den genannten Herstellern. Marken- und Modellnamen gehören ihren Inhabern und dienen nur der Bezeichnung.
