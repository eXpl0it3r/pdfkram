# Komprimieren

Den grössten Teil eines gescannten PDFs machen seine Bilder aus, und die sind oft grösser
gespeichert als nötig. **Komprimieren** in der Befehlsleiste stellt ein, wie die Bilder der
ausgewählten oder aller Seiten beim Speichern verkleinert werden.

![Der Dialog zum Komprimieren für eine Seite von Spinoff 1993, links die Einstellungen, rechts die Seite, wie sie ist und wie sie danach aussähe](../../assets/screenshots/compress-dialog-de-light.png#only-light)
![Der Dialog zum Komprimieren für eine Seite von Spinoff 1993, links die Einstellungen, rechts die Seite, wie sie ist und wie sie danach aussähe](../../assets/screenshots/compress-dialog-de-dark.png#only-dark)

## Der Dialog

Der Dialog zeigt zuerst, was er gefunden hat und was er damit machen würde, etwa „146 Bilder, 23,8
MB, mit bis zu 151 DPI dargestellt“, und wie viele davon verkleinert oder neu kodiert werden.
Darunter zeigt er eine Seite, wie sie jetzt ist und wie sie danach aussähe, mit der Grösse ihrer
Bilder in beiden Fällen. So lässt sich prüfen, ob der Text lesbar bleibt, bevor etwas geschrieben
wird.

| Einstellung                                             | Macht                                                                                                                                                                                                                        |
| ------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Auflösung (DPI)                                         | Bilder, die mit einer höheren Auflösung dargestellt werden, verkleinert PDFKram auf diesen Wert. 150 genügt für Bildschirme und die meisten Ausdrucke, 300 hält auch Kleingedrucktes scharf                                  |
| JPEG-Qualität                                           | Die Qualität, mit der Bilder als JPEG gespeichert werden, standardmässig 75                                                                                                                                                  |
| JPEGs immer mit dieser Qualität neu kodieren            | Ohne diese Option bleibt ein JPEG, das nicht verkleinert werden muss, genau so, wie es ist                                                                                                                                   |
| Farbbilder in Graustufen umwandeln                      | Speichert Farbbilder in Graustufen                                                                                                                                                                                           |
| Schwarzweiss für Textscans                              | Macht Scans schwarzweiss und speichert sie als JBIG2. Meist mit Abstand am kleinsten, aber Fotos leiden                                                                                                                      |
| Scharfer Text über kleinerem Hintergrund, für Farbscans | Speichert den Text als schwarzweisses JBIG2 mit 300 DPI in seiner ursprünglichen Farbe, über dem Rest der Seite als JPEG mit der eingestellten Auflösung. Das nennt sich Mixed Raster Content. Bilder bleiben im Hintergrund |

**Übernehmen** stellt das für die Seiten ein, und jede bekommt eine Markierung mit ihren
Einstellungen. **Speichern unter…** komprimiert die Seiten und speichert sie sofort.

## Was beim Speichern passiert

- Seiten können verschiedene Einstellungen haben. Ein Bild, das auf mehreren Seiten vorkommt,
  bekommt die schonendste davon und bleibt, wie es ist, wenn eine der Seiten nicht komprimiert wird.
- Die ursprünglichen Bilder bleiben bis zum Speichern unberührt, deshalb wird ein Bild nie zweimal
  komprimiert, auch wenn sich die Einstellungen nochmals ändern.
- **Komprimierung entfernen** im Kontextmenü einer Seite nimmt die Einstellungen wieder weg.
- **Speichern > Komprimieren und speichern unter…** komprimiert alle Seiten gleich und speichert
  sofort, egal, was für die Seiten eingestellt ist.

## Was zu erwarten ist

Wie stark eine Datei schrumpft, hängt davon ab, wie ihre Bilder gespeichert sind. Drei Dokumente der
NASA, mit der Kommandozeile komprimiert:

| Dokument                                                                                 | Einstellungen                              | Vorher  | Nachher        |
| ---------------------------------------------------------------------------------------- | ------------------------------------------ | ------- | -------------- |
| Spinoff 1993, 146 Seiten, in Farbe mit 150 DPI gescannt                                  | Schwarzweiss                               | 24,8 MB | 4,9 MB (20 %)  |
|                                                                                          | 100 DPI                                    | 24,8 MB | 15,1 MB (61 %) |
|                                                                                          | Scharfer Text über kleinerem Hintergrund   | 24,8 MB | 22,6 MB (91 %) |
| Spinoff 1999, 93 Seiten, gesetzt, mit Fotos                                              | 100 DPI, Qualität 60                       | 4,1 MB  | 3,0 MB (74 %)  |
|                                                                                          | Die Standardwerte, 150 DPI und Qualität 75 | 4,1 MB  | 3,8 MB (93 %)  |
| Pressemappe zu Apollo 11, 254 Seiten schwarzweiss gescannt, 16 davon Fotos in Graustufen | Die Standardwerte                          | 28,0 MB | 17,3 MB (62 %) |
|                                                                                          | 100 DPI                                    | 28,0 MB | 15,2 MB (54 %) |

Die Textseiten der Pressemappe sind bereits schwarzweiss (CCITT, wie viele Büroscanner sie
speichern) und bleiben, wie sie sind. Die ganze Ersparnis kommt also von den 16 Fotoseiten.

Ein JPEG wird nie mit einer höheren Qualität neu kodiert, als es hatte, denn das macht es nur
grösser. Einen Farbscan in Graustufen umzuwandeln, spart wenig, wenn seine Farben mit einer tieferen
Auflösung gespeichert wurden als seine Helligkeit, wie es die meisten Scanner machen. Bei Spinoff
1993 war es bestenfalls etwa ein Zehntel.

Dieselben Einstellungen gibt es auf der Kommandozeile als
[`pdfkram compress`](../command-line.md#compress).
