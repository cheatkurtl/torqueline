# Aufbau

```
src/core      Mathematik, Jobsystem, Profiler, Dateien, INI
src/physics   Motorrad, Reifen, Antrieb, Fahrerbalance
src/world     Gelände, Straßen, Objekte, Kollision, Sichtbarkeit
src/audio     Klangsynthese und 3D-Mischung
src/render    OpenGL-Renderer, Modelle, Schrift
src/platform  Win32/WGL/XInput/WASAPI und X11/GLX/evdev/ALSA
src/game      sim_*: Regeln, KI, Replay (ohne Fenster testbar); Rest: Anwendung
```

## Koordinaten

Rechtshändig, Meter, Y nach oben. Fahrzeug: +Z vorn, +Y oben, +X **links**. Neigung nach rechts ist eine positive Drehung um Z.

## Physik

- Fester Schritt von 1 ms, ausgeführt in Blöcken zu 10 ms. Die Darstellung interpoliert.
- Ein Starrkörper mit zwei Rädern. Jedes Rad hat eigene Drehzahl, Federweg und Schlupfzustand.
- Reifen: Magic-Formula-Kurve über kombinierten Schlupf, Einlauflänge, Sturzseitenkraft, eigene Beiwerte je Mischung und Untergrund, Nässe.
- Motorrad im Gleichgewicht halten: Der simulierte Fahrer lenkt gegen, wie echte Fahrer es tun. Der Spieler gibt die gewünschte Neigung vor. Das Fahrzeug kippt, wenn der Grip dafür nicht reicht.
- Fahrhilfen sind einzeln abschaltbar. „Stabilität“ ist die einzige, die Zusatzkräfte einsetzt. Bei 0 % wirken nur Reifen, Gewicht und Kreiselkräfte.

## Welt

Eine Höhenkarte mit 2 m Raster über 8192 m, dazu drei feinere Ausschnitte für Motocross-Strecke, Arena und Stuntpark. Straßen schneiden sich über Abstandsfelder ins Gelände ein. Physik und Grafik lesen dieselben Daten. Die Welt entsteht beim Start auf allen Kernen in rund drei Sekunden und ist auf jedem Rechner gleich.

## Renderer

- Gelände: CDLOD-Quadtree mit weichem Übergang, Verdeckungsprüfung gegen die Höhenkarte
- Wald: nahe Bäume als Geometrie, ferne als Impostor mit Normalen, gezeichnet in Blöcken
- Reihenfolge: Objekte, Gras und nahe Bäume zuerst, danach das Gelände von vorn nach hinten. So läuft der teure Bodenshader nur dort, wo er sichtbar bleibt.
- Drei Schattenkaskaden, GGX, SSAO, Bloom, Bewegungsunschärfe, ACES, FXAA
- Materialien entstehen auf Arbeitsthreads und werden mit höchstens 512 KiB je Bild von grob nach fein hochgeladen.
- Shader-Binärcache je Treiber, Kompilierung vollständig beim Start, kein Nachladen während der Fahrt
- Dynamische Auflösung nach gemessener GPU-Zeit

## Leistung

Gemessen auf Core i7-4910MQ und Quadro K2100M (2013), 1920 × 1080, Stufe „Hoch“, ohne dynamische Auflösung:

| Szene | Bildzeit | davon CPU |
|---|---|---|
| Rundkurs, 6 Fahrer | 26.42 ms (38 fps) | 1.41 ms |
| Motocross, 6 Fahrer | 26.37 ms (38 fps) | 1.66 ms |
| Supermoto, 6 Fahrer | 27.07 ms (37 fps) | 1.58 ms |
| Enduro im Wald | 33.70 ms (30 fps) | 1.98 ms |
| Passstraße | 25.92 ms (39 fps) | 0.95 ms |

Die Grenze ist auf diesem Rechner immer die GPU. Neu messen: `torqueline --event <id> --ai --bench 10 --quality 2`.
