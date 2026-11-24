# Save, Split and Export

Nothing touches your files until you save. PDFKram keeps a list of which page of which file goes
where, and writes a new PDF from it.

## The Save Menu

![The Save menu open over the pages](../assets/screenshots/save-menu-light.png#only-light)
![The Save menu open over the pages](../assets/screenshots/save-menu-dark.png#only-dark)

| Item                        | Does                                                                                                                       |
| --------------------------- | -------------------------------------------------------------------------------------------------------------------------- |
| Save as PDF… (++ctrl+s++)   | Writes all pages, each compressed as it's set to                                                                           |
| Save selected pages as PDF… | Writes only the selected pages                                                                                             |
| Compress and save as…       | Compresses all pages alike and saves right away, whatever the pages are set to                                             |
| Split into separate files…  | Writes the pages into several files, see below                                                                             |
| Fast web view               | Writes the file so a browser shows the first page before the rest has loaded                                               |
| Leave out metadata          | Leaves out the title, the author and the other document information, the XMP metadata and what other apps keep in the file |

Once ticked, Fast web view and Leave out metadata apply to every file you save until you untick
them.

You can save all pages over one of the open files, PDFKram then continues with the saved file.
Changes you make while it saves are kept, and the old pages come from a copy of the file until you
open other files. Selected pages and split parts can't be saved over an open file, since the pages
left out still come from it.

## Split Into Separate Files

![The split dialog for Spinoff 1999, set to split at the bookmarks into 9 files](../assets/screenshots/split-dialog-light.png#only-light)
![The split dialog for Spinoff 1999, set to split at the bookmarks into 9 files](../assets/screenshots/split-dialog-dark.png#only-dark)

The dialog splits the pages in one of three ways, then asks for the folder to write the parts to:

- **Every few pages**, like every 10 pages
- **By page ranges**, one file per range, like `1-3,4-9,10-`
- **At the bookmarks**, one file per top-level bookmark, named after it. This option only shows for
  files with bookmarks and tells you how many files it makes.

## What Comes Along

When pages from several files go into one:

- Annotations and form fields are kept. Fields with the same name in different files get renamed, so
  they don't fill in each other.
- Links to pages that didn't come along are removed.
- Bookmarks come along as far as their pages do. When a bookmark's page was left out, the bookmarks
  below it move up into its place. Each file's bookmarks follow those of the file before.
- Named destinations are dropped. Links and bookmarks that use them lead straight to the page
  instead.
- Page labels, like roman numbers for a preface, stay with their pages. Pages from files without
  page labels are numbered by their position.
- Attached files come along, from every file. One with the name of an earlier one gets a number,
  like `invoice.xml (2)`.
- Layers stay visible or hidden as they were set.
- The document information, the XMP metadata and the output intent come from the first PDF.
- Tags for screen readers don't come along.

## Export

The **Export** menu, or a page's context menu, writes pages as images:

- **Pages as images…** renders the selected pages, or all, as PNG or JPEG at a resolution you pick,
  150 DPI by default, into a folder. Pages from image files don't get more pixels than the image
  has.
- **Embedded images…** writes the images inside the PDFs as they're stored, JPEGs byte for byte,
  without rendering anything. They're named after the file and the page, like `scan_p1_1.jpg`. When
  open files have the same name, the images of the second one get a 2 after the name, like
  `scan_2_p1_1.jpg`, and so on.

Splitting and both exports ask before they replace files already in the folder, and never write over
one of the open files.

The same operations are on the [command line](../command-line.md): `pages`, `split`, `to-images` and
`extract-images`.
