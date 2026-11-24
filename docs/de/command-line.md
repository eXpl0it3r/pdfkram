# Kommandozeile

`pdfkram.exe` läuft auf der Kommandozeile, wenn das erste Argument ein Befehl ist. Ohne Argumente
oder nur mit Dateien öffnet sich stattdessen das Fenster und meldet, welche Dateien sich nicht
öffnen lassen. Die Befehle und ihre Ausgaben sind auf Englisch.

```
pdfkram <command> <arguments> [options]
```

Drei Befehle geben Auskunft über das Programm selbst:

- `pdfkram help` listet alle Befehle
- `pdfkram version` zeigt die Versionen von PDFKram, PDFium und qpdf
- `pdfkram licenses` gibt die Lizenzen der verwendeten Software aus

## Seitenbereiche

Wo ein Befehl Seiten nimmt, werden sie als Bereiche angegeben, ab 1 gezählt:

| Bereich | Seiten                                       |
| ------- | -------------------------------------------- |
| `3`     | Seite 3                                      |
| `1-3,7` | die Seiten 1, 2, 3 und 7                     |
| `10-`   | Seite 10 bis zur letzten                     |
| `z`     | die letzte Seite                             |
| `5-1`   | die Seiten 5 bis 1, rückwärts                |
| `3,1-2` | Seite 3, dann 1 und 2, in dieser Reihenfolge |

## Optionen für jedes geschriebene PDF

Jeder Befehl, der ein PDF schreibt, versteht auch diese Optionen:

`--web`
:   Schnelle Webanzeige: Ein Browser zeigt die erste Seite, bevor der Rest der Datei geladen ist.

`--no-metadata`
:   Lässt die Dokumentinformationen (Titel, Autor, …), die XMP-Metadaten und alles, was andere Apps
    in der Datei ablegen, weg.

## Exit-Codes

| Code | Bedeutet                                                                                                         |
| ---- | ---------------------------------------------------------------------------------------------------------------- |
| 0    | Fertig                                                                                                           |
| 1    | Ein Fehler, etwa eine Datei, die es nicht gibt oder die sich nicht lesen lässt. Die Meldung beginnt mit `Error:` |
| 2    | Falsche Argumente. Die Meldung zeigt, wie der Befehl verwendet wird                                              |

## Befehle

### info

```
pdfkram info <file.pdf>
```

Zeigt Folgendes über die Datei:

- die PDF-Version
- die Seitenzahl
- ob die Datei verschlüsselt ist
- wie viele Seiten PDFium rendern kann

```
> pdfkram info apollo-11-press-kit.pdf
File:       apollo-11-press-kit.pdf
Version:    1.6
Pages:      254
Encrypted:  no
Renderable: 254 pages
```

### merge

```
pdfkram merge <output.pdf> <input>...
```

Schreibt alle Seiten der Eingaben hintereinander. Eingaben können PDFs und Bilder sein, JPEGs kommen
unverändert hinein. Lesezeichen, Links und Formularfelder kommen mit, siehe [Was
mitkommt](usage/save.md#was-mitkommt).

```
pdfkram merge out.pdf a.pdf b.pdf photo.jpg
```

### from-images

```
pdfkram from-images <output.pdf> <image>...
```

Macht aus Bildern Seiten, jede so gross wie das Bild bei seiner Auflösung. JPEGs kommen unverändert
hinein, ohne sie neu zu kodieren. Es ist `merge` unter anderem Namen.

```
pdfkram from-images receipts.pdf scan-*.jpg
```

### pages

```
pdfkram pages <input.pdf> <ranges> <output.pdf>
```

Schreibt die angegebenen Seiten in der angegebenen Reihenfolge. Dieselbe Seite darf mehrmals
vorkommen.

```
pdfkram pages in.pdf 3,1-2,10- out.pdf
```

### delete

```
pdfkram delete <input.pdf> <ranges> <output.pdf>
```

Schreibt alle Seiten ausser den angegebenen.

```
pdfkram delete in.pdf 2-4,z out.pdf
```

### rotate

```
pdfkram rotate <input.pdf> <degrees> <output.pdf> [ranges]
```

Dreht Seiten im Uhrzeigersinn um 90, 180 oder 270 Grad. Ohne Bereiche werden alle Seiten gedreht.

```
pdfkram rotate in.pdf 90 out.pdf 1,3
```

### split

```
pdfkram split <input.pdf> <folder> --every <n>
pdfkram split <input.pdf> <folder> --ranges <ranges>
pdfkram split <input.pdf> <folder> --at-bookmarks
```

Schreibt Gruppen von Seiten in einzelne Dateien im Ordner:

- `--every 10` alle 10 Seiten in eine Datei, mit Namen `<input>_part1.pdf` und so weiter. Ab 10
  Teilen bekommen die Nummern führende Nullen, `<input>_part01.pdf`, damit die Dateien richtig
  sortiert sind.
- `--ranges 1-3,4-` eine Datei pro Bereich
- `--at-bookmarks` eine Datei von jedem Lesezeichen der obersten Ebene bis zum nächsten, nach dem
  Lesezeichen benannt, etwa `1 Cover.pdf`

```
pdfkram split book.pdf chapters --at-bookmarks
```

### interleave

```
pdfkram interleave <scan.pdf> <output.pdf> [--backs-in-order]
pdfkram interleave <fronts.pdf> <backs.pdf> <output.pdf> [--backs-in-order]
```

Bringt einen beidseitigen Scan, bei dem erst alle Vorderseiten und dann alle Rückseiten gescannt
wurden, in die richtige Reihenfolge. Mit einer Datei bildet ihre erste Hälfte die Vorderseiten und
die zweite die Rückseiten. Mit zwei enthält die erste die Vorderseiten und die zweite die
Rückseiten, die gleich viele Seiten brauchen wie die Vorderseiten, oder eine weniger. Die Rückseiten
werden von der letzten Seite her genommen, wie sie aus einem umgedrehten Stapel kommen, ausser mit
`--backs-in-order`.

```
pdfkram interleave fronts.pdf backs.pdf letter.pdf
```

### straighten

```
pdfkram straighten <input> <output.pdf> [--pages <ranges>]
```

Richtet schiefe Scans aus und beschneidet dunkle Scannerränder, ohne etwas neu zu kodieren. Danach
steht in der Ausgabe, wie viele Seiten gerade gerichtet und beschnitten wurden.

```
> pdfkram straighten apollo-11-press-kit.pdf straight.pdf
Straightened 19 and trimmed the edges of 0 of 254 pages, wrote straight.pdf
```

### remove-blank

```
pdfkram remove-blank <input> <output.pdf> [--pages <ranges>]
```

Lässt die Seiten weg, auf denen so gut wie nichts zu sehen ist, etwa die leeren Rückseiten eines
beidseitigen Scans. `--pages` schränkt ein, welche Seiten geprüft werden. Wenn alle Seiten leer
sind, wird nichts geschrieben.

```
> pdfkram remove-blank spinoff-1993.pdf no-blank.pdf
Removed 2 blank pages (5, 7), wrote no-blank.pdf
```

### to-images

```
pdfkram to-images <input.pdf> <folder> [--dpi 150] [--format png|jpg] [--quality 90] [--pages <ranges>]
```

Rendert Seiten in Bilddateien, die nach der Eingabe und der Seitenzahl benannt sind, etwa
`report_001.png`, mit so vielen Stellen, wie die Seitenzahl braucht.

`--dpi`
:   Die Auflösung, standardmässig 150

`--format`
:   `png` (der Standard) oder `jpg`

`--quality`
:   Die JPEG-Qualität von 1 bis 100, standardmässig 90

```
pdfkram to-images in.pdf pages --dpi 300 --format jpg --pages 1-5
```

### extract-images

```
pdfkram extract-images <input.pdf> <folder> [--pages <ranges>]
```

Schreibt die in den Seiten eingebetteten Bilder so, wie sie gespeichert sind, JPEGs Byte für Byte.

```
pdfkram extract-images in.pdf images
```

### images

```
pdfkram images <input.pdf>
```

Listet die Bilder auf den Seiten mit ihrer Grösse, Auflösung, Farbe, Bittiefe und Kodierung auf, und
was `compress` mit seinen Standardwerten damit machen würde.

```
> pdfkram images apollo-11-press-kit.pdf
 Width x Height    DPI Color Bits Encoding       Bytes
  2552 x 3304      300  gray    1 CCITTFax       57713
  2552 x 3304      300  gray    1 CCITTFax       72044
...
```

### compress

```
pdfkram compress <input.pdf> <output.pdf> [--dpi 150] [--quality 75] [--gray] [--bw] [--mrc] [--keep-jpegs]
```

Verkleinert Bilder auf die Auflösung und speichert sie als JPEG. Zuerst zeigt die Ausgabe, was sich
ändern würde, und wenn sich nichts ändert, wird keine Datei geschrieben.

`--dpi`
:   Bilder, die mit einer höheren Auflösung dargestellt werden, werden darauf verkleinert,
    standardmässig 150

`--quality`
:   Die JPEG-Qualität von 1 bis 100, standardmässig 75

`--gray`
:   Wandelt Farbbilder in Graustufen um

`--bw`
:   Macht graue und farbige Scans schwarzweiss und speichert sie als JBIG2, für Textscans

`--mrc`
:   Teilt Farbscans in scharfen Text (JBIG2) über einem Hintergrund mit der Auflösung (JPEG) auf

`--keep-jpegs`
:   Lässt JPEGs, die nicht verkleinert werden müssen, wie sie sind

```
> pdfkram compress spinoff-1993.pdf smaller.pdf --bw
146 images, 23.8 MB, drawn at up to 151 DPI
- 146 get stored black and white as JBIG2
Shrank 146 of 146 images
24.8 MB -> 4.9 MB (20 %)
```

Unter [Komprimieren](usage/compress.md) steht, wie sich die Einstellungen auf echte Dokumente
auswirken.
