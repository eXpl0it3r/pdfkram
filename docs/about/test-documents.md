# Test Documents

The tests and the screenshots on this site use three NASA documents from the [NASA Technical Reports
Server](https://ntrs.nasa.gov). NTRS marks all three as public use permitted, without third-party
material. They aren't part of the repository. The tests download them and check their SHA-256.

| Document                                                                                       | Pages | Size    | What it tests                                                                                                            |
| ---------------------------------------------------------------------------------------------- | ----- | ------- | ------------------------------------------------------------------------------------------------------------------------ |
| [Apollo 11 lunar landing mission press kit](https://ntrs.nasa.gov/citations/19690022248), 1969 | 254   | 28.0 MB | Typewritten pages scanned black and white (CCITT G4) at 300 DPI, a few photos and diagrams in grayscale, 19 skewed pages |
| [Spinoff 1999](https://ntrs.nasa.gov/citations/20000018973)                                    | 93    | 4.1 MB  | Typeset with nested bookmarks, links between pages and color photos in several encodings                                 |
| [Spinoff 1993](https://ntrs.nasa.gov/citations/19940020536)                                    | 146   | 24.8 MB | Scanned in color (JPEG) at 150 DPI, two empty pages, 45 skewed pages                                                     |

Every command of the [command line](../command-line.md) runs on at least one of them, and the tests
use qpdf to check the results:

- which page of the input ended up where
- the bookmarks
- the links
- how the images are stored
- that qpdf reads the file without a warning
