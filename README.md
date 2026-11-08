# PDFKram

Organize, convert and compress PDFs offline: reorder, merge, split and extract pages, turn pages into
images and images into pages, extract embedded images, and shrink the images inside a PDF.

One exe does both: without arguments (or with only files to open) it shows its window, with a
command it runs on the command line.

## The window

Drop PDFs and images on the window, or open them with Open and Add. Dropped on the pages, they go in
where the gap opens; the bands that show at the top and the bottom while dragging put them first or
last. Every page shows as a thumbnail:

- drag pages to reorder them, tick their check boxes to work on several at once, or use Select all
  (Ctrl+A) and Select none (Ctrl+Shift+A) in the row above the pages
- make the thumbnails larger or smaller with the slider in the status bar, Ctrl+wheel, or Ctrl and
  the keypad's + and -
- rotate and delete pages from the command bar or the context menu; duplicate them from the context
  menu, the overflow menu or with Ctrl+D
- copy a page to the clipboard as a picture with Copy as image in its context menu or Ctrl+C, and
  put a blank page before or after one, as large as it, with Insert a blank page, or at the end
  with Add > Blank page
- double-click a page, or press Enter, to see it large: the arrow keys and the wheel page through,
  Ctrl+wheel zooms in and out, Esc goes back
- Undo (Ctrl+Z) and Redo (Ctrl+Y) take back and redo any change to the pages, and closing the
  window with unsaved changes asks to save them first

Compress sets how the images of the selected pages (or all) get shrunk when saving: scaled down
to a resolution and stored as JPEG, JPEGs re-encoded at a lower quality, or text scans turned
black and white (JBIG2), which usually makes them the smallest. Color scans can instead keep their
text sharp as JBIG2 at 300 DPI, colored as it was, over the rest of the page at the resolution as
JPEG (mixed raster content); pictures stay in the background. The dialog first tells what it
would do with the images, and shows a page as it is and as it would be, with its size both ways.
Pages can have different settings; an image used on several pages gets the gentlest of theirs,
and stays as it is when one of them isn't compressed. Compressed pages have a mark that tells the
settings, and Remove compression in a page's context menu takes them off again. The original
images stay untouched until saving, so changing the settings never compresses an image twice.

The Save menu:

- Save as PDF (Ctrl+S) writes all pages, Save selected pages as PDF the selected ones, each page
  compressed as set
- Compress and save as compresses all pages alike and saves right away, whatever the pages are set
  to
- Split into separate files writes every few pages, page ranges like `1-3,4-9,10-`, or the pages
  of each top-level bookmark into separate files, the latter named after the bookmarks
- Fast web view writes the files so a browser shows the first page before the rest has loaded, and
  Leave out metadata leaves out the title, author and the other document information, the XMP
  metadata and what other apps keep in the file; both stay ticked until unticked

The Export menu renders pages as PNG or JPEG images, or writes the images embedded in the PDFs as
they are stored. The Scans menu:

- Straighten and crop turns skewed scans level and trims dark scanner edges, by turning the page's
  content and trimming its visible area, so nothing gets encoded again. The message names the
  pages it changed and can select them, each changed page has a mark that tells what was done,
  and Remove straightening and cropping in a page's context menu puts it back as scanned
- Find blank pages selects the pages that show next to nothing, like the empty backs of a
  double-sided scan, so Delete removes them; dust, scanner edges and what shows through from the
  back don't count
- Interleave fronts and backs puts a double-sided scan made one side at a time in order: the
  fronts first, then the backs, last page first or not

On the taskbar, a right-click on the button offers Open, Compress a PDF and Turn images into a PDF,
each in a new window (`pdfkram --open`, `--compress`, `--images-to-pdf`). The preview has buttons to
add pages, save and compress, and the button shows the progress of saving.

The window speaks English and German, following Windows; About picks another. The translations
are a table in `src/core/Language.cpp`, keyed by the English text. The command line stays English.

## The command line

```
pdfkram help                                             all commands
pdfkram info file.pdf                                    PDF version, page count, encryption
pdfkram merge out.pdf a.pdf b.pdf photo.jpg              all pages, one after the other
pdfkram pages in.pdf 3,1-2,10- out.pdf                   the given pages, in that order
pdfkram delete in.pdf 2-4 out.pdf                        all pages but the given ones
pdfkram rotate in.pdf 90 out.pdf 1,3                     turn pages clockwise
pdfkram split in.pdf parts --every 10                    or --ranges 1-3,4-, or --at-bookmarks
pdfkram interleave scan.pdf out.pdf                      fronts first, then backs last page first
pdfkram interleave fronts.pdf backs.pdf out.pdf          add --backs-in-order when they are
pdfkram straighten scan.pdf out.pdf                      level skewed pages, trim dark edges
pdfkram remove-blank scan.pdf out.pdf                    leave out the pages that show next to nothing
pdfkram from-images out.pdf *.jpg                        JPEGs go in as they are
pdfkram to-images in.pdf pages --dpi 150 --format png    render pages
pdfkram extract-images in.pdf images                     embedded images, JPEGs as they are
pdfkram images in.pdf                                    the images, their DPI and encoding
pdfkram compress in.pdf out.pdf --dpi 150 --quality 75   add --gray, --bw, --mrc or --keep-jpegs
pdfkram licenses                                         third-party licenses
```

Page ranges count from 1: `1-3,7,10-`, `z` is the last page and `5-1` goes backwards. Every command
that writes a PDF also takes `--web` for fast web view and `--no-metadata`.

## Building

Needs Windows, CMake 4.4 and MSVC (Visual Studio 2022 17.6 or newer). Run from a Developer Command
Prompt:

```
cmake --preset msvc
cmake --build --preset msvc-debug
ctest --preset msvc-debug
cmake --build --preset msvc-release && cd out/build/msvc && cpack -C Release
```

The last line packs `pdfkram.exe` with the third-party notices into a zip. The exe needs nothing
but Windows.

The test presets run two sets of tests:

- `pdfkram_tests`, labeled `pdfkram`, tests the parts on small PDFs it makes itself and needs
  nothing else (`ctest --preset msvc-debug -L ^pdfkram$` runs only these)
- `pdfkram_corpus_tests`, labeled `corpus`, runs `pdfkram.exe` on three NASA documents from the
  [NASA Technical Reports Server](https://ntrs.nasa.gov): the Apollo 11 press kit (black and
  white scans), Spinoff 1999 (typeset, with bookmarks and links) and Spinoff 1993 (color scans).
  The first run downloads them, about 57 MB, into `PDFKRAM_CORPUS_DIR` (`out/build/msvc/corpus`
  by default) and checks their SHA-256. The scans take a few minutes in Debug, seconds in Release.

A bare `ctest` would also run qpdf's own tests, which need Perl, so use the presets.

Every dependency is fetched with FetchContent at configure time:

- [PDFium](https://pdfium.googlesource.com/pdfium/) renders pages and reads images, as the static
  builds from [eXpl0it3r/pdfium-static](https://github.com/eXpl0it3r/pdfium-static): `/MT` for the
  release configurations and `/MTd` for Debug. `PDFKRAM_PDFIUM_ARCHIVE` and
  `PDFKRAM_PDFIUM_DEBUG_ARCHIVE` take local packages (a zip or an extracted folder) instead.
- [qpdf](https://github.com/qpdf/qpdf) writes the PDFs, with [zlib](https://zlib.net/) and
  [libjpeg-turbo](https://libjpeg-turbo.org/). libjpeg-turbo is built from its sources by
  `cmake/Jpeg.cmake`, with the few symbols renamed that PDFium's copy also defines.
- [Leptonica](http://www.leptonica.org/) and [jbig2enc](https://github.com/agl/jbig2enc) encode
  black and white images as JBIG2.
- [libwinui](https://github.com/libwinui/libwinui) draws the window, from a pinned commit of the repository in
  `LIBWINUI_REPOSITORY` (`LIBWINUI_COMMIT`), or from the folder in `LIBWINUI_DIR` as it is.
- [Catch2](https://github.com/catchorg/Catch2) for the tests.

The whole process uses the static CRT (`/MT`, `/MTd` for Debug), since PDFium is built with it.

The icon is drawn in `res/icon/pdfkram.svg`, with `pdfkram-small.svg` for 20 and 24 px and
`pdfkram-16.svg` drawn on the pixel grid for 16 px.

## What comes along when pages are combined

Annotations and form fields are kept, clashing field names get renamed. Links to pages that didn't
come along are removed. Bookmarks come along as far as their pages do: one whose page was left out
takes its place for the ones below it. Each file's bookmarks follow the ones of the file before.
Named destinations are dropped. The document information and XMP metadata come from the first PDF.

## License

PDFKram is licensed under the [MIT license](LICENSE). The third-party software in it comes with its
own licenses, which `pdfkram licenses` prints and the package includes.
