# Wühlgänge für GeoWorks 1 – Version 1.0.1

Ein Schiebe-Labyrinth unter der Wiese: Maulwurf, Hamster, Kaninchen und Dachs
sammeln Vorräte für den Winter. Wer dran ist, schiebt ein Erdstück in eine Reihe,
dadurch ändern sich die Gänge, und läuft dann los. Zwei bis vier Spieler, jeder
ein Mensch oder der Computer. Native 8086-Anwendung für GeoWorks 1.* (Ensemble
1.2 / GeoWorks 1.28), entstanden aus
[Wühlgänge für FreeGEOS](https://github.com/JMGeithain/FreeGEOS-Wuehlgaenge).

![Spiel in GeoWorks 1.28](docs/wuehlgaenge.gif)

| 64K-Treiber `BB72_64.GEO` | VGA 640 x 480 |
|---|---|
| ![64K](docs/spiel-64k.png) | ![VGA](docs/spiel-vga.png) |

Fertiges Programm: unter *Releases* oder `WUEHL.GEO` hier im Repo. Bedienung und
Installation:
[liesmich.txt](liesmich.txt). Änderungen: [CHANGELOG.md](CHANGELOG.md).

## Regeln

1. **Schieben:** Das freie Erdstück (rechts oben) drehen und auf einen Pfeil am
   Rand klicken. Die Reihe rückt ein Feld weiter; was am anderen Ende
   herausfällt, ist das nächste freie Stück. Sofort zurückschieben geht nicht
   (grauer Stein). Tiere fahren mit; wer herausfällt, springt vorn wieder hinein.
2. **Laufen:** Ein leuchtendes Feld anklicken. Alles auf dem Weg wird
   eingesammelt. Stehen bleiben ist erlaubt.
3. Immer liegen fünf Vorräte bereit, die goldene Nuss zählt drei. Wer zuerst 8,
   12 oder 18 hat, gewinnt.
4. Nach jeder Runde dreht der **Regenwurm** irgendwo ein Erdstück (abschaltbar).

## Anders als unter FreeGEOS

- Die Bilder sind für die 16 Standardfarben neu abgestimmt, Mischtöne sind
  gerastert. Es gibt sie in sechs Größen, von EGA bis 1920 x 1080.
- Schrift ist Berkeley, in sehr großen Fenstern wächst sie nicht ganz mit.
- *Neues Spiel* ist eine Tafel auf dem Feld, die das Programm selbst zeichnet.
- Der Computer denkt in kleinen Schritten nach, während sich alles weiter bewegt.
- Töne kommen aus dem PC-Lautsprecher.
- Spielstand und Optionen stehen in `GEOWORKS\STATE\WUEHL.SAV`.

## Quelltext

| Datei | Inhalt |
|---|---|
| `app/wuehl.c` | Konstanten, Texte, Zustand, Eingaben, Spielstand – **hier anfangen** |
| `app/wglogik.c` | Spielablauf: schieben, laufen, sammeln |
| `app/wgregel.c` | Regeln und Computergegner |
| `app/wgbeweg.c` | alles, was sich bewegt |
| `app/wgbild.c`, `app/wgmal.c` | Wiese, Gänge, Tiere; Bilder im Speicher zusammensetzen |
| `app/wgtafel.c`, `app/wgneu.c` | Leiste, Knöpfe, Schilder, Tafeln |
| `app/wgton.c` | Klänge |
| `app/geruest.nasm`, `app/geos.h` | Verbindung zu GEOS: Nachrichten, Tick, Kernelaufrufe, Info-Dialog |
| `app/bilder.*` | erzeugt von `tools/make_sprites.py` |
| `tools/pack_geo.py` | baut die GEO-Datei: Programm, Menüs, Hilfe, Symbole, Bilder |
| `tools/geruest.geo` | Oberflächen-Gerüst aus Kugeldrache 1.0 (ohne Code) |

Code und Daten liegen zusammen in einem Segment von höchstens 64 KB, der Stapel
woanders. Darum dürfen im C-Teil keine Zeiger auf lokale Variablen entstehen;
alles, wovon eine Adresse gebraucht wird, ist `static`.

Die Bilder (knapp 300 KB) sind eigene Ressourcen ab Nummer 12. GEOS lädt nur die
Blöcke der gerade benutzten Größe und darf sie jederzeit wieder wegwerfen.
Gesperrt werden sie mit dem Kernelaufruf 147: Er lädt eine Ressource nach, wenn
sie fehlt. `MemLock` (5) tut das nicht und liefert dann das Segment 0.

## Bauen und testen

Gebraucht werden `nasm`, `python3` und Open Watcom (`wcc`, `wlink`); das Watcom
aus `~/pcgeos-1-sdk-v2` wird von selbst gefunden.

```sh
sh build.sh            # WUEHL.GEO
sh build.sh alles      # dazu Bilder und Symbol neu (numpy, pillow, cairocffi)
sh tests/test.sh       # Emulator-Test (unicorn, pillow), dauert lange
sh tools/make_release.sh 1.0.1   # ZIP für ein Release nach out/
```

## Stand

Geprüft in GeoWorks 1.28: unter DOSBox 0.74 mit VGA 640x480 und 640x350, in Basebox
mit dem 64K-Treiber `BB72_64.GEO`. Start aus dem GeoManager, Maus und Tasten, Tipp,
Menüs, Hilfe, Info, eine ganze Partie der Computer, verlassen und fortsetzen. Im
Emulator-Test stimmen Schieben und Wege mit einer zweiten Rechnung überein, und der
Computer spielt ganze Partien in Fenstern von 400x300 bis 1911x1010, ohne dass
Bildreste stehen bleiben. Noch nicht geprüft: Minimieren im echten GeoWorks, echte
alte Rechner. Die Töne sind noch nicht angehört.
Das breitere Info-Fenster von 1.0.1 ist bisher nur im Emulator-Test geprüft.

## Lizenz

Apache-Lizenz 2.0, Copyright 2026 Johannes Möller.
