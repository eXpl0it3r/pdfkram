#include "core/Language.hpp"

#define NOMINMAX
#include <Windows.h>

import std;

namespace pdfkram
{

namespace
{

using Translation = std::pair<std::string_view, std::string_view>;

// Every text the window shows, keyed by its English. Format strings keep their placeholders in the
// same order; `L` writes numbers the language's way (5,8 MB).
constexpr Translation German[] = {
    // Command bar and context menu
    {"Open", "Öffnen"},
    {"Add", "Hinzufügen"},
    {"Rotate left", "Links drehen"},
    {"Rotate right", "Rechts drehen"},
    {"Delete", "Löschen"},
    {"Save selected pages as PDF…", "Ausgewählte Seiten als PDF speichern…"},
    {"Split into separate files…", "In einzelne Dateien aufteilen…"},
    {"Export", "Exportieren"},
    {"Pages as images…", "Seiten als Bilder…"},
    {"Embedded images…", "Eingebettete Bilder…"},
    {"Scans", "Scans"},
    {"Select", "Auswählen"},
    {"Select all", "Alle auswählen"},
    {"Select none", "Auswahl aufheben"},
    {"No pages selected", "Keine Seiten ausgewählt"},
    {"{1} of {0} page selected", "{1} von {0} Seite ausgewählt"},
    {"{1} of {0} pages selected", "{1} von {0} Seiten ausgewählt"},
    {"Compress and save as…", "Komprimieren und speichern unter…"},
    {"Extract embedded images…", "Eingebettete Bilder extrahieren…"},
    {"Remove all pages", "Alle Seiten entfernen"},
    {"Larger thumbnails", "Grössere Miniaturansichten"},
    {"Smaller thumbnails", "Kleinere Miniaturansichten"},
    {"About {}", "Über {}"},
    {"Duplicate", "Duplizieren"},
    {"Save as PDF…", "Als PDF speichern…"},
    {"Export as images…", "Als Bilder exportieren…"},
    {"Fast web view", "Schnelle Webanzeige"},
    {"Leave out metadata", "Metadaten weglassen"},
    {"Find blank pages", "Leere Seiten finden"},
    {"Copy as image", "Als Bild kopieren"},
    {"Insert a blank page", "Leere Seite einfügen"},
    {"Before this page", "Vor dieser Seite"},
    {"After this page", "Nach dieser Seite"},

    // Window
    {"Drop PDFs or images here", "PDFs oder Bilder hierher ziehen"},
    {"or use Open and Add above", "oder oben „Öffnen“ und „Hinzufügen“ verwenden"},
    {"Thumbnail size", "Grösse der Miniaturansichten"},
    {"Insert {} file", "{} Datei einfügen"},
    {"Insert {} files", "{} Dateien einfügen"},
    {"Add {} file", "{} Datei hinzufügen"},
    {"Add {} files", "{} Dateien hinzufügen"},
    {"No pages", "Keine Seiten"},
    {"{} page", "{} Seite"},
    {"{} pages", "{} Seiten"},
    {"{} file", "{} Datei"},
    {"{} files", "{} Dateien"},
    {"{} from {}", "{} aus {}"},
    {"Couldn't open {}", "Konnte nicht geöffnet werden: {}"},
    {"Blank page", "Leere Seite"},

    // Pickers
    {"PDFs and images", "PDFs und Bilder"},
    {"PDF documents", "PDF-Dokumente"},
    {"All files", "Alle Dateien"},
    {"Add PDFs or images", "PDFs oder Bilder hinzufügen"},
    {"PDFs…", "PDFs…"},
    {"Images…", "Bilder…"},
    {"Add PDFs", "PDFs hinzufügen"},
    {"Add images", "Bilder hinzufügen"},
    {"Open PDFs or images", "PDFs oder Bilder öffnen"},
    {"Save as PDF", "Als PDF speichern"},
    {"Save the compressed PDF", "Komprimiertes PDF speichern"},
    {"Folder for the parts", "Ordner für die Teile"},
    {"Folder for the images", "Ordner für die Bilder"},
    {"Document", "Dokument"},
    {"{}_small", "{}_klein"},
    {"{}_part{:0{}}.pdf", "{}_teil{:0{}}.pdf"},

    // Taskbar
    {"Images", "Bilder"},
    {"Choose the PDF to compress", "PDF zum Komprimieren wählen"},
    {"Choose the images", "Bilder wählen"},
    {"Open PDFs or images…", "PDFs oder Bilder öffnen…"},
    {"Compress a PDF…", "Ein PDF komprimieren…"},
    {"Makes the images in a PDF smaller", "Verkleinert die Bilder in einem PDF"},
    {"Turn images into a PDF…", "Bilder in ein PDF umwandeln…"},
    {"Puts each image on a page of its own", "Legt jedes Bild auf eine eigene Seite"},

    // History and the page view
    {"Undo", "Rückgängig"},
    {"Redo", "Wiederholen"},
    {"Save the changes?", "Änderungen speichern?"},
    {"The pages changed since they were last saved.", "Die Seiten wurden seit dem letzten Speichern geändert."},
    {"Save", "Speichern"},
    {"Don't save", "Nicht speichern"},
    {"Back to the pages", "Zurück zu den Seiten"},
    {"Previous page", "Vorherige Seite"},
    {"Next page", "Nächste Seite"},
    {"Zoom in", "Vergrössern"},
    {"Zoom out", "Verkleinern"},
    {"Fit to window", "An Fenster anpassen"},

    // Drop bands
    {"Drop here to put them at the start", "Hier ablegen, um sie an den Anfang zu setzen"},
    {"Drop here to put them at the end", "Hier ablegen, um sie ans Ende zu setzen"},
    {"Insert {} file at the start", "{} Datei am Anfang einfügen"},
    {"Insert {} files at the start", "{} Dateien am Anfang einfügen"},
    {"Add {} file at the end", "{} Datei am Ende anfügen"},
    {"Add {} files at the end", "{} Dateien am Ende anfügen"},

    // Scans
    {"Interleave fronts and backs…", "Vorder- und Rückseiten verschränken…"},
    {"Interleave fronts and backs", "Vorder- und Rückseiten verschränken"},
    {"Interleave", "Verschränken"},
    {"Of these {} pages, the first {} are taken as the fronts and the other {} as the backs.",
     "Von diesen {} Seiten werden die ersten {} als Vorderseiten und die übrigen {} als Rückseiten genommen."},
    {"The backs were scanned last page first", "Die Rückseiten wurden von der letzten Seite her gescannt"},
    {"Straighten and crop", "Gerade richten und zuschneiden"},
    {"Remove straightening and cropping", "Geraderichten und Zuschnitt entfernen"},
    {"Straightened the page and trimmed its edges", "Die Seite wurde gerade gerichtet und ihre Ränder beschnitten"},
    {"Straightened the page", "Die Seite wurde gerade gerichtet"},
    {"Trimmed the page's edges", "Die Ränder der Seite wurden beschnitten"},
    {"Adjusted {} of {} pages: {} ({} straightened, {} trimmed)",
     "{} von {} Seiten angepasst: {} ({} gerade gerichtet, {} beschnitten)"},
    {"Select them", "Diese auswählen"},
    {"{} and {}", "{} und {}"},
    {"Turned {:.1Lf}° clockwise to straighten it", "Um {:.1Lf}° im Uhrzeigersinn gerade gerichtet"},
    {"Turned {:.1Lf}° counter-clockwise to straighten it", "Um {:.1Lf}° gegen den Uhrzeigersinn gerade gerichtet"},
    {"Scanner edges trimmed", "Scannerränder beschnitten"},
    {"The page is back as it was scanned", "Die Seite ist wieder wie gescannt"},
    {"{} pages are back as they were scanned", "{} Seiten sind wieder wie gescannt"},
    {"Looking at the pages…", "Seiten werden untersucht…"},
    {"Looking at page {} of {}…", "Seite {} von {} wird untersucht…"},
    {"The page needed no straightening or trimming", "Die Seite musste weder gerade gerichtet noch zugeschnitten werden"},
    {"None of the {} pages needed straightening or trimming",
     "Keine der {} Seiten musste gerade gerichtet oder zugeschnitten werden"},
    {"The page isn't blank", "Die Seite ist nicht leer"},
    {"None of the {} pages is blank", "Keine der {} Seiten ist leer"},
    {"Page {1} looks blank and is selected now, Delete removes it",
     "Seite {1} scheint leer und ist nun ausgewählt, „Löschen“ entfernt sie"},
    {"{} pages look blank and are selected now, Delete removes them: {}",
     "{} Seiten scheinen leer und sind nun ausgewählt, „Löschen“ entfernt sie: {}"},
    {"The clipboard is busy, try again", "Die Zwischenablage ist gerade belegt, bitte nochmals versuchen"},
    {"Copied page {} as an image", "Seite {} als Bild kopiert"},
    {"Now", "Jetzt"},
    {"Compressed", "Komprimiert"},
    {"Page {} of {}: making the preview…", "Seite {} von {}: Vorschau wird erstellt…"},
    {"Page {} of {}: {} now, {} compressed", "Seite {} von {}: jetzt {}, komprimiert {}"},
    {"{} KB", "{} KB"},
    {"{:.1Lf} MB", "{:.1Lf} MB"},

    // Dialogs
    {"Close", "Schliessen"},
    {"Cancel", "Abbrechen"},
    {"Save as…", "Speichern unter…"},
    {"Choose folder…", "Ordner wählen…"},
    {"Third-party notices", "Hinweise zu verwendeter Software"},
    {"Language", "Sprache"},
    {"As in Windows", "Wie in Windows"},
    {"Compress images", "Bilder komprimieren"},
    {"Compress", "Komprimieren"},
    {"Compress images…", "Bilder komprimieren…"},
    {"Remove compression", "Komprimierung entfernen"},
    {"Apply", "Übernehmen"},
    {"Compress the images of page {1}", "Bilder von Seite {1} komprimieren"},
    {"Compress the images of {} pages", "Bilder von {} Seiten komprimieren"},
    {"\n- {} is also on other pages that keep more of it, and gets their settings",
     "\n- {} ist auch auf anderen Seiten, die mehr davon behalten, und bekommt deren Einstellungen"},
    {"\n- {} are also on other pages that keep more of them, and get their settings",
     "\n- {} sind auch auf anderen Seiten, die mehr davon behalten, und bekommen deren Einstellungen"},
    {"The images of all pages get compressed when saving", "Die Bilder aller Seiten werden beim Speichern komprimiert"},
    {"The images of page {1} get compressed when saving", "Die Bilder von Seite {1} werden beim Speichern komprimiert"},
    {"The images of {} pages get compressed when saving: {}",
     "Die Bilder von {} Seiten werden beim Speichern komprimiert: {}"},
    {"Images get compressed when saving: black and white, at least {:.0f} DPI",
     "Bilder werden beim Speichern komprimiert: schwarzweiss, mindestens {:.0f} DPI"},
    {"Images get compressed when saving: gray, at most {:.0f} DPI, JPEG quality {}",
     "Bilder werden beim Speichern komprimiert: grau, höchstens {:.0f} DPI, JPEG-Qualität {}"},
    {"Images get compressed when saving: at most {:.0f} DPI, JPEG quality {}",
     "Bilder werden beim Speichern komprimiert: höchstens {:.0f} DPI, JPEG-Qualität {}"},
    {"Images get compressed when saving: scans with sharp text over a background of at most {:.0f} DPI, JPEG quality {}",
     "Bilder werden beim Speichern komprimiert: Scans mit scharfem Text über einem Hintergrund mit höchstens {:.0f} DPI, JPEG-Qualität {}"},
    {"The page's images stay as they are when saving", "Die Bilder der Seite bleiben beim Speichern, wie sie sind"},
    {"The images of {} pages stay as they are when saving", "Die Bilder von {} Seiten bleiben beim Speichern, wie sie sind"},
    {"Resolution (DPI)", "Auflösung (DPI)"},
    {"150 suits screens and most printing; 300 keeps fine print sharp",
     "150 genügt für Bildschirme und die meisten Ausdrucke, 300 hält auch Kleingedrucktes scharf"},
    {"JPEG quality", "JPEG-Qualität"},
    {"Always re-encode JPEGs at this quality", "JPEGs immer mit dieser Qualität neu kodieren"},
    {"Turn color images gray", "Farbbilder in Graustufen umwandeln"},
    {"Black and white, for scans of text (smallest, photos suffer)",
     "Schwarzweiss für Textscans (am kleinsten, Fotos leiden)"},
    {"Sharp text over a smaller background, for color scans", "Scharfer Text über kleinerem Hintergrund, für Farbscans"},
    {"Split into separate files", "In einzelne Dateien aufteilen"},
    {"Every few pages", "Alle paar Seiten"},
    {"By page ranges", "Nach Seitenbereichen"},
    {"At the bookmarks, into {} file", "An den Lesezeichen, in {} Datei"},
    {"At the bookmarks, into {} files", "An den Lesezeichen, in {} Dateien"},
    {"Pages per file", "Seiten pro Datei"},
    {"Ranges, one file each", "Bereiche, je eine Datei"},
    {"Format", "Format"},
    {"Export {} page as images", "{} Seite als Bild exportieren"},
    {"Export {} pages as images", "{} Seiten als Bilder exportieren"},

    // Work and its outcome
    {"There are no pages to save", "Es gibt keine Seiten zum Speichern"},
    {"There are no PDF pages to extract images from", "Es gibt keine PDF-Seiten, aus denen sich Bilder extrahieren lassen"},
    {"Looking at the images…", "Bilder werden untersucht…"},
    {"Still busy with the last save", "Das letzte Speichern läuft noch"},
    {"Still busy with the last task", "Die letzte Aufgabe läuft noch"},
    {"Saving {}…", "{} wird gespeichert…"},
    {"Saving {} files…", "{} Dateien werden gespeichert…"},
    {"Compressing image {} of {}…", "Bild {} von {} wird komprimiert…"},
    {"Writing {}…", "{} wird geschrieben…"},
    {"{} ({} of {})", "{} ({} von {})"},
    {"Saving failed: {}", "Speichern fehlgeschlagen: {}"},
    {"{} is open, save the selected pages under another name",
     "{} ist geöffnet, bitte die ausgewählten Seiten unter einem anderen Namen speichern"},
    {"Saved {}", "{} gespeichert"},
    {"The pages changed while saving, so the window stays open",
     "Die Seiten haben sich beim Speichern geändert, deshalb bleibt das Fenster offen"},
    {"Saved {} files to {}", "{} Dateien in {} gespeichert"},
    {" ({:.1Lf} MB, shrank {} of {} images from {:.1Lf} to {:.1Lf} MB)",
     " ({:.1Lf} MB, {} von {} Bildern von {:.1Lf} auf {:.1Lf} MB verkleinert)"},
    {"{} is one of the open files, choose another folder",
     "{} ist eine der geöffneten Dateien, bitte einen anderen Ordner wählen"},
    {"{} file is already in the folder", "{} Datei ist schon im Ordner"},
    {"{} files are already in the folder", "{} Dateien sind schon im Ordner"},
    {"Replace", "Ersetzen"},
    {"Exporting {} page…", "{} Seite wird exportiert…"},
    {"Exporting {} pages…", "{} Seiten werden exportiert…"},
    {"Exported {} image to {}", "{} Bild nach {} exportiert"},
    {"Exported {} images to {}", "{} Bilder nach {} exportiert"},
    {"Extracting images…", "Bilder werden extrahiert…"},
    {"Extracted {} image to {}", "{} Bild nach {} extrahiert"},
    {"Extracted {} images to {}", "{} Bilder nach {} extrahiert"},
    {"Failed: {}", "Fehlgeschlagen: {}"},

    // What compressing would do
    {"There are no images on the pages", "Auf den Seiten sind keine Bilder"},
    {"{} image, {:.1Lf} MB, drawn at up to {:.0f} DPI", "{} Bild, {:.1Lf} MB, mit bis zu {:.0f} DPI dargestellt"},
    {"{} images, {:.1Lf} MB, drawn at up to {:.0f} DPI", "{} Bilder, {:.1Lf} MB, mit bis zu {:.0f} DPI dargestellt"},
    {"\n- {} gets scaled down to {:.0f} DPI", "\n- {} wird auf {:.0f} DPI verkleinert"},
    {"\n- {} get scaled down to {:.0f} DPI", "\n- {} werden auf {:.0f} DPI verkleinert"},
    {"\n- {} gets stored as JPEG", "\n- {} wird als JPEG gespeichert"},
    {"\n- {} get stored as JPEG", "\n- {} werden als JPEG gespeichert"},
    {"\n- {} JPEG gets re-encoded at quality {}", "\n- {} JPEG wird mit Qualität {} neu kodiert"},
    {"\n- {} JPEGs get re-encoded at quality {}", "\n- {} JPEGs werden mit Qualität {} neu kodiert"},
    {"\n- {} gets stored black and white as JBIG2", "\n- {} wird schwarzweiss als JBIG2 gespeichert"},
    {"\n- {} get stored black and white as JBIG2", "\n- {} werden schwarzweiss als JBIG2 gespeichert"},
    {"\n- {} gets split into sharp text and a background at {:.0f} DPI",
     "\n- {} wird in scharfen Text und einen Hintergrund mit {:.0f} DPI aufgeteilt"},
    {"\n- {} get split into sharp text and a background at {:.0f} DPI",
     "\n- {} werden in scharfen Text und einen Hintergrund mit {:.0f} DPI aufgeteilt"},
    {"\nNothing would change with these settings", "\nMit diesen Einstellungen würde sich nichts ändern"},
};

// Set on the UI thread, read by messages built on the render thread too
std::atomic<Language> current = Language::English;

const std::unordered_map<std::string_view, std::string_view>& german()
{
    static const std::unordered_map<std::string_view, std::string_view> table(std::begin(German), std::end(German));
    return table;
}

std::locale make_locale(const char* name)
{
    try
    {
        return std::locale(name);
    } catch (const std::runtime_error&)
    {
        return std::locale::classic();
    }
}

} // namespace

std::span<const std::pair<std::string_view, std::string_view>> german_translations()
{
    return German;
}

Language system_language()
{
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN ? Language::German : Language::English;
}

void set_language(Language language)
{
    current = language;
}

Language language()
{
    return current;
}

const std::locale& text_locale()
{
    static const std::locale english = std::locale::classic();
    static const std::locale german  = make_locale("de-DE");
    return current == Language::German ? german : english;
}

std::string tr(std::string_view english)
{
    if (current == Language::German)
    {
        if (const auto it = german().find(english); it != german().end())
        {
            return std::string(it->second);
        }
#ifndef NDEBUG
        OutputDebugStringA(std::format("PDFKram: no German for \"{}\"\n", english).c_str());
#endif
    }
    return std::string(english);
}

} // namespace pdfkram
