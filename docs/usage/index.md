# Usage

Run `pdfkram.exe` without arguments, or with files to open, and it shows its window. For the
same operations in a terminal or a script, see the [command line](../command-line.md). The pages of
every file you open show as thumbnails in one grid, in the order they'll be saved in.

![The window with Spinoff 1999 and the Apollo 11 press kit open, 347 pages from 2 files, the command bar above the pages](../assets/screenshots/window-light.png#only-light)
![The window with Spinoff 1999 and the Apollo 11 press kit open, 347 pages from 2 files, the command bar above the pages](../assets/screenshots/window-dark.png#only-dark)

## Opening Files

- **Open** starts over with the files you pick, **Add** puts their pages after the ones already
  there. Add also has **Blank page**, which puts an empty page at the end.
- Drop PDFs and images on the window. Dropped on the pages, they go in where the gap opens. The
  bands at the top and the bottom that show while dragging put them first or last.
- Images (JPEG, PNG, TIFF, BMP, GIF and WebP) become pages of their own, as large as the image
  at its resolution. JPEGs go in as they are, without encoding them again.

## The Command Bar

| Button | Does |
|---|---|
| Open, Add | Load files, see above |
| Save | [Save, split and export the pages](save.md) as PDFs |
| Export | Pages as images, or the images embedded in the PDFs |
| Undo, Redo | Take back and redo any change to the pages (++ctrl+z++, ++ctrl+y++) |
| Rotate left, Rotate right | Turn the selected pages |
| Delete | Remove the selected pages |
| Compress | Set how the images of the selected pages, or all, get [compressed](compress.md) |
| Scans | [Straighten and crop, find blank pages, interleave](scans.md) |

The overflow menu (**…**) has:

- Duplicate (++ctrl+d++)
- Larger and Smaller thumbnails
- Remove all pages
- About, where you can pick the language and read the third-party notices

## Selection

Tick the check boxes of the pages to select them. The row above the pages shows how many are
selected and has Select all (++ctrl+a++) and Select none (++ctrl+shift+a++).

These commands work on the selected pages and stay grayed out until you select some:

- Rotate
- Delete
- Duplicate
- Copy as image

These work on the selected pages, or on all pages when nothing is selected:

- Save
- Export
- Compress
- the Scans commands

## Closing

If you close the window with unsaved changes, PDFKram asks whether to save them first.
