---
title: Organize, Convert and Compress PDFs
hide:
  - navigation
  - toc
---

# PDFKram

PDFKram is a small Windows app for working with PDFs offline. It needs no installer and doesn't
send your files anywhere. With it you can:

- reorder, merge and split pages
- turn pages into images and images into pages
- straighten scans
- shrink the images inside a PDF

You can use it through its window or from the command line, it's the same `pdfkram.exe` either way.

[Download PDFKram](download.md){ .md-button .md-button--primary }
[Usage](usage/index.md){ .md-button }
[Command line](command-line.md){ .md-button }

![PDFKram with the 93 pages of NASA's Spinoff 1999 as thumbnails, three of them selected](assets/screenshots/home-light.png#only-light)
![PDFKram with the 93 pages of NASA's Spinoff 1999 as thumbnails, three of them selected](assets/screenshots/home-dark.png#only-dark)

## Sort and Merge Pages

Drop PDFs and images on the window and every page shows up as a thumbnail, all files in one grid.
From there you drag the pages into the order you want, across files as well, and save everything
as one PDF. On the way you can rotate, delete or duplicate pages and put a blank one in between.
Undo and Redo take back any change, and a double-click opens a page up close.

[Organize pages](usage/organize.md)

## Smaller Files

Scanned documents are mostly images, and these are usually a lot larger than they need to be.
Compress scales them down to the resolution you pick, stores them as JPEG or turns text scans black
and white, which tends to bring them down to a fraction of their size. For color scans the text can
stay sharp, while only the background gets smaller. Before anything is written, PDFKram shows you
the page as it is and as it would look afterwards.

[Compress](usage/compress.md)

## Scans

Straighten and crop levels skewed pages and trims the dark edges a scanner leaves, without encoding
the page again. Find blank pages picks out the empty backs of a double-sided scan. If you scanned
all the fronts first and then all the backs, Interleave puts the pages back in order.

[Scans](usage/scans.md)

## Scripts

Every operation works from a terminal or a script as well:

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
