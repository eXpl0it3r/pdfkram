# Compress

Most of a scanned PDF's size is its images, and they're often stored larger than they need to be.
**Compress** in the command bar sets how the images of the selected pages, or of all pages, get
shrunk when you save.

![The compress dialog for a page of Spinoff 1993, its settings on the left and the page as it is and as it would be on the right](../assets/screenshots/compress-dialog-light.png#only-light)
![The compress dialog for a page of Spinoff 1993, its settings on the left and the page as it is and as it would be on the right](../assets/screenshots/compress-dialog-dark.png#only-dark)

## The Dialog

At the top the dialog shows what it found and what it would do with it, like "146 images, 23.8 MB,
drawn at up to 151 DPI", and how many images get scaled down or encoded again. Below that you see
one page as it is now and as it would be, with the size of its images both ways, so you can check
that the text stays readable before anything gets written.

| Setting                                               | Does                                                                                                                                                                                                     |
| ----------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Resolution (DPI)                                      | Images drawn at more than this get scaled down to it. 150 suits screens and most printing, 300 keeps fine print sharp                                                                                    |
| JPEG quality                                          | The quality images get stored at as JPEG, 75 by default                                                                                                                                                  |
| Always re-encode JPEGs at this quality                | Without it, a JPEG that needs no scaling stays exactly as it is                                                                                                                                          |
| Turn color images gray                                | Stores color images as grayscale                                                                                                                                                                         |
| Black and white, for scans of text                    | Turns scans into black and white and stores them as JBIG2. Usually the smallest by far, but photos suffer                                                                                                |
| Sharp text over a smaller background, for color scans | Stores the text as black and white JBIG2 at 300 DPI in its original color, over the rest of the page as JPEG at the set resolution. This is called mixed raster content. Pictures stay in the background |

**Apply** sets this for the pages, and each of them gets a mark that shows its settings. **Save
as…** compresses the pages and saves them right away.

## What Saving Does

- Pages can have different settings. An image used on several pages gets the gentlest of theirs, and
  stays as it is when one of the pages isn't compressed.
- The original images stay untouched until you save, so changing the settings again never compresses
  an image twice.
- **Remove compression** in a page's context menu takes the settings off again.
- **Save > Compress and save as…** compresses all pages alike and saves at once, whatever the pages
  are set to.

## What to Expect

How much a file shrinks depends on how its images are stored. Three NASA documents, compressed with
the command line:

| Document                                                                          | Settings                             | Before  | After          |
| --------------------------------------------------------------------------------- | ------------------------------------ | ------- | -------------- |
| Spinoff 1993, 146 pages scanned in color at 150 DPI                               | Black and white                      | 24.8 MB | 4.9 MB (20 %)  |
|                                                                                   | 100 DPI                              | 24.8 MB | 15.1 MB (61 %) |
|                                                                                   | Sharp text over a smaller background | 24.8 MB | 22.6 MB (91 %) |
| Spinoff 1999, 93 pages typeset with photos                                        | 100 DPI, quality 60                  | 4.1 MB  | 3.0 MB (74 %)  |
|                                                                                   | The defaults, 150 DPI and quality 75 | 4.1 MB  | 3.8 MB (93 %)  |
| Apollo 11 press kit, 254 pages scanned black and white, 16 of them photos in gray | The defaults                         | 28.0 MB | 17.3 MB (62 %) |
|                                                                                   | 100 DPI                              | 28.0 MB | 15.2 MB (54 %) |

The press kit's text pages are black and white already (CCITT, as many office scanners store them)
and stay as they are, so all of its savings come from the 16 photo pages.

A JPEG never gets encoded again at a higher quality than it had, since that only makes it larger.
Turning a color scan gray saves little when its colors were stored at a lower resolution than its
brightness, which is what most scanners do. On Spinoff 1993 it saved about a tenth at best.

The same settings are on the command line as [`pdfkram compress`](../command-line.md#compress).
