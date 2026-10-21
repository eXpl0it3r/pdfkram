# Scans

The **Scans** menu has three tools for what comes out of a scanner.

![The Scans menu open over the Apollo 11 press kit](../assets/screenshots/scans-menu-light.png#only-light)
![The Scans menu open over the Apollo 11 press kit](../assets/screenshots/scans-menu-dark.png#only-dark)

## Straighten and Crop

Straighten and crop levels skewed pages and trims the dark edges a scanner leaves. It turns the
page's content and crops the area that shows, so nothing gets encoded again and the scan keeps its
quality.

- It works on the selected pages, or on all of them.
- The message afterwards names the pages it changed and can select them.
- Each changed page gets a mark that tells what was done.
- **Remove straightening and cropping** in a page's context menu puts a page back the way it was
  scanned.

On the Apollo 11 press kit, a typewritten document from 1969, it levels 19 of 254 pages. On
Spinoff 1993, which was scanned in color, it levels 45 of 146.

![The press kit after Straighten and crop: a message lists the 19 adjusted pages, and pages 1 and 3 carry the mark](../assets/screenshots/straightened-light.png#only-light)
![The press kit after Straighten and crop: a message lists the 19 adjusted pages, and pages 1 and 3 carry the mark](../assets/screenshots/straightened-dark.png#only-dark)

## Find Blank Pages

Find blank pages selects the pages that show next to nothing, such as the empty backs of a
double-sided scan, and **Delete** then removes them. Dust, scanner edges and what shows through
from the back don't count. It checks the selected pages, or all of them.

## Interleave Fronts and Backs

Interleave puts a double-sided scan back in order when it was scanned one side at a time:

- Scan all fronts.
- Turn the stack over and scan all backs.
- Load both, fronts first.

Interleave takes the selected pages, or all of them, treats the first half as the fronts and the
rest as the backs, and orders them 1, 2, 3, 4, … Before it changes anything, the dialog shows how
many pages it takes as fronts and how many as backs.

When you turn the stack over, the backs come in last page first, and that's what Interleave
expects. Untick **The backs were scanned last page first** when they're already in order.

On the [command line](../command-line.md) the three tools are `straighten`, `remove-blank` and
`interleave`.
