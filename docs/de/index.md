---
title: PDFs ordnen, umwandeln und komprimieren
hide:
  - navigation
  - toc
---

# PDFKram

PDFKram ist eine kleine Windows-App, um offline mit PDFs zu arbeiten. Sie braucht keine Installation
und verschickt die Dateien nirgendwohin. Damit lassen sich:

- Seiten umsortieren, zusammenführen und aufteilen
- Seiten in Bilder und Bilder in Seiten umwandeln
- Scans gerade richten
- die Bilder in einem PDF verkleinern

PDFKram lässt sich im Fenster oder auf der Kommandozeile bedienen, es ist beide Male dieselbe
`pdfkram.exe`.

[PDFKram herunterladen](download.md){ .md-button .md-button--primary }
[Bedienung](usage/index.md){ .md-button } [Kommandozeile](command-line.md){ .md-button }

![PDFKram mit den 93 Seiten von NASAs Spinoff 1999 als Miniaturansichten, drei davon ausgewählt](../assets/screenshots/home-de-light.png#only-light)
![PDFKram mit den 93 Seiten von NASAs Spinoff 1999 als Miniaturansichten, drei davon ausgewählt](../assets/screenshots/home-de-dark.png#only-dark)

## Seiten sortieren und zusammenführen

PDFs und Bilder aufs Fenster ziehen, und jede Seite erscheint als Miniaturansicht, alle Dateien in
einem Raster. Danach die Seiten in die gewünschte Reihenfolge ziehen, auch über Dateien hinweg, und
alles als ein PDF speichern. Dabei lassen sich Seiten drehen, löschen oder duplizieren und leere
Seiten dazwischen einfügen. Rückgängig und Wiederholen nehmen jede Änderung zurück, und ein
Doppelklick öffnet eine Seite aus der Nähe.

[Seiten ordnen](usage/organize.md)

## Kleinere Dateien

Gescannte Dokumente bestehen meist aus Bildern, und die sind meistens um einiges grösser als nötig.
Komprimieren verkleinert sie auf die gewählte Auflösung, speichert sie als JPEG oder macht Textscans
schwarzweiss, womit sie oft nur noch einen Bruchteil so gross sind. Bei Farbscans kann der Text
scharf bleiben, während nur der Hintergrund kleiner wird. Bevor etwas geschrieben wird, zeigt
PDFKram die Seite, wie sie ist und wie sie danach aussähe.

[Komprimieren](usage/compress.md)

## Scans

Gerade richten und zuschneiden richtet schiefe Seiten aus und schneidet die dunklen Ränder des
Scanners weg, ohne die Seite neu zu kodieren. Leere Seiten finden sucht die leeren Rückseiten eines
beidseitigen Scans heraus. Wurden erst alle Vorderseiten und dann alle Rückseiten gescannt, bringt
Verschränken die Seiten wieder in die richtige Reihenfolge.

[Scans](usage/scans.md)

## Skripte

Jede Funktion läuft auch in einem Terminal oder einem Skript:

```
pdfkram merge out.pdf a.pdf b.pdf photo.jpg
pdfkram compress scan.pdf smaller.pdf --dpi 150 --bw
pdfkram split book.pdf chapters --at-bookmarks
```

[Kommandozeile](command-line.md)

## Nichts zu installieren

PDFKram ist eine einzige `pdfkram.exe`. Irgendwohin kopieren und starten, es gibt keinen Installer,
keine Laufzeitumgebung und kein Konto. Die Dateien bleiben auf dem eigenen Computer. PDFKram gibt es
auf Deutsch und Englisch, und es läuft unter Windows 10 (ab Version 1703) und Windows 11.
