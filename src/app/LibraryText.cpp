#include "app/LibraryText.hpp"

#include <winui/winui.hpp>

namespace pdfkram::app
{

namespace
{

ui::Strings german()
{
    ui::Strings text;

    text.commands.cut              = {"Ausschneiden", "Die Auswahl ausschneiden und in die Zwischenablage legen"};
    text.commands.copy             = {"Kopieren", "Die Auswahl in die Zwischenablage kopieren"};
    text.commands.paste            = {"Einfügen", "Den Inhalt der Zwischenablage an dieser Stelle einfügen"};
    text.commands.select_all       = {"Alles auswählen", "Den ganzen Inhalt auswählen"};
    text.commands.delete_selection = {"Löschen", "Die Auswahl löschen"};
    text.commands.share            = {"Teilen", "Die Auswahl teilen"};
    text.commands.save             = {"Speichern", "Die Änderungen speichern"};
    text.commands.open             = {"Öffnen", "Öffnen"};
    text.commands.close            = {"Schliessen", "Schliessen"};
    text.commands.pause            = {"Anhalten", "Anhalten"};
    text.commands.play             = {"Wiedergeben", "Wiedergeben"};
    text.commands.stop             = {"Beenden", "Beenden"};
    text.commands.forward          = {"Vorwärts", "Zum nächsten Element"};
    text.commands.backward         = {"Zurück", "Zum vorherigen Element"};
    text.commands.undo             = {"Rückgängig", "Die letzte Aktion rückgängig machen"};
    text.commands.redo             = {"Wiederholen", "Die zuletzt rückgängig gemachte Aktion wiederholen"};

    // The names on a German keyboard
    text.keys.ctrl      = "Strg";
    text.keys.shift     = "Umschalt";
    text.keys.enter     = "Eingabe";
    text.keys.space     = "Leertaste";
    text.keys.up        = "Oben";
    text.keys.down      = "Unten";
    text.keys.left      = "Links";
    text.keys.right     = "Rechts";
    text.keys.backspace = "Rücktaste";
    text.keys.del       = "Entf";
    text.keys.insert    = "Einfg";
    text.keys.home      = "Pos1";
    text.keys.end       = "Ende";
    text.keys.page_up   = "Bild auf";
    text.keys.page_down = "Bild ab";

    text.common.close = "Schliessen";

    text.window_frame.minimize = "Minimieren";
    text.window_frame.maximize = "Maximieren";
    text.window_frame.restore  = "Wiederherstellen";
    text.window_frame.close    = "Schliessen";

    text.text_menu.delete_repeated_word    = "Wiederholtes Wort löschen";
    text.text_menu.no_spelling_suggestions = "(Keine Vorschläge)";
    text.text_menu.add_to_dictionary       = "Zum Wörterbuch hinzufügen";
    text.text_menu.ignore                  = "Ignorieren";

    text.command_bar.see_more     = "Mehr anzeigen";
    text.command_bar.see_less     = "Weniger anzeigen";
    text.command_bar.more_options = "Weitere Optionen";
    text.command_bar.less_options = "Weniger Optionen";

    text.file_picker.all_files = "Alle Dateien";
    return text;
}

} // namespace

void apply_library_text(Language language)
{
    ui::set_strings(language == Language::German ? german() : ui::Strings{});
}

} // namespace pdfkram::app
