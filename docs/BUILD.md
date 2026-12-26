# Bauen und veröffentlichen

## Voraussetzungen

| System | Benötigt |
|---|---|
| Windows 10/11 x64 | Visual Studio 2019 oder neuer mit „Desktopentwicklung mit C++“ (enthält CMake) |
| Debian/Ubuntu | `sudo apt install build-essential cmake ninja-build libx11-dev libgl-dev libasound2-dev` |
| Fedora | `sudo dnf install gcc-c++ cmake ninja-build libX11-devel mesa-libGL-devel alsa-lib-devel` |
| Arch | `sudo pacman -S base-devel cmake ninja libx11 mesa alsa-lib` |

Weitere Bibliotheken braucht das Projekt nicht.

## Skripte

| Aufgabe | Windows | Linux |
|---|---|---|
| Bauen | `scripts\build.ps1` | `scripts/build.sh` |
| Mit Tests | `scripts\build.ps1 -Test` | `scripts/build.sh --test` |
| Paket nach `dist/` | `scripts\build.ps1 -Package` | `scripts/build.sh --package` |
| Debug | `scripts\build.ps1 -Config Debug` | `scripts/build.sh --debug` |
| Adress- und UB-Sanitizer | – | `scripts/build.sh --asan` |

CMake-Optionen: `TL_BUILD_GAME`, `TL_BUILD_TESTS`, `TL_ASAN`, `TL_WERROR`.

## Tests

`ctest --test-dir build -C Release -j 8` startet alle Tests ohne Fenster:

- `physics_tests`: Beschleunigung, Bremsen, Kurven, Wheelie, Stoppie, Sprünge und Mod-Pakete für alle Motorräder
- `world_tests`: Gelände, Straßen, Events, Sichtbarkeit
- `audio_tests`: Pegel, Tonhöhe, Rechenzeit der Klangerzeugung
- `session_*`: KI fährt jedes Event bis ins Ziel, dazu Replay- und Speicherformate

Mit Fenster oder unsichtbar:

```
torqueline --smoke --hidden                                  öffnet jedes Menü und jedes Event
torqueline --event ring_race --ai --bench 10                 misst Bildzeiten
torqueline --event mx_race --ai --at 20 --shot bild.png      speichert ein Bild
```

`TORQUELINE_HOME` legt fest, wo Einstellungen, Replays und Shader-Cache landen. Standard: `%APPDATA%\Torqueline` oder `~/.local/share/torqueline`.

## Veröffentlichen

1. Version in `CMakeLists.txt` und `scripts/torqueline.rc` anheben, `docs/RELEASE_NOTES.md` anpassen.
2. `git tag v1.2.3 && git push origin v1.2.3`

Der Workflow `.github/workflows/build.yml` baut und testet beide Systeme, lässt die Sanitizer laufen und legt erst danach ein Release mit beiden Paketen und Prüfsummen an.
