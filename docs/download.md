---
hide:
  - navigation
  - toc
---

# Download

[Download the latest release](https://github.com/eXpl0it3r/pdfkram/releases/latest){ .md-button .md-button--primary }

The zip holds:

- `pdfkram.exe`
- the README
- PDFKram's MIT license
- the licenses of the third-party software in it

Unpack it anywhere and run `pdfkram.exe`. There's no installer and nothing else to install.

- Windows 10, version 1703 or newer, or Windows 11, 64-bit
- No internet connection, no account, nothing is sent anywhere

PDFKram keeps its few settings in `%APPDATA%\PDFKram\settings.ini`:

- the language
- the thumbnail size
- the last compress and export settings
- the Save menu's options

Delete the folder to start over with the defaults.

## Every Build

GitHub Actions builds and tests every commit, and each run keeps its package as an artifact. If a
fix hasn't made it into a release yet, the newest run in the
[list of runs](https://github.com/eXpl0it3r/pdfkram/actions/workflows/ci.yml) has it. You need a
GitHub account to download an artifact.

## Open With

To open PDFs with PDFKram from Explorer, right-click a PDF, pick **Open with > Choose another
app**, then **Choose an app on your PC** and select `pdfkram.exe`. PDFKram opens files passed this
way in its window, the same as files dropped on the exe.

Right-click PDFKram's button on the taskbar for three shortcuts, each of them opens a new window:

- **Open PDFs or images…** (`pdfkram --open`)
- **Compress a PDF…** (`pdfkram --compress`)
- **Turn images into a PDF…** (`pdfkram --images-to-pdf`)
