#pragma once

#include <cstddef>
#include <format>
#include <locale>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace pdfkram
{

/// The languages the window speaks; the command line stays English
enum class Language
{
    English,
    German,
};

/// The language Windows shows its own UI in, English unless it's one PDFKram speaks
[[nodiscard]] Language system_language();

/// Switches the text tr() gives; English until called
void set_language(Language language);

[[nodiscard]] Language language();

/// The locale numbers get written in, for the `L` format specifier
[[nodiscard]] const std::locale& text_locale();

/// `english` in the current language. The translations are a table in Language.cpp, keyed by the
/// English text; a text missing there stays English.
[[nodiscard]] std::string tr(std::string_view english);

/// The German table, English first, for checking it
[[nodiscard]] std::span<const std::pair<std::string_view, std::string_view>> german_translations();

/// tr() of a format string, filled in with `args` in the current language's locale
template <typename... Args>
[[nodiscard]] std::string trf(std::string_view english, const Args&... args)
{
    return std::vformat(text_locale(), tr(english), std::make_format_args(args...));
}

/// trf() of `one` when `count` is 1 and of `other` otherwise; `count` comes first in the arguments.
/// English and German both only tell one from many.
template <typename... Args>
[[nodiscard]] std::string trn(std::size_t count, std::string_view one, std::string_view other, const Args&... args)
{
    return trf(count == 1 ? one : other, count, args...);
}

} // namespace pdfkram
