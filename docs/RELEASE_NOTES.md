**1.1.1:** Der Launcher hielt das Spiel manchmal für laufend, wenn ein Virenscanner die Datei gerade prüfte, und verschob das Update auf den nächsten Start. Jetzt wartet er kurz.

Neu seit 1.1: ein Launcher, der das Spiel aktuell hält.

- `torqueline-launcher` sucht beim Start nach einer neuen Version, prüft und installiert sie und startet dann das Spiel
- Ohne Internet oder bei einem Fehler startet die vorhandene Version, ein abgebrochenes Update wird zurückgenommen
- Spielstände, Einstellungen und Mods bleiben erhalten
- Abschaltbar in den Einstellungen („Automatische Updates“)

**Von 1.0.0:** Dieses Paket einmal von Hand laden, danach geht es automatisch. Einstellungen und Bestzeiten werden übernommen.

**Windows x64:** ZIP entpacken, `torqueline-launcher.exe` starten. Das Programm ist nicht signiert, SmartScreen kann deshalb nachfragen.
**Linux x64:** glibc 2.35 oder neuer. `tar xzf` und `./torqueline-launcher`.

Grenzen: Renderer nur mit OpenGL (3.3 bis 4.6), kein Mehrspielermodus. Linux ist automatisch getestet, aber noch nicht auf echter Hardware.
