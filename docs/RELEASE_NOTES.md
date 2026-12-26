Erste Version von Torqueline, einer Open-World-Motorradsimulation.

- 16 Motorräder in 8 Klassen, 12 Events, 8 × 8 km Welt
- Fahrphysik mit 1000 Hz, einstellbare Fahrhilfen, Fahrwerks-Setup
- Wetter mit Wirkung: Bei Nässe sinkt der Grip, die KI bremst früher, Serien-Slicks werden gegen Sportreifen getauscht
- Replay, Telemetrie (CSV, UDP), Geisterfahrer, Mod-Pakete

**Windows x64:** ZIP entpacken, `torqueline.exe` starten. Das Programm ist nicht signiert, SmartScreen kann deshalb nachfragen.
**Linux x64:** glibc 2.35 oder neuer. `tar xzf` und `./torqueline`.

Grenzen: Renderer nur mit OpenGL (3.3 bis 4.6), kein Mehrspielermodus. Linux ist automatisch getestet, aber noch nicht auf echter Hardware.
