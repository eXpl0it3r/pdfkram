# Speichern, aufteilen und exportieren

Bis zum Speichern rührt PDFKram die Dateien nicht an. Es führt eine Liste, welche Seite welcher
Datei wohin kommt, und schreibt daraus ein neues PDF.

## Das Menü „Speichern“

![Das Menü „Speichern“ geöffnet über den Seiten](../../assets/screenshots/save-menu-de-light.png#only-light)
![Das Menü „Speichern“ geöffnet über den Seiten](../../assets/screenshots/save-menu-de-dark.png#only-dark)

| Eintrag | Macht |
|---|---|
| Als PDF speichern… (++"Strg"+s++) | Schreibt alle Seiten, jede so komprimiert, wie für sie eingestellt |
| Ausgewählte Seiten als PDF speichern… | Schreibt nur die ausgewählten Seiten |
| Komprimieren und speichern unter… | Komprimiert alle Seiten gleich und speichert sofort, egal, was für die Seiten eingestellt ist |
| In einzelne Dateien aufteilen… | Schreibt die Seiten in mehrere Dateien, siehe unten |
| Schnelle Webanzeige | Schreibt die Datei so, dass ein Browser die erste Seite zeigt, bevor der Rest geladen ist |
| Metadaten weglassen | Lässt den Titel, den Autor und die übrigen Dokumentinformationen weg, ebenso die XMP-Metadaten und was andere Apps in der Datei ablegen |

Schnelle Webanzeige und Metadaten weglassen bleiben angehakt, bis sie wieder abgewählt werden, für
jede gespeicherte Datei.

Alle Seiten über eine der geöffneten Dateien zu speichern geht, PDFKram macht mit der gespeicherten
Datei weiter. Ausgewählte Seiten und aufgeteilte Teile können nicht über eine geöffnete Datei
gespeichert werden, da die weggelassenen Seiten noch aus ihr kommen.

## In einzelne Dateien aufteilen

![Der Dialog zum Aufteilen für Spinoff 1999, eingestellt auf Aufteilen an den Lesezeichen in 9 Dateien](../../assets/screenshots/split-dialog-de-light.png#only-light)
![Der Dialog zum Aufteilen für Spinoff 1999, eingestellt auf Aufteilen an den Lesezeichen in 9 Dateien](../../assets/screenshots/split-dialog-de-dark.png#only-dark)

Der Dialog teilt die Seiten auf eine von drei Arten auf und fragt dann nach dem Ordner für die
Teile:

- **Alle paar Seiten**, etwa alle 10 Seiten
- **Nach Seitenbereichen**, eine Datei pro Bereich, etwa `1-3,4-9,10-`
- **An den Lesezeichen**, eine Datei pro Lesezeichen der obersten Ebene, nach ihm benannt. Diese
  Option erscheint nur bei Dateien mit Lesezeichen und sagt, wie viele Dateien entstehen.

## Was mitkommt

Wenn Seiten aus mehreren Dateien in eine kommen:

- Anmerkungen und Formularfelder bleiben erhalten. Gleichnamige Felder aus verschiedenen Dateien
  werden umbenannt, damit sie sich nicht gegenseitig ausfüllen.
- Links auf Seiten, die nicht mitgekommen sind, werden entfernt.
- Lesezeichen kommen so weit mit wie ihre Seiten. Fehlt die Seite eines Lesezeichens, rücken die
  Lesezeichen darunter an seine Stelle. Die Lesezeichen jeder Datei folgen auf die der Datei davor.
- Benannte Ziele fallen weg.
- Die Dokumentinformationen und die XMP-Metadaten kommen aus dem ersten PDF.

## Exportieren

Das Menü **Exportieren** oder das Kontextmenü einer Seite schreibt Seiten als Bilder:

- **Seiten als Bilder…** rendert die ausgewählten oder alle Seiten als PNG oder JPEG mit einer
  wählbaren Auflösung, standardmässig 150 DPI, in einen Ordner.
- **Eingebettete Bilder…** schreibt die Bilder in den PDFs so, wie sie gespeichert sind, JPEGs
  Byte für Byte, ohne etwas zu rendern. Sie heissen nach der Datei und der Seite, etwa
  `scan_p1_1.jpg`. Haben zwei geöffnete Dateien denselben Namen, folgt darauf die Stelle der Datei
  in der Liste, etwa `scan_2_p1_1.jpg`.

Dieselben Funktionen gibt es auf der [Kommandozeile](../command-line.md): `pages`, `split`,
`to-images` und `extract-images`.
