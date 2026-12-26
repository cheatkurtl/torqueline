# UDP-Telemetrie

Einschalten unter *Einstellungen → Ansicht und Spiel*. Das Spiel sendet 60 Pakete je Sekunde an `127.0.0.1`, Port 20777 oder `port` im Abschnitt `[telemetry]` der `config.ini`. An andere Rechner wird nichts gesendet.

Ein Paket hat 80 Byte, Little Endian: die Kennung `TQL1`, danach 19 Werte als `float32`.

| Nr. | Feld | Einheit | Nr. | Feld | Einheit |
|---|---|---|---|---|---|
| 1 | Zeit | s | 11 | Federweg hinten | m |
| 2 | Tempo | m/s | 12 | Reifennutzung vorn | 1 = Haftgrenze |
| 3 | Drehzahl | U/min | 13 | Reifennutzung hinten | 1 = Haftgrenze |
| 4 | Gang | | 14 | Längsbeschleunigung | g |
| 5 | Gas | 0–1 | 15 | Querbeschleunigung | g |
| 6 | Vorderbremse | 0–1 | 16 | Position X | m |
| 7 | Hinterbremse | 0–1 | 17 | Position Y (Höhe) | m |
| 8 | Neigung | Grad | 18 | Position Z | m |
| 9 | Nickwinkel | Grad | 19 | Strecke | m |
| 10 | Federweg vorn | m | | | |

```python
import socket, struct
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 20777))
while True:
    d = s.recv(256)
    if d[:4] == b"TQL1":
        t, speed, rpm, gear, *_ = struct.unpack("<19f", d[4:80])
        print(f"{speed * 3.6:5.0f} km/h  {rpm:6.0f} U/min  Gang {gear:.0f}")
```

Der CSV-Export in der Telemetrieansicht (Enter) enthält dieselben Felder mit 100 Zeilen je Sekunde.
