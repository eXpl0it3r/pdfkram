# PDFKram

Organize, convert and compress PDFs offline, in one small Windows app.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/screenshots/window-dark.png">
  <img alt="The PDFKram window showing the pages of a PDF as thumbnails" src="docs/assets/screenshots/window-light.png">
</picture>

- Reorder, merge, split and extract pages by dragging thumbnails, with undo and redo
- Shrink the images in a PDF: a lower resolution and JPEG quality, black and white JBIG2 for text
  scans, or sharp text over a small background for color scans
- Straighten and crop scans, find blank pages, and put double-sided scans back in order
- Turn pages into images and images into pages, or export the images a PDF holds
- Do most of it from the command line as well, `pdfkram help` lists the commands
- In English and German

PDFKram is a single exe for Windows. Unzip it anywhere and run it, there's nothing to install and
nothing is sent anywhere.

**[Download the latest release](https://github.com/eXpl0it3r/pdfkram/releases/latest)**, or read
how to use it on [pdfkram.com](https://pdfkram.com), including the
[command line](https://pdfkram.com/command-line/).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/screenshots/compress-dialog-dark.png">
  <img alt="The compress dialog showing a page now and compressed, with its size both ways" src="docs/assets/screenshots/compress-dialog-light.png">
</picture>

## Building

You need Windows, CMake 4.4 or newer and MSVC (Visual Studio 2022 17.6 or newer). From a Developer
Command Prompt:

```
cmake --preset msvc
cmake --build --preset msvc-release
ctest --preset msvc-release
```

Use the test presets instead of a bare `ctest`, which also runs qpdf's own tests and needs Perl.
[Building from source](https://pdfkram.com/about/building/) covers the dependencies, the tests and
packaging.

## License

PDFKram is licensed under the [MIT license](LICENSE). The third-party software in it comes with its
own licenses, which `pdfkram licenses` prints and the package includes.
