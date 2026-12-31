# Building From Source

To build PDFKram you need:

- Windows
- CMake 4.4 or newer
- MSVC (Visual Studio 2022 17.6 or newer)

Run these from a Developer Command Prompt:

```
cmake --preset msvc
cmake --build --preset msvc-debug
ctest --preset msvc-debug
cmake --build --preset msvc-release && cd out/build/msvc && cpack -C Release
```

The last line packs `pdfkram.exe` with the third-party notices into a zip.

Every dependency is fetched with FetchContent at configure time:

- PDFium as the static builds from
  [eXpl0it3r/pdfium-static](https://github.com/eXpl0it3r/pdfium-static), `/MT` for the release
  configurations and `/MTd` for Debug. `PDFKRAM_PDFIUM_ARCHIVE` and `PDFKRAM_PDFIUM_DEBUG_ARCHIVE`
  take local packages, a zip or an extracted folder, instead.
- qpdf, zlib and libjpeg-turbo from their sources. libjpeg-turbo is built by `cmake/Jpeg.cmake`,
  which renames the few symbols that PDFium's copy also defines.
- Leptonica and jbig2enc from their sources.
- libwinui from a pinned commit of its repository (`LIBWINUI_REPOSITORY`, `LIBWINUI_COMMIT`), or
  from the folder in `LIBWINUI_DIR` as it is.
- Catch2 for the tests.

The whole process uses the static CRT, because PDFium is built with it. As such the exe needs
nothing but Windows.

## Tests

The test presets run two sets of tests:

- `pdfkram_tests`, labeled `pdfkram`, tests the parts on small PDFs it makes itself and needs
  nothing else. `ctest --preset msvc-debug -L ^pdfkram$` runs only these.
- `pdfkram_corpus_tests`, labeled `corpus`, runs `pdfkram.exe` on the three [test
  documents](test-documents.md). The first run downloads them, about 57 MB, into
  `PDFKRAM_CORPUS_DIR` (`out/build/msvc/corpus` by default) and checks their SHA-256. The scans take
  a few minutes in Debug and seconds in Release.

Keep in mind, a bare `ctest` also runs the tests qpdf registers, which need Perl. Use the presets
instead.

## Screenshots

The screenshots on this site come from `tools/screenshots/Shots.ps1`. It starts a Release build of
PDFKram with the test documents, drives it into each state through UI Automation and captures its
window twice into `docs/assets/screenshots/`:

- `<name>-light.png` over white, for this site's light theme
- `<name>-dark.png` over black, for its dark theme

With `-Language de`, PDFKram shows its German interface and the shots for the German pages are named
`<name>-de-light.png` and `<name>-de-dark.png`. PDFKram itself follows the system's theme.

Windows open on the screen for about two minutes, so leave the mouse and keyboard alone while the
script runs. Your own settings are moved aside in the meantime, so the dialogs show the defaults,
and put back afterwards.
