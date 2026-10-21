---
title: Organize, Convert and Compress PDFs
hide:
  - navigation
  - toc
---

# PDFKram

Organize, convert and compress PDFs offline. Reorder, merge and split pages, turn pages into images
and images into pages, straighten scans and shrink the images inside a PDF, all in one small
Windows app that needs no installer and sends nothing anywhere.

[Download PDFKram](download.md){ .md-button .md-button--primary }
[See what it does](window/index.md){ .md-button }

![PDFKram with the 93 pages of NASA's Spinoff 1999 as thumbnails, three of them selected](assets/screenshots/home.png)

## Your Pages, Side by Side

Drop PDFs and images on the window and every page shows as a thumbnail. Drag pages into a new
order, rotate, delete, duplicate them or put a blank page in between, then save the lot as one PDF.
Undo and Redo take back any change, and a double-click shows a page large.

[Organize pages](window/organize.md)

## Smaller Files

Scanned documents are mostly images, and most of them are larger than they need to be. Compress
scales them down to a resolution, stores them as JPEG, or turns text scans black and white, which
usually makes them a fraction of the size. Color scans can keep their text sharp over a smaller
background. Before anything gets written, PDFKram shows a page as it is and as it would be.

[Compress](window/compress.md)

## Made for Scans

Straighten and crop levels skewed pages and trims dark scanner edges without encoding the page
again. Find blank pages picks out the empty backs of a double-sided scan, and Interleave puts a
scan made one side at a time back in order.

[Scans](window/scans.md)

## On the Command Line Too

The same exe runs every operation from a terminal or a script:

```
pdfkram merge out.pdf a.pdf b.pdf photo.jpg
pdfkram compress scan.pdf smaller.pdf --dpi 150 --bw
pdfkram split book.pdf chapters --at-bookmarks
```

[Command line](command-line.md)

## Nothing to Install

PDFKram is a single `pdfkram.exe`. Copy it anywhere and run it, there's no installer, no runtime
and no account. Your files stay on your computer. It comes in English and German and runs on
Windows 10 (version 1703 or newer) and Windows 11.
