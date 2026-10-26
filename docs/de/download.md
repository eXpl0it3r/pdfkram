---
hide:
  - navigation
  - toc
---

# Download

[Die neueste Version herunterladen](https://github.com/eXpl0it3r/pdfkram/releases/latest){ .md-button .md-button--primary }

Das Zip enthält:

- `pdfkram.exe`
- das README
- die MIT-Lizenz von PDFKram
- die Lizenzen der darin verwendeten Software

Irgendwohin entpacken und `pdfkram.exe` starten. Es gibt keine Installation und auch sonst nichts
zu installieren.

- Windows 10 ab Version 1703 oder Windows 11, 64 Bit
- Keine Internetverbindung, kein Konto, es wird nichts verschickt

PDFKram speichert seine wenigen Einstellungen in `%APPDATA%\PDFKram\settings.ini`:

- die Sprache
- die Grösse der Miniaturansichten
- die letzten Einstellungen zum Komprimieren und Exportieren
- die Optionen im Menü „Speichern“

Nach dem Löschen des Ordners gelten wieder die Standardwerte.

## Jeder Build

GitHub Actions baut und testet jeden Commit, und jeder Lauf behält sein Paket als Artefakt. Ist
eine Korrektur noch in keiner Version, hat sie der neueste Lauf in der
[Liste der Läufe](https://github.com/eXpl0it3r/pdfkram/actions/workflows/ci.yml) schon. Zum
Herunterladen eines Artefakts braucht es ein GitHub-Konto.

## Öffnen mit

Um PDFs im Explorer mit PDFKram zu öffnen, ein PDF mit der rechten Maustaste anklicken, **Öffnen
mit > Andere App auswählen** wählen und im Dialog `pdfkram.exe` auf dem PC suchen. So übergebene
Dateien öffnen sich im Fenster von PDFKram, genauso wie Dateien, die auf die Exe gezogen werden.

Ein Rechtsklick auf die Schaltfläche von PDFKram in der Taskleiste zeigt drei Verknüpfungen, die
jeweils ein neues Fenster öffnen:

- **PDFs oder Bilder öffnen…** (`pdfkram --open`)
- **Ein PDF komprimieren…** (`pdfkram --compress`)
- **Bilder in ein PDF umwandeln…** (`pdfkram --images-to-pdf`)
