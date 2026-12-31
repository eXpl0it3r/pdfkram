# Aus dem Quellcode bauen

Zum Bauen braucht PDFKram:

- Windows
- CMake 4.4 oder neuer
- MSVC (Visual Studio 2022 17.6 oder neuer)

Diese Befehle in einer Developer Command Prompt ausführen:

```
cmake --preset msvc
cmake --build --preset msvc-debug
ctest --preset msvc-debug
cmake --build --preset msvc-release && cd out/build/msvc && cpack -C Release
```

Die letzte Zeile packt `pdfkram.exe` mit den Hinweisen zu verwendeter Software in ein Zip.

Alle Abhängigkeiten werden beim Konfigurieren mit FetchContent geholt:

- PDFium als die statischen Builds von
  [eXpl0it3r/pdfium-static](https://github.com/eXpl0it3r/pdfium-static), `/MT` für die
  Release-Konfigurationen und `/MTd` für Debug. `PDFKRAM_PDFIUM_ARCHIVE` und
  `PDFKRAM_PDFIUM_DEBUG_ARCHIVE` nehmen stattdessen lokale Pakete, ein Zip oder einen entpackten
  Ordner.
- qpdf, zlib und libjpeg-turbo aus ihrem Quellcode. libjpeg-turbo baut `cmake/Jpeg.cmake` und
  benennt dabei die wenigen Symbole um, die auch die Kopie in PDFium definiert.
- Leptonica und jbig2enc aus ihrem Quellcode.
- libwinui von einem festen Commit seines Repositorys (`LIBWINUI_REPOSITORY`, `LIBWINUI_COMMIT`),
  oder unverändert aus dem Ordner in `LIBWINUI_DIR`.
- Catch2 für die Tests.

Der ganze Prozess verwendet die statische CRT, weil PDFium damit gebaut ist. Deshalb braucht die Exe
nichts ausser Windows.

## Tests

Die Test-Presets führen zwei Gruppen von Tests aus:

- `pdfkram_tests`, mit dem Label `pdfkram`, testet die einzelnen Teile an kleinen PDFs, die es
  selbst erstellt, und braucht sonst nichts. `ctest --preset msvc-debug -L ^pdfkram$` führt nur
  diese aus.
- `pdfkram_corpus_tests`, mit dem Label `corpus`, führt `pdfkram.exe` an den drei
  [Testdokumenten](test-documents.md) aus. Der erste Lauf lädt sie herunter, etwa 57 MB, nach
  `PDFKRAM_CORPUS_DIR` (standardmässig `out/build/msvc/corpus`) und prüft ihre SHA-256. Die Scans
  brauchen in Debug ein paar Minuten und in Release Sekunden.

Ein blosses `ctest` führt auch die Tests aus, die qpdf registriert, und die brauchen Perl. Deshalb
die Presets verwenden.

## Screenshots

Die Screenshots auf dieser Website stammen von `tools/screenshots/Shots.ps1`. Das Skript startet
einen Release-Build von PDFKram mit den Testdokumenten, bringt das Programm über UI Automation in
jeden Zustand und nimmt das Fenster zweimal auf, nach `docs/assets/screenshots/`:

- `<name>-light.png` über Weiss, für das helle Design der Website
- `<name>-dark.png` über Schwarz, für das dunkle

Mit `-Language de` zeigt PDFKram seine deutsche Oberfläche, und die Bilder für diese Seiten heissen
`<name>-de-light.png` und `<name>-de-dark.png`. PDFKram selbst folgt dem Design des Systems.

Während etwa zwei Minuten öffnen sich Fenster auf dem Bildschirm, deshalb Maus und Tastatur in der
Zeit nicht anfassen. Die eigenen Einstellungen werden solange beiseitegelegt, damit die Dialoge die
Standardwerte zeigen, und kommen danach zurück.
