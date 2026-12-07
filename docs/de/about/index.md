# Über

PDFKram ist in C++ geschrieben und steht unter der
[MIT-Lizenz](https://github.com/eXpl0it3r/pdfkram/blob/master/LICENSE). Der Quellcode liegt auf
[GitHub](https://github.com/eXpl0it3r/pdfkram), und Fehler und Ideen gehören in die
[Issues](https://github.com/eXpl0it3r/pdfkram/issues).

## Gebaut mit

- [PDFium](https://pdfium.googlesource.com/pdfium/) rendert die Seiten und liest ihre Bilder
- [qpdf](https://github.com/qpdf/qpdf) schreibt die PDFs, mit [zlib](https://zlib.net/) und
  [libjpeg-turbo](https://libjpeg-turbo.org/)
- [Leptonica](http://www.leptonica.org/) und [jbig2enc](https://github.com/agl/jbig2enc) finden die
  Schräglage von Scans und kodieren schwarzweisse Bilder als JBIG2
- [libwinui](https://libwinui.com) zeichnet das Fenster

Ihre Lizenzen liegen dem Download bei, und `pdfkram licenses` gibt sie aus.

## Einsatz von LLMs

Grosse Teile von PDFKrams Code und Dokumentation wurden mit einem LLM-Coding-Agent geschrieben.
