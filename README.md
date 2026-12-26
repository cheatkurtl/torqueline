# Torqueline

Open-World-Motorradsimulation für Windows und Linux. Eigene C++17-Engine ohne Fremdbibliotheken: Alles, vom Reifenmodell über die Landschaft bis zum Motorklang, entsteht zur Laufzeit aus Code.

**[Neueste Version herunterladen](https://github.com/cheatkurtl/torqueline/releases/latest)** (Windows x64 und Linux x64)

![Rennen auf dem Ringkurs Falkenau](docs/images/ring.jpg)

| | |
|---|---|
| ![Enduro](docs/images/enduro.jpg) | ![Regen auf der Passstraße](docs/images/pass.jpg) |
| ![Motocross](docs/images/mx.jpg) | ![Garage](docs/images/garage.jpg) |

## Was drin ist

- **16 Motorräder in 8 Klassen:** Motocross, Enduro, Supermoto, Superbike, Naked, Adventure, Trial und Stunt. Alle Marken sind erfunden. Daten und Lackierungen liegen als Textdateien vor und lassen sich über [Mod-Pakete](docs/MODDING.md) ändern oder ergänzen.
- **Fahrphysik mit 1000 Hz:** Kombinierter Reifenschlupf, Federung mit Zug- und Druckstufe, Kettenzug, Kreiselkräfte, Kupplung, Schaltvorgang, Fahrergewicht. Wheelie, Stoppie, Drift, Highsider und Lenkerschlagen folgen aus dem Modell und sind keine Skripte.
- **Offene Welt, 8 × 8 km:** Rundkurs, Motocross-Strecke, Supermoto-Arena, Stuntpark, Passstraße, Trails, Steinbruch und rund 475.000 Bäume. Tageszeit und Wetter sind frei wählbar, Nässe kostet Grip.
- **12 Events:** Rennen gegen KI, Zeitfahren mit Geisterfahrer, Trial-Sektionen und Stunt-Show, jeweils mit Medaillen.
- **Synthetischer Klang:** Motoren aus Zündfolge, Auspuffresonanz und Ansauggeräusch, dazu Reifen, Wind, Kette, Regen und Umgebung in 3D.
- **Werkzeuge:** Replay mit freier Kamera, Telemetrie mit CSV-Export und UDP-Ausgabe, Fahrwerks-Setup je Motorrad, eingebauter Profiler (F3).

## Starten

Fertige Pakete stehen unter [Releases](https://github.com/cheatkurtl/torqueline/releases/latest), Entwicklungsstände unter [Actions](https://github.com/cheatkurtl/torqueline/actions).

- **Windows 10/11 x64:** ZIP entpacken, `torqueline-launcher.exe` starten.
- **Linux x64** (glibc 2.35 oder neuer, X11 oder XWayland, ALSA oder PipeWire-ALSA): `tar xzf torqueline-*-linux-x64.tar.gz`, dann `./torqueline-launcher`.

Der Launcher sucht bei jedem Start nach einer neuen Version, installiert sie und startet das Spiel. Spielstände, Einstellungen und eigene Mods bleiben erhalten. Ohne Internet startet die vorhandene Version. Abschalten lässt er sich im Spiel unter „Ansicht und Spiel“ oder mit `--no-update`; Einzelheiten in [docs/UPDATES.md](docs/UPDATES.md).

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
