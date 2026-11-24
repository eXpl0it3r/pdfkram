# Testdokumente

Die Tests und die Screenshots auf dieser Website verwenden drei Dokumente der NASA vom [NASA
Technical Reports Server](https://ntrs.nasa.gov). NTRS kennzeichnet alle drei als frei verwendbar,
ohne Material von Dritten. Sie sind nicht Teil des Repositorys. Die Tests laden sie herunter und
prüfen ihre SHA-256.

| Dokument                                                                                       | Seiten | Grösse  | Was es testet                                                                                                                                        |
| ---------------------------------------------------------------------------------------------- | ------ | ------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| [Pressemappe zur Mondlandung von Apollo 11](https://ntrs.nasa.gov/citations/19690022248), 1969 | 254    | 28,0 MB | Mit Schreibmaschine geschriebene Seiten, schwarzweiss (CCITT G4) mit 300 DPI gescannt, ein paar Fotos und Diagramme in Graustufen, 19 schiefe Seiten |
| [Spinoff 1999](https://ntrs.nasa.gov/citations/20000018973)                                    | 93     | 4,1 MB  | Gesetzt, mit verschachtelten Lesezeichen, Links zwischen Seiten und Farbfotos in mehreren Kodierungen                                                |
| [Spinoff 1993](https://ntrs.nasa.gov/citations/19940020536)                                    | 146    | 24,8 MB | In Farbe (JPEG) mit 150 DPI gescannt, zwei leere Seiten, 45 schiefe Seiten                                                                           |

Jeder Befehl der [Kommandozeile](../command-line.md) läuft an mindestens einem davon, und die Tests
prüfen die Ergebnisse mit qpdf:

- welche Seite der Eingabe wo gelandet ist
- die Lesezeichen
- die Links
- wie die Bilder gespeichert sind
- dass qpdf die Datei ohne Warnung liest
