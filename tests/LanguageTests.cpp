#include <catch2/catch_test_macros.hpp>

#include "core/Compressor.hpp"
#include "core/Language.hpp"

import std;

namespace
{

// Only what's inside braces, so a string and its translation can be compared
std::string placeholders(std::string_view text)
{
    std::string found;
    int         depth = 0;
    for (char c : text)
    {
        if (c == '{')
        {
            ++depth;
        }
        if (depth > 0)
        {
            found += c;
        }
        if (c == '}')
        {
            --depth;
        }
    }
    return found;
}

// Sets a language for one test and goes back to English after
struct LanguageScope
{
    explicit LanguageScope(pdfkram::Language language)
    {
        pdfkram::set_language(language);
    }
    ~LanguageScope()
    {
        pdfkram::set_language(pdfkram::Language::English);
    }
};

} // namespace

TEST_CASE("Every German text keeps the placeholders of its English", "[language]")
{
    std::set<std::string_view> keys;
    for (const auto& [english, german] : pdfkram::german_translations())
    {
        INFO(english);
        CHECK(keys.insert(english).second);
        CHECK(placeholders(english) == placeholders(german));
        CHECK(std::ranges::count(english, '\n') == std::ranges::count(german, '\n'));
    }
}

TEST_CASE("Texts follow the language", "[language]")
{
    CHECK(pdfkram::tr("Open") == "Open");
    CHECK(pdfkram::trn(2, "{} page", "{} pages") == "2 pages");

    const LanguageScope german(pdfkram::Language::German);
    CHECK(pdfkram::tr("Open") == "Öffnen");
    CHECK(pdfkram::trn(1, "{} page", "{} pages") == "1 Seite");
    CHECK(pdfkram::tr("Not in the table") == "Not in the table");

    // Numbers the German way
    pdfkram::CompressPreview preview;
    preview.images   = 3;
    preview.bytes    = 5'800'000;
    preview.max_dpi  = 300.0;
    preview.to_scale = 3;
    CHECK(pdfkram::describe_preview(preview, {}) ==
          "3 Bilder, 5,8 MB, mit bis zu 300 DPI dargestellt\n- 3 werden auf 150 DPI verkleinert");
}
