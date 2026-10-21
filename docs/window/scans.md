# Scans

The **Scans** menu has three tools for what comes out of a scanner.

![The Scans menu open over the Apollo 11 press kit](../assets/screenshots/scans-menu.png)

## Straighten and Crop

Levels skewed pages and trims dark scanner edges. It turns the page's content and trims the area
that shows, so nothing gets encoded again and the scan keeps its quality.

- It works on the selected pages, or all.
- The message afterwards names the pages it changed and can select them.
- Each changed page gets a mark that tells what was done.
- **Remove straightening and cropping** in a page's context menu puts a page back as scanned.

On the Apollo 11 press kit, a typewritten document from 1969, it levels 19 of 254 pages. On
Spinoff 1993, scanned in color, 45 of 146.

![The press kit after Straighten and crop: a message lists the 19 adjusted pages, and pages 1 and 3 carry the mark](../assets/screenshots/straightened.png)

## Find Blank Pages

Selects the pages that show next to nothing, like the empty backs of a double-sided scan, so
**Delete** removes them. Dust, scanner edges and what shows through from the back don't count.
It looks at the selected pages, or all.

## Interleave Fronts and Backs

Puts a double-sided scan made one side at a time back in order. Scan all fronts, turn the stack
over, scan all backs, and load both, fronts first. Interleave takes the selected pages, or all,
the first half as the fronts and the rest as the backs, and orders them 1, 2, 3, 4, … The dialog
tells how many pages it takes as fronts and as backs before it does anything.

The backs of a turned-over stack come last page first, which is what it expects. Untick **The
backs were scanned last page first** when they're in order already.

The command line has all three as `straighten`, `remove-blank` and `interleave`, see the
[command line](../command-line.md).
