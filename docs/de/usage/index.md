# Bedienung

`pdfkram.exe` ohne Argumente oder mit den zu öffnenden Dateien starten, dann öffnet sich das
Fenster. Die Seiten aller geöffneten Dateien erscheinen als Miniaturansichten in einem Raster, in
der Reihenfolge, in der sie gespeichert werden. Dieselben Funktionen gibt es auch für ein Terminal
oder ein Skript, siehe [Kommandozeile](../command-line.md).

![Das Fenster mit Spinoff 1999 und der Pressemappe zu Apollo 11, 347 Seiten aus 2 Dateien, die Befehlsleiste über den Seiten](../../assets/screenshots/window-de-light.png#only-light)
![Das Fenster mit Spinoff 1999 und der Pressemappe zu Apollo 11, 347 Seiten aus 2 Dateien, die Befehlsleiste über den Seiten](../../assets/screenshots/window-de-dark.png#only-dark)

## Dateien öffnen

- **Öffnen** fängt mit den gewählten Dateien neu an. **Hinzufügen** hängt ihre Seiten an die
  vorhandenen an und hat auch **Leere Seite**, die eine leere Seite ans Ende setzt.
- PDFs und Bilder lassen sich aufs Fenster ziehen. Auf die Seiten gezogen, kommen sie dorthin, wo
  sich die Lücke öffnet. Beim Ziehen erscheinen oben und unten Streifen, die sie an den Anfang oder
  ans Ende setzen.
- Bilder (JPEG, PNG, TIFF, BMP, GIF und WebP) werden zu eigenen Seiten, so gross wie das Bild bei
  seiner Auflösung. JPEGs werden unverändert übernommen und nicht neu kodiert. Ein animiertes GIF
  ergibt eine Seite mit seinem ersten Bild.

## Die Befehlsleiste

| Schaltfläche                | Macht                                                                                           |
| --------------------------- | ----------------------------------------------------------------------------------------------- |
| Öffnen, Hinzufügen          | Dateien laden, siehe oben                                                                       |
| Speichern                   | [Die Seiten speichern, aufteilen und exportieren](save.md), als PDFs                            |
| Exportieren                 | Seiten als Bilder oder die in den PDFs eingebetteten Bilder                                     |
| Rückgängig, Wiederholen     | Jede Änderung an den Seiten zurücknehmen und wiederholen (++"Strg"+z++, ++"Strg"+y++)           |
| Links drehen, Rechts drehen | Die ausgewählten Seiten drehen                                                                  |
| Löschen                     | Die ausgewählten Seiten entfernen                                                               |
| Komprimieren                | Einstellen, wie die Bilder der ausgewählten oder aller Seiten [komprimiert](compress.md) werden |
| Scans                       | [Gerade richten und zuschneiden, leere Seiten finden, verschränken](scans.md)                   |

Das Menü hinter **…** hat:

- Duplizieren (++"Strg"+d++)
- Grössere und Kleinere Miniaturansichten
- Alle Seiten entfernen
- Über PDFKram, wo sich die Sprache wählen und die Hinweise zu verwendeter Software lesen lassen

## Auswahl

Seiten werden über ihre Kontrollkästchen ausgewählt. Die Zeile über den Seiten zeigt, wie viele
ausgewählt sind, und hat Alle auswählen (++"Strg"+a++) und Auswahl aufheben
(++"Strg"+"Umschalt"+a++).

Diese Befehle wirken auf die ausgewählten Seiten und bleiben ausgegraut, bis Seiten ausgewählt sind:

- Drehen
- Löschen
- Duplizieren
- Als Bild kopieren

Diese wirken auf die ausgewählten Seiten, oder auf alle, wenn nichts ausgewählt ist:

- Speichern
- Exportieren
- Komprimieren
- die Befehle unter Scans

## Schliessen

Beim Schliessen des Fensters mit ungespeicherten Änderungen fragt PDFKram zuerst, ob sie gespeichert
werden sollen.
