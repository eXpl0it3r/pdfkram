#include <qpdf/QPDF.hh>

#include "cli/Cli.hpp"

#include "Notices.hpp"
#include "core/Assembler.hpp"
#include "core/Document.hpp"
#include "core/Extractor.hpp"
#include "core/PageRanges.hpp"
#include "core/Pdfium.hpp"
#include "core/Straighten.hpp"
#include "core/Utf8.hpp"
#include "core/Version.hpp"

#include <cstdio> // stdout and stderr are macros, which import std leaves out
import std;

namespace pdfkram::cli
{

namespace
{

// A number with nothing after it, so "9O" or "150dpi" don't pass as 9 and 150
template <typename T>
bool parse_number(std::string_view text, T& value)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

struct Command
{
    std::string_view                                           name;
    std::string_view                                           usage;
    std::string_view                                           summary;
    std::function<int(std::span<const std::string> arguments)> run;
};

int print_help();

// --web and --no-metadata, which every command that writes a PDF takes
WriteOptions g_writing;

int print_version(std::span<const std::string>)
{
    std::println("PDFKram {}", version());
    std::println("PDFium {}", pdfium_version());
    std::println("qpdf {}", qpdf_version());
    return 0;
}

int print_info(std::span<const std::string> arguments)
{
    if (arguments.size() != 1)
    {
        std::println(stderr, "Usage: pdfkram info <file.pdf>");
        return 2;
    }

    const std::filesystem::path path = path_from_utf8(arguments[0]);

    QPDF qpdf;
    qpdf.processFile(arguments[0].c_str());
    std::println("File:       {}", arguments[0]);
    std::println("Version:    {}", qpdf.getPDFVersion());
    std::println("Pages:      {}", qpdf.getAllPages().size());
    std::println("Encrypted:  {}", qpdf.isEncrypted() ? "yes" : "no");

    const PdfiumLibrary  pdfium;
    const PdfiumDocument document(path);
    std::println("Renderable: {} pages", document.page_count());
    return 0;
}

int usage_error(std::string_view usage)
{
    std::println(stderr, "Usage: pdfkram {}", usage);
    return 2;
}

int merge(std::span<const std::string> arguments)
{
    if (arguments.size() < 2)
    {
        return usage_error("merge <output.pdf> <input>...");
    }

    Document document;
    for (const std::string& input : arguments.subspan(1))
    {
        document.add_file(path_from_utf8(input));
    }
    assemble(document, path_from_utf8(arguments[0]), nullptr, g_writing);
    std::println("Wrote {} pages to {}", document.pages().size(), arguments[0]);
    return 0;
}

// Writes the pages of a single input file after `select` picked, reordered or turned them
int write_selection(const std::string& input, const std::string& output, auto&& select)
{
    Document document;
    document.add_file(path_from_utf8(input));
    select(document);
    assemble(document, path_from_utf8(output), nullptr, g_writing);
    std::println("Wrote {} pages to {}", document.pages().size(), output);
    return 0;
}

int pages(std::span<const std::string> arguments)
{
    if (arguments.size() != 3)
    {
        return usage_error("pages <input.pdf> <ranges> <output.pdf>");
    }

    return write_selection(arguments[0],
                           arguments[2],
                           [&](Document& document)
                           {
                               std::vector<PageRef> selected;
                               for (std::size_t index : parse_page_ranges(arguments[1], document.pages().size()))
                               {
                                   selected.push_back(document.pages()[index]);
                               }
                               document.pages() = std::move(selected);
                           });
}

int delete_pages(std::span<const std::string> arguments)
{
    if (arguments.size() != 3)
    {
        return usage_error("delete <input.pdf> <ranges> <output.pdf>");
    }

    return write_selection(arguments[0],
                           arguments[2],
                           [&](Document& document)
                           { document.remove_pages(parse_page_ranges(arguments[1], document.pages().size())); });
}

int rotate(std::span<const std::string> arguments)
{
    if (arguments.size() != 3 && arguments.size() != 4)
    {
        return usage_error("rotate <input.pdf> <degrees> <output.pdf> [ranges]");
    }

    int                degrees = 0;
    const std::string& text    = arguments[1];
    if (!parse_number(text, degrees))
    {
        return usage_error("rotate <input.pdf> <degrees> <output.pdf> [ranges]");
    }

    return write_selection(arguments[0],
                           arguments[2],
                           [&](Document& document)
                           {
                               std::vector<std::size_t> indices;
                               if (arguments.size() == 4)
                               {
                                   indices = parse_page_ranges(arguments[3], document.pages().size());
                               }
                               else
                               {
                                   for (std::size_t i = 0; i < document.pages().size(); ++i)
                                   {
                                       indices.push_back(i);
                                   }
                               }
                               document.rotate_pages(indices, degrees);
                           });
}

int split(std::span<const std::string> arguments)
{
    constexpr std::string_view usage = "split <input.pdf> <output folder> (--every <n> | --ranges <ranges> | --at-bookmarks)";
    if (arguments.size() != 4 && !(arguments.size() == 3 && arguments[2] == "--at-bookmarks"))
    {
        return usage_error(usage);
    }

    const std::filesystem::path input  = path_from_utf8(arguments[0]);
    const std::filesystem::path folder = path_from_utf8(arguments[1]);
    Document                    document;
    document.add_file(input);
    const std::size_t page_count = document.pages().size();

    std::vector<std::vector<std::size_t>> groups;
    std::vector<std::string>              titles; // with --at-bookmarks
    if (arguments[2] == "--at-bookmarks")
    {
        for (PagePart& part :
             parts_at_bookmarks(top_bookmarks(document.sources(), document.pages()), page_count, to_utf8(input.stem())))
        {
            titles.push_back(std::move(part.title));
            groups.push_back(std::move(part.pages));
        }
    }
    else if (arguments[2] == "--every")
    {
        std::size_t        every = 0;
        const std::string& text  = arguments[3];
        if (!parse_number(text, every) || every == 0)
        {
            return usage_error(usage);
        }
        for (std::size_t first = 0; first < page_count; first += every)
        {
            groups.emplace_back();
            for (std::size_t page = first; page < std::min(first + every, page_count); ++page)
            {
                groups.back().push_back(page);
            }
        }
    }
    else if (arguments[2] == "--ranges")
    {
        groups = parse_page_groups(arguments[3], page_count);
    }
    else
    {
        return usage_error(usage);
    }

    std::filesystem::create_directories(folder);
    const std::size_t                  digits = std::to_string(groups.size()).size();
    std::vector<std::filesystem::path> outputs;
    for (std::size_t part = 0; part < groups.size(); ++part)
    {
        outputs.push_back(
            folder / path_from_utf8(titles.empty()
                                        ? std::format("{}_part{:0{}}.pdf", to_utf8(input.stem()), part + 1, digits)
                                        : std::format("{:0{}} {}.pdf", part + 1, digits, file_name_part(titles[part]))));
        // Every part reads the input again, which would be gone after the part replacing it
        std::error_code error;
        if (std::filesystem::equivalent(outputs.back(), input, error))
        {
            throw std::runtime_error(std::format("{} would replace the input", to_utf8(outputs.back())));
        }
    }
    for (std::size_t part = 0; part < groups.size(); ++part)
    {
        std::vector<PageRef> selected;
        for (std::size_t index : groups[part])
        {
            selected.push_back(document.pages()[index]);
        }
        assemble(document.sources(), selected, outputs[part], nullptr, {}, g_writing);
        std::println("Wrote {} pages to {}", selected.size(), to_utf8(outputs[part]));
    }
    return 0;
}

// Splits "--name value" options off the positional arguments
struct Options
{
    std::vector<std::string>           positional;
    std::map<std::string, std::string> named;

    [[nodiscard]] int number(const std::string& name, int fallback) const
    {
        const auto it = named.find(name);
        if (it == named.end())
        {
            return fallback;
        }
        int value = 0;
        if (!parse_number(it->second, value) || value <= 0)
        {
            throw std::invalid_argument(std::format("--{} takes a positive number, not '{}'", name, it->second));
        }
        return value;
    }
};

Options parse_options(std::span<const std::string> arguments)
{
    Options options;
    for (std::size_t i = 0; i < arguments.size(); ++i)
    {
        if (arguments[i] == "--gray" || arguments[i] == "--bw" || arguments[i] == "--mrc" ||
            arguments[i] == "--keep-jpegs" || arguments[i] == "--backs-in-order")
        {
            options.named[arguments[i].substr(2)] = "1";
        }
        else if (arguments[i].starts_with("--"))
        {
            if (i + 1 >= arguments.size())
            {
                throw std::invalid_argument(std::format("{} needs a value", arguments[i]));
            }
            options.named[arguments[i].substr(2)] = arguments[i + 1];
            ++i;
        }
        else
        {
            options.positional.push_back(arguments[i]);
        }
    }
    return options;
}

std::vector<int> selected_pages(const Options& options, const PdfiumDocument& document)
{
    std::vector<int> pages;
    if (const auto it = options.named.find("pages"); it != options.named.end())
    {
        for (std::size_t index : parse_page_ranges(it->second, static_cast<std::size_t>(document.page_count())))
        {
            pages.push_back(static_cast<int>(index));
        }
    }
    else
    {
        for (int i = 0; i < document.page_count(); ++i)
        {
            pages.push_back(i);
        }
    }
    return pages;
}

int interleave(std::span<const std::string> arguments)
{
    const Options options = parse_options(arguments);
    if (options.positional.size() != 2 && options.positional.size() != 3)
    {
        return usage_error("interleave <scan.pdf> [<backs.pdf>] <output.pdf> [--backs-in-order]");
    }

    // One file: the fronts, then the backs. Two: the fronts in the first, the backs in the second.
    Document document;
    document.add_file(path_from_utf8(options.positional[0]));
    const std::size_t fronts = document.pages().size();
    if (options.positional.size() == 3)
    {
        document.add_file(path_from_utf8(options.positional[1]));
        const std::size_t backs = document.pages().size() - fronts;
        if (backs != fronts && backs + 1 != fronts)
        {
            throw std::invalid_argument(
                std::format("{} has {} pages, so the backs need {} or {}, not {}",
                            options.positional[0],
                            fronts,
                            fronts,
                            fronts - 1,
                            backs));
        }
    }

    std::vector<PageRef> ordered;
    for (std::size_t position : interleave_order(document.pages().size(), !options.named.contains("backs-in-order")))
    {
        ordered.push_back(document.pages()[position]);
    }
    document.pages() = std::move(ordered);
    assemble(document, path_from_utf8(options.positional.back()), nullptr, g_writing);
    std::println("Wrote {} pages to {}", document.pages().size(), options.positional.back());
    return 0;
}

// Every page without --pages. Sorted and each page once, a page named twice would count twice.
std::vector<std::size_t> pages_option(const Options& options, std::size_t page_count)
{
    std::vector<std::size_t> pages;
    if (const auto it = options.named.find("pages"); it != options.named.end())
    {
        pages = parse_page_ranges(it->second, page_count);
    }
    else
    {
        for (std::size_t i = 0; i < page_count; ++i)
        {
            pages.push_back(i);
        }
    }
    std::ranges::sort(pages);
    const auto repeated = std::ranges::unique(pages);
    pages.erase(repeated.begin(), repeated.end());
    return pages;
}

int straighten(std::span<const std::string> arguments)
{
    const Options options = parse_options(arguments);
    if (options.positional.size() != 2)
    {
        return usage_error("straighten <input> <output.pdf> [--pages <ranges>]");
    }

    Document document;
    document.add_file(path_from_utf8(options.positional[0]));
    const Source& source = document.sources().front();

    const PdfiumLibrary                 pdfium;
    std::optional<const PdfiumDocument> pdf;
    if (source.kind == Source::Kind::Pdf)
    {
        pdf.emplace(source.path);
    }

    const std::vector<std::size_t> pages = pages_option(options, document.pages().size());

    std::size_t straightened = 0;
    std::size_t trimmed      = 0;
    for (std::size_t position : pages)
    {
        PageRef& page = document.pages()[position];
        page.adjust   = find_page_adjust(source, page.index, pdf ? &*pdf : nullptr);
        straightened += page.adjust.angle != 0.0 ? 1 : 0;
        trimmed += page.adjust.left + page.adjust.top + page.adjust.right + page.adjust.bottom > 0.0 ? 1 : 0;
    }
    // An open file can't be replaced, and the output may be the input
    pdf.reset();
    assemble(document, path_from_utf8(options.positional[1]), nullptr, g_writing);
    std::println("Straightened {} and trimmed the edges of {} of {} pages, wrote {}",
                 straightened,
                 trimmed,
                 pages.size(),
                 options.positional[1]);
    return 0;
}

int remove_blank(std::span<const std::string> arguments)
{
    const Options options = parse_options(arguments);
    if (options.positional.size() != 2)
    {
        return usage_error("remove-blank <input> <output.pdf> [--pages <ranges>]");
    }

    Document document;
    document.add_file(path_from_utf8(options.positional[0]));
    const Source& source = document.sources().front();

    const PdfiumLibrary                 pdfium;
    std::optional<const PdfiumDocument> pdf;
    if (source.kind == Source::Kind::Pdf)
    {
        pdf.emplace(source.path);
    }

    const std::vector<std::size_t> pages = pages_option(options, document.pages().size());

    std::vector<std::size_t> blank;
    for (std::size_t position : pages)
    {
        if (is_blank_page(source, document.pages()[position], pdf ? &*pdf : nullptr))
        {
            blank.push_back(position);
        }
    }
    if (blank.size() == document.pages().size())
    {
        std::println("All {} pages are blank, {} isn't written", blank.size(), options.positional[1]);
        return 0;
    }
    std::string numbers;
    for (std::size_t position : blank)
    {
        numbers += std::format("{}{}", numbers.empty() ? "" : ", ", position + 1);
    }
    document.remove_pages(blank);
    // An open file can't be replaced, and the output may be the input
    pdf.reset();
    assemble(document, path_from_utf8(options.positional[1]), nullptr, g_writing);
    if (blank.empty())
    {
        std::println("No blank pages, wrote {}", options.positional[1]);
    }
    else
    {
        std::println("Removed {} blank pages ({}), wrote {}", blank.size(), numbers, options.positional[1]);
    }
    return 0;
}

int to_images(std::span<const std::string> arguments)
{
    constexpr std::string_view usage = "to-images <input.pdf> <folder> [--dpi 150] [--format png|jpg] [--quality 90] [--pages <ranges>]";
    const Options options = parse_options(arguments);
    if (options.positional.size() != 2)
    {
        return usage_error(usage);
    }

    ExportOptions export_options{.dpi     = static_cast<double>(options.number("dpi", 150)),
                                 .quality = options.number("quality", 90)};
    if (const auto it = options.named.find("format"); it != options.named.end())
    {
        if (it->second == "jpg" || it->second == "jpeg")
        {
            export_options.format = ImageFormat::Jpeg;
        }
        else if (it->second != "png")
        {
            return usage_error(usage);
        }
    }

    const std::filesystem::path input  = path_from_utf8(options.positional[0]);
    const std::filesystem::path folder = path_from_utf8(options.positional[1]);
    const PdfiumLibrary         pdfium;
    const PdfiumDocument        document(input);
    std::filesystem::create_directories(folder);

    const std::vector<int> pages  = selected_pages(options, document);
    const std::size_t      digits = std::to_string(document.page_count()).size();
    for (int index : pages)
    {
        const std::filesystem::path
            file = folder /
                   path_from_utf8(
                       std::format("{}_{:0{}}{}", to_utf8(input.stem()), index + 1, digits, extension(export_options.format)));
        export_page(document, index, 0, {}, export_options, file);
    }
    std::println("Wrote {} images to {}", pages.size(), options.positional[1]);
    return 0;
}

int extract(std::span<const std::string> arguments)
{
    const Options options = parse_options(arguments);
    if (options.positional.size() != 2)
    {
        return usage_error("extract-images <input.pdf> <folder> [--pages <ranges>]");
    }

    const std::filesystem::path              input = path_from_utf8(options.positional[0]);
    const PdfiumLibrary                      pdfium;
    const PdfiumDocument                     document(input);
    const std::vector<std::filesystem::path> files = extract_images(document,
                                                                    selected_pages(options, document),
                                                                    path_from_utf8(options.positional[1]),
                                                                    to_utf8(input.stem()));
    std::println("Extracted {} images to {}", files.size(), options.positional[1]);
    return 0;
}

int images(std::span<const std::string> arguments)
{
    if (arguments.size() != 1)
    {
        return usage_error("images <input.pdf>");
    }

    QPDF pdf;
    pdf.processFile(arguments[0].c_str());
    const std::vector<ImageUse> uses = analyze_images(pdf);
    std::println("{:>6} x {:<6} {:>6} {:>5} {:>4} {:<9} {:>10}", "Width", "Height", "DPI", "Color", "Bits", "Encoding", "Bytes");
    for (const ImageUse& use : uses)
    {
        std::println("{:>6} x {:<6} {:>6.0f} {:>5} {:>4} {:<9} {:>10}",
                     use.width,
                     use.height,
                     use.dpi,
                     use.components == 1   ? "gray"
                     : use.components == 3 ? "rgb"
                                           : "other",
                     use.bits,
                     use.filter,
                     use.bytes);
    }
    std::println("");
    std::println("{}", describe_preview(preview_compression(uses, CompressOptions{}), CompressOptions{}));
    std::println("(with the defaults of compress)");
    return 0;
}

int compress(std::span<const std::string> arguments)
{
    const Options options = parse_options(arguments);
    if (options.positional.size() != 2)
    {
        return usage_error(
            "compress <input.pdf> <output.pdf> [--dpi 150] [--quality 75] [--gray] [--bw] [--mrc] [--keep-jpegs]");
    }

    const CompressOptions compression{
        .target_dpi      = static_cast<double>(options.number("dpi", 150)),
        .jpeg_quality    = std::clamp(options.number("quality", 75), 1, 100),
        .grayscale       = options.named.contains("gray"),
        .bilevel         = options.named.contains("bw"),
        .mrc             = options.named.contains("mrc"),
        .recompress_jpeg = !options.named.contains("keep-jpegs"),
    };
    const std::filesystem::path input  = path_from_utf8(options.positional[0]);
    const std::filesystem::path output = path_from_utf8(options.positional[1]);
    const std::uintmax_t        before = std::filesystem::file_size(input);

    CompressPreview preview;
    {
        QPDF pdf;
        pdf.processFile(options.positional[0].c_str());
        preview = preview_compression(analyze_images(pdf), compression);
    }
    std::println("{}", describe_preview(preview, compression));
    // With --web or --no-metadata the file changes anyway
    if (preview.to_change() == 0 && !g_writing.linearize && !g_writing.remove_metadata)
    {
        std::println("Nothing to compress with these settings, {} isn't written", options.positional[1]);
        return 0;
    }

    Document document;
    document.add_file(input);
    const CompressStats stats = assemble(document, output, &compression, g_writing);

    const std::uintmax_t after = std::filesystem::file_size(output);
    std::println("Shrank {} of {} images", stats.images_changed, stats.images);
    std::println("{:.1f} MB -> {:.1f} MB ({:.0f} %)", before / 1e6, after / 1e6, before > 0 ? 100.0 * after / before : 100.0);
    return 0;
}

const std::vector<Command>& commands()
{
    static const std::vector<Command> list{
        {"help", "help", "Shows this help", [](std::span<const std::string>) { return print_help(); }},
        {"version", "version", "Shows the versions of PDFKram and its libraries", print_version},
        {"licenses",
         "licenses",
         "Shows the licenses of the third-party software in PDFKram",
         [](std::span<const std::string>)
         {
             std::print("{}", third_party_notices());
             return 0;
         }},
        {"info", "info <file.pdf>", "Shows the PDF version, page count and encryption of a file", print_info},
        {"merge", "merge <output.pdf> <input>...", "Writes all pages of the inputs (PDFs or images), one after the other", merge},
        {"from-images", "from-images <output.pdf> <image>...", "Turns images into pages, JPEGs as they are", merge},
        {"to-images",
         "to-images <input.pdf> <folder> [--dpi 150] [--format png|jpg] [--quality 90] [--pages <ranges>]",
         "Renders pages into image files",
         to_images},
        {"images", "images <input.pdf>", "Lists the images on the pages and what compress would do with them", images},
        {"compress",
         "compress <input.pdf> <output.pdf> [--dpi 150] [--quality 75] [--gray] [--bw] [--mrc] [--keep-jpegs]",
         "Scales images down to the resolution and re-encodes them as JPEG; --bw makes text scans black and white (JBIG2), "
         "--mrc splits color scans into sharp text (JBIG2) over a background at the resolution (JPEG), "
         "--keep-jpegs leaves JPEGs that don't need scaling alone",
         compress},
        {"extract-images",
         "extract-images <input.pdf> <folder> [--pages <ranges>]",
         "Writes the images embedded in the pages",
         extract},
        {"pages", "pages <input.pdf> <ranges> <output.pdf>", "Writes the given pages in the given order", pages},
        {"delete", "delete <input.pdf> <ranges> <output.pdf>", "Writes all pages except the given ones", delete_pages},
        {"rotate", "rotate <input.pdf> <degrees> <output.pdf> [ranges]", "Turns pages clockwise by 90, 180 or 270 degrees", rotate},
        {"split",
         "split <input.pdf> <folder> --every <n> | --ranges <ranges> | --at-bookmarks",
         "Writes groups of pages into separate files; --at-bookmarks starts one at each top-level bookmark, named after it",
         split},
        {"interleave",
         "interleave <scan.pdf> [<backs.pdf>] <output.pdf> [--backs-in-order]",
         "Puts a double-sided scan made one side at a time in order: the fronts first, then the backs last page first",
         interleave},
        {"straighten",
         "straighten <input> <output.pdf> [--pages <ranges>]",
         "Straightens skewed scans and trims dark scanner edges, without encoding anything again",
         straighten},
        {"remove-blank",
         "remove-blank <input> <output.pdf> [--pages <ranges>]",
         "Leaves out the pages that show next to nothing, like the empty backs of a double-sided scan",
         remove_blank},
    };
    return list;
}

int print_help()
{
    std::println("PDFKram {}: organize, convert and compress PDFs", version());
    std::println("");
    std::println("Without arguments, or with only files, PDFKram opens its window.");
    std::println("");
    std::println("Commands:");
    for (const Command& command : commands())
    {
        std::println("  {}\n      {}", command.usage, command.summary);
    }
    std::println("");
    std::println("Ranges are page numbers from 1, like 1-3,7,10- (z is the last page, 5-1 goes backwards).");
    std::println("Every command that writes a PDF takes --web for fast web view and --no-metadata to leave out the document");
    std::println("information and other metadata.");
    return 0;
}

const Command* find_command(std::string_view name)
{
    for (const Command& command : commands())
    {
        if (command.name == name)
        {
            return &command;
        }
    }
    if (name == "--help" || name == "-h" || name == "/?")
    {
        return &commands()[0];
    }
    if (name == "--version")
    {
        return &commands()[1];
    }
    return nullptr;
}

} // namespace

bool wants_cli(const std::vector<std::string>& args)
{
    if (args.size() < 2)
    {
        return false;
    }
    if (find_command(args[1]))
    {
        return true;
    }

    // Files go to the UI even when they're missing, started from Explorer there's no console to
    // report that. A word without a dot or a path separator can only be a mistyped command.
    const std::string& first = args[1];
    if (first.starts_with('-'))
    {
        return true;
    }
    std::error_code error;
    return !std::filesystem::exists(path_from_utf8(first), error) && first.find_first_of("./\\:") == std::string::npos;
}

int run(const std::vector<std::string>& args)
{
    const Command* command = args.size() > 1 ? find_command(args[1]) : nullptr;
    if (!command)
    {
        std::println(stderr,
                     "Unknown command '{}'. Run 'pdfkram help' for the list of commands.",
                     args.size() > 1 ? args[1] : "");
        return 2;
    }

    std::vector<std::string> arguments(args.begin() + 2, args.end());
    g_writing.linearize       = std::erase(arguments, "--web") > 0;
    g_writing.remove_metadata = std::erase(arguments, "--no-metadata") > 0;
    try
    {
        return command->run(arguments);
    } catch (const std::exception& error)
    {
        std::println(stderr, "Error: {}", error.what());
        return 1;
    }
}

} // namespace pdfkram::cli
