# Command Line

`pdfkram.exe` runs on the command line when its first argument is a command. Without arguments, or
with only files, it opens its window instead and reports there which files it can't open.

```
pdfkram <command> <arguments> [options]
```

Three commands tell you about the program itself:

- `pdfkram help` lists every command
- `pdfkram version` shows the versions of PDFKram, PDFium and qpdf
- `pdfkram licenses` prints the licenses of the third-party software in it

## Page Ranges

You give pages as ranges, counted from 1, wherever a command takes them:

| Range   | Pages                               |
| ------- | ----------------------------------- |
| `3`     | page 3                              |
| `1-3,7` | pages 1, 2, 3 and 7                 |
| `10-`   | page 10 to the last                 |
| `z`     | the last page                       |
| `5-1`   | pages 5 to 1, backwards             |
| `3,1-2` | page 3, then 1 and 2, in that order |

## Options for Every Written PDF

Every command that writes a PDF also takes these options:

`--web`
:   Fast web view: a browser shows the first page before the rest of the file has loaded.

`--no-metadata`
:   Leaves out the document information (title, author, …), the XMP metadata and what other apps
    keep in the file.

## Exit Codes

| Code | Means                                                                                       |
| ---- | ------------------------------------------------------------------------------------------- |
| 0    | Done                                                                                        |
| 1    | An error, like a file that doesn't exist or can't be read. The message starts with `Error:` |
| 2    | Wrong arguments. The message shows how the command is used                                  |

## Commands

### info

```
pdfkram info <file.pdf>
```

Shows the following about the file:

- the PDF version
- the page count
- whether the file is encrypted
- how many pages PDFium can render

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

Writes all pages of the inputs, one after the other. Inputs can be PDFs and images, JPEGs go in as
they are. Bookmarks, links and form fields come along, see [What Comes
Along](usage/save.md#what-comes-along).

```
pdfkram merge out.pdf a.pdf b.pdf photo.jpg
```

### from-images

```
pdfkram from-images <output.pdf> <image>...
```

Turns images into pages, each as large as the image at its resolution. JPEGs go in as they are,
without encoding them again. It's `merge` by another name.

```
pdfkram from-images receipts.pdf scan-*.jpg
```

### pages

```
pdfkram pages <input.pdf> <ranges> <output.pdf>
```

Writes the given pages, in the given order. The same page can come more than once.

```
pdfkram pages in.pdf 3,1-2,10- out.pdf
```

### delete

```
pdfkram delete <input.pdf> <ranges> <output.pdf>
```

Writes all pages except the given ones.

```
pdfkram delete in.pdf 2-4,z out.pdf
```

### rotate

```
pdfkram rotate <input.pdf> <degrees> <output.pdf> [ranges]
```

Turns pages clockwise by 90, 180 or 270 degrees. Without ranges it turns all pages.

```
pdfkram rotate in.pdf 90 out.pdf 1,3
```

### split

```
pdfkram split <input.pdf> <folder> --every <n>
pdfkram split <input.pdf> <folder> --ranges <ranges>
pdfkram split <input.pdf> <folder> --at-bookmarks
```

Writes groups of pages into separate files in the folder:

- `--every 10` every 10 pages into a file, named `<input>_part1.pdf` and so on. With 10 parts or
  more the numbers get leading zeros, `<input>_part01.pdf`, so the files sort in order.
- `--ranges 1-3,4-` one file per range
- `--at-bookmarks` one file from each top-level bookmark to the next, named after the bookmark, like
  `1 Cover.pdf`

```
pdfkram split book.pdf chapters --at-bookmarks
```

### interleave

```
pdfkram interleave <scan.pdf> <output.pdf> [--backs-in-order]
pdfkram interleave <fronts.pdf> <backs.pdf> <output.pdf> [--backs-in-order]
```

Puts the pages of a double-sided scan in order when all the fronts were scanned first and then all
the backs. With one file, its first half are the fronts and the second half the backs. With two, the
first holds the fronts and the second the backs, which need as many pages as the fronts, or one
less. The backs are taken last page first, as they come from a turned-over stack, unless
`--backs-in-order` is given.

```
pdfkram interleave fronts.pdf backs.pdf letter.pdf
```

### straighten

```
pdfkram straighten <input> <output.pdf> [--pages <ranges>]
```

Levels skewed scans and trims dark scanner edges, without encoding anything again. It reports how
many pages it straightened and trimmed.

```
> pdfkram straighten apollo-11-press-kit.pdf straight.pdf
Straightened 19 and trimmed the edges of 0 of 254 pages, wrote straight.pdf
```

### remove-blank

```
pdfkram remove-blank <input> <output.pdf> [--pages <ranges>]
```

Leaves out the pages that show next to nothing, like the empty backs of a double-sided scan.
`--pages` limits which pages it looks at. When every page is blank, nothing is written.

```
> pdfkram remove-blank spinoff-1993.pdf no-blank.pdf
Removed 2 blank pages (5, 7), wrote no-blank.pdf
```

### to-images

```
pdfkram to-images <input.pdf> <folder> [--dpi 150] [--format png|jpg] [--quality 90] [--pages <ranges>]
```

Renders pages into image files named after the input and the page number, like `report_001.png`,
with as many digits as the page count needs.

`--dpi`
:   The resolution, 150 by default

`--format`
:   `png` (the default) or `jpg`

`--quality`
:   The JPEG quality from 1 to 100, 90 by default

```
pdfkram to-images in.pdf pages --dpi 300 --format jpg --pages 1-5
```

### extract-images

```
pdfkram extract-images <input.pdf> <folder> [--pages <ranges>]
```

Writes the images embedded in the pages as they're stored, JPEGs byte for byte.

```
pdfkram extract-images in.pdf images
```

### images

```
pdfkram images <input.pdf>
```

Lists the images on the pages with their size, resolution, color, bits and encoding, and what
`compress` would do with them at its defaults.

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

Scales images down to the resolution and stores them as JPEG. It first reports what it would do and
doesn't write the file when nothing would change.

`--dpi`
:   Images drawn at a higher resolution get scaled down to it, 150 by default

`--quality`
:   The JPEG quality from 1 to 100, 75 by default

`--gray`
:   Turns color images gray

`--bw`
:   Turns gray and color scans black and white and stores them as JBIG2, for scans of text

`--mrc`
:   Splits color scans into sharp text (JBIG2) over a background at the resolution (JPEG)

`--keep-jpegs`
:   Leaves JPEGs that don't need scaling as they are

```
> pdfkram compress spinoff-1993.pdf smaller.pdf --bw
146 images, 23.8 MB, drawn at up to 151 DPI
- 146 get stored black and white as JBIG2
Shrank 146 of 146 images
24.8 MB -> 4.9 MB (20 %)
```

See [Compress](usage/compress.md) for how the settings work out on real documents.
