# About

PDFKram is written in C++ and licensed under the [MIT
license](https://github.com/eXpl0it3r/pdfkram/blob/master/LICENSE). The source is on
[GitHub](https://github.com/eXpl0it3r/pdfkram), and bugs and ideas go into its
[issues](https://github.com/eXpl0it3r/pdfkram/issues).

## Built With

- [PDFium](https://pdfium.googlesource.com/pdfium/) renders the pages and reads their images
- [qpdf](https://github.com/qpdf/qpdf) writes the PDFs, with [zlib](https://zlib.net/) and
  [libjpeg-turbo](https://libjpeg-turbo.org/)
- [Leptonica](http://www.leptonica.org/) and [jbig2enc](https://github.com/agl/jbig2enc) find the
  skew of scans and encode black and white images as JBIG2
- [libwinui](https://libwinui.com) draws the window

Their licenses come with the download, and `pdfkram licenses` prints them.

## LLM Usage

Large parts of PDFKram's code and documentation were written with an LLM coding agent.
