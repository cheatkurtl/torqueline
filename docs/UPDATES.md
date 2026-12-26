# Updates

`torqueline-launcher` liegt neben dem Spiel. Weitere Startoptionen gibt er an das Spiel weiter. Wer `torqueline` direkt startet, spielt ohne Update-Suche.

## Ablauf

1. `SHA256SUMS.txt` des neuesten Release von GitHub laden. Darin stehen Version, Dateiname und Prüfsumme.
2. Ist die Version neuer, das Paket nach `.update/` im Spielordner laden und die Prüfsumme vergleichen.
3. Entpacken und die neue Version probeweise mit `--version` starten. Startet sie auf diesem PC nicht, wird sie übersprungen.
4. Dateien austauschen. Ein Journal hält fest, was verschoben wird; nach Absturz oder Stromausfall stellt der nächste Launcher-Start die alte Version wieder her.

## Was erhalten bleibt

- Spielstände, Einstellungen, Replays: Sie liegen im Benutzerordner, den der Launcher nicht verändert.
- Alles in `mods/`: Vorhandene Pakete werden nie überschrieben.
- Eigene Dateien im Spielordner, außer in `data/` und `docs/`. Diese beiden Ordner werden ersetzt.

Die vorige Version liegt bis zum nächsten Update in `.update/old`.

## Abschalten und Fehler

- Im Spiel in den Einstellungen unter „Ansicht und Spiel“: „Automatische Updates“. Einmalig: `--no-update`.
- Protokoll: `launcher.log` im Benutzerordner (`%APPDATA%\Torqueline`, `~/.local/share/torqueline`).
- Der Spielordner muss beschreibbar sein, also nicht unter `C:\Program Files` entpacken.
- Linux braucht `curl` oder `wget`.

Der Launcher überträgt keine persönlichen Daten. GitHub sieht wie bei jedem Download die IP-Adresse.

Die Prüfsumme kommt aus demselben Release wie das Paket. Sie schützt vor beschädigten Downloads, nicht vor einem übernommenen GitHub-Konto.
