# Updates

Das Spiel fragt beim Öffnen nach, ob es eine neue Version gibt, und zeigt dann „Neues Update verfügbar“ mit „Jetzt installieren“ und „Später“. Bei „Jetzt installieren“ beendet es sich, `torqueline-launcher` tauscht die Dateien aus und startet die neue Version.

Wer `torqueline-launcher` selbst startet, bekommt neue Versionen ohne Nachfrage vor dem Spiel. Weitere Startoptionen gibt er an das Spiel weiter. Die Verknüpfungen des Installers starten ihn mit `--no-update`: Er repariert dann nur ein unterbrochenes Update, gefragt wird im Spiel.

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
- Der Spielordner muss beschreibbar sein, also nicht `C:\Program Files`. Der Installer nimmt `%LOCALAPPDATA%\Programs\Torqueline`.
- Der Installer lässt sich auch ohne Fenster nutzen: `Torqueline-Setup.exe /S /D=<Ordner>`, entfernen mit `uninstall.exe /S`. Protokoll: `%TEMP%\torqueline-setup.log`.
- Das ZIP im Release ist das Paket, das die Updates laden. Zum Installieren braucht man es nicht.
- Linux braucht `curl` oder `wget`.

Der Launcher überträgt keine persönlichen Daten. GitHub sieht wie bei jedem Download die IP-Adresse.

Die Prüfsumme kommt aus demselben Release wie das Paket. Sie schützt vor beschädigten Downloads, nicht vor einem übernommenen GitHub-Konto.
