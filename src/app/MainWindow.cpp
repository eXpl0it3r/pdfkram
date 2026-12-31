#include "app/MainWindow.hpp"

#include "app/LibraryText.hpp"

#include "Notices.hpp"
#include "core/Assembler.hpp"
#include "core/Extractor.hpp"
#include "core/ImageCodec.hpp"
#include "core/Language.hpp"
#include "core/PageRanges.hpp"
#include "core/Straighten.hpp"
#include "core/Utf8.hpp"
#include "core/Version.hpp"

#define NOMINMAX
#include <Windows.h>

import std;

namespace pdfkram::app
{

namespace
{

constexpr double      MinTileSize = 64.0; // DIPs
constexpr double      MaxTileSize = 512.0;
constexpr double      ZoomStep    = 1.25;
constexpr int         ViewEdge    = 2400; // pixels of a viewed page's longer edge at zoom 1
constexpr int         MaxViewEdge = 9600;
constexpr float       MinViewZoom = 0.25f;
constexpr float       MaxViewZoom = 8.0f;
constexpr std::size_t MaxUndo     = 100;

bool same_pages(const PageList& a, const PageList& b)
{
    return std::ranges::equal(a, b, [](const PageItem& x, const PageItem& y) { return x.id == y.id && x.ref == y.ref; });
}
constexpr const char* AppName = "PDFKram";
// In points, for a blank page with no page to take the size from
constexpr std::pair<double, double> A4{595.0, 842.0};

std::vector<ui::FileType> pdf_types()
{
    return {ui::FileType{.name = tr("PDF documents"), .extensions = {".pdf"}}};
}

std::vector<ui::FileType> image_types()
{
    return {ui::FileType{.name       = tr("Images"),
                         .extensions = {".jpg", ".jpeg", ".png", ".tif", ".tiff", ".bmp", ".gif", ".webp"}}};
}

std::vector<ui::FileType> open_types()
{
    return {
        ui::FileType{.name       = tr("PDFs and images"),
                     .extensions = {".pdf", ".jpg", ".jpeg", ".png", ".tif", ".tiff", ".bmp", ".gif", ".webp"}},
        ui::FileType{.name = tr("PDF documents"), .extensions = {".pdf"}},
        ui::FileType{.name = tr("All files"), .extensions = {"*"}},
    };
}

ui::Bitmap to_bitmap(const Image& image)
{
    ui::Bitmap bitmap{image.width, image.height};
    std::memcpy(bitmap.bytes().data(), image.rgba.data(), image.rgba.size());
    return bitmap;
}

// From Explorer, not pages dragged within the grid
bool outside_files(const ui::DataPackage& data);

std::size_t usable_files(const ui::DataPackage& data)
{
    return static_cast<std::size_t>(
        std::ranges::count_if(data.files,
                              [](const std::filesystem::path& file)
                              {
                                  std::wstring extension = file.extension().wstring();
                                  std::ranges::transform(extension, extension.begin(), std::towlower);
                                  return extension == L".pdf" || Document::is_image_file(file);
                              }));
}

bool outside_files(const ui::DataPackage& data)
{
    return data.source == nullptr && usable_files(data) > 0;
}

std::string drop_caption(const ui::DataPackage& data, bool insert)
{
    const std::size_t count = usable_files(data);
    return insert ? trn(count, "Insert {} file", "Insert {} files") : trn(count, "Add {} file", "Add {} files");
}

void use_language(Language language)
{
    set_language(language);
    apply_library_text(language);
}

std::optional<float> to_dips(double size)
{
    return static_cast<float>(size);
}

// A blank page of `source` as large as its longer edge is `edge` pixels, turned by `rotation`
Image blank_image(const Source& source, int rotation, int edge)
{
    const double scale = edge / std::max(source.width, source.height);
    Image        image{.width  = std::max(1, static_cast<int>(std::lround(source.width * scale))),
                       .height = std::max(1, static_cast<int>(std::lround(source.height * scale)))};
    if (rotation == 90 || rotation == 270)
    {
        std::swap(image.width, image.height);
    }
    image.rgba.assign(static_cast<std::size_t>(image.width) * image.height * 4, 0xFF);
    return image;
}

// A page as it shows: straightened, trimmed and turned, its longer edge `edge` pixels
ui::Bitmap render_bitmap(RenderThread::Context& context, const Source& source, const PageRef& ref, int edge)
{
    if (source.kind == Source::Kind::Blank)
    {
        return to_bitmap(blank_image(source, ref.rotation, edge));
    }
    if (source.kind == Source::Kind::Image)
    {
        return to_bitmap(
            rotate_image(adjust_image(decode_thumbnail(source.path, ref.index, edge), ref.adjust), ref.rotation));
    }
    ui::Bitmap bitmap;
    render_page_bgra(
        context.document(source.path, source.password),
        ref.index,
        ref.rotation,
        {.max_edge = edge},
        [&](int width, int height)
        {
            bitmap = ui::Bitmap{width, height, ui::PixelFormat::Bgra8Premultiplied};
            return bitmap.bytes();
        },
        ref.adjust);
    return bitmap;
}

std::string size_text(std::uintmax_t bytes)
{
    return bytes < 1'000'000 ? trf("{} KB", (bytes + 500) / 1000) : trf("{:.1Lf} MB", bytes / 1e6);
}

std::string error_text(const std::exception& error)
{
    return error.what();
}

// Page numbers for people: positions 1, 4, 5 and 6 (counting from 0) are "2, 5–7"
std::string page_numbers(std::vector<std::size_t> positions)
{
    std::ranges::sort(positions);
    std::vector<std::string> runs;
    for (std::size_t i = 0; i < positions.size();)
    {
        std::size_t end = i;
        while (end + 1 < positions.size() && positions[end + 1] == positions[end] + 1)
        {
            ++end;
        }
        runs.push_back(end == i ? std::format("{}", positions[i] + 1)
                                : std::format("{}–{}", positions[i] + 1, positions[end] + 1));
        i = end + 1;
    }
    if (runs.size() < 2)
    {
        return runs.empty() ? std::string{} : runs.front();
    }
    std::string head;
    for (std::size_t i = 0; i + 1 < runs.size(); ++i)
    {
        head += (i == 0 ? "" : ", ") + runs[i];
    }
    return trf("{} and {}", head, runs.back());
}

std::string compression_text(const CompressOptions& options)
{
    if (options.bilevel)
    {
        return trf("Images get compressed when saving: black and white, at least {:.0f} DPI",
                   std::max(options.target_dpi, 300.0));
    }
    if (options.mrc)
    {
        return trf("Images get compressed when saving: scans with sharp text over a background of at most {:.0f} DPI, JPEG quality {}",
                   options.target_dpi,
                   options.jpeg_quality);
    }
    return options.grayscale
               ? trf("Images get compressed when saving: gray, at most {:.0f} DPI, JPEG quality {}",
                     options.target_dpi,
                     options.jpeg_quality)
               : trf("Images get compressed when saving: at most {:.0f} DPI, JPEG quality {}",
                     options.target_dpi,
                     options.jpeg_quality);
}

ui::Spec tile_mark(ui::IconSource glyph, std::string text)
{
    return ui::Border{
        .background    = ui::theme_colors::Accent,
        .corner_radius = 4.0f,
        .padding       = ui::Thickness{3.0f},
        .tool_tip      = std::move(text),
        .content = ui::Icon{.source = std::move(glyph), .size = 12.0f, .foreground = ui::theme_colors::TextOnAccent},
    };
}

std::string adjust_text(const PageAdjust& adjust)
{
    std::string text;
    if (adjust.angle > 0.0)
    {
        text = trf("Turned {:.1Lf}° clockwise to straighten it", adjust.angle);
    }
    else if (adjust.angle < 0.0)
    {
        text = trf("Turned {:.1Lf}° counter-clockwise to straighten it", -adjust.angle);
    }
    if (adjust.left + adjust.top + adjust.right + adjust.bottom > 0.0)
    {
        text += (text.empty() ? "" : "\n") + tr("Scanner edges trimmed");
    }
    return text;
}

// A copy of `file` in the temp folder, to keep its pages while a save replaces the file
std::filesystem::path copy_source(const std::filesystem::path& file)
{
    static std::atomic<int> counter{0};
    std::filesystem::path   name = std::format("pdfkram_{}_{}_",
                                               std::chrono::steady_clock::now().time_since_epoch().count(),
                                               ++counter);
    name += file.filename();
    const std::filesystem::path copy = std::filesystem::temp_directory_path() / name;
    std::filesystem::copy_file(file, copy);
    return copy;
}

void remove_files(const std::vector<std::filesystem::path>& files)
{
    for (const std::filesystem::path& file : files)
    {
        std::error_code ignored;
        std::filesystem::remove(file, ignored);
    }
}

// Windows started from the jump list share the settings file, so the change goes onto what's on disk now
template <typename Change>
void change_settings(Settings& mine, Change change)
{
    change(mine);
    Settings saved = load_settings();
    change(saved);
    save_settings(saved);
}

} // namespace

/// The compress dialog's look at one page as it is and compressed, shared with the jobs making it
struct ComparePreview
{
    ui::Property<ui::ImageSource> before;
    ui::Property<ui::ImageSource> after;
    ui::Property<std::string>     caption;
    std::atomic<std::uint64_t>    generation{0}; ///< Counts requests, so a job for an old one stops
    std::size_t                   position = 0;
};

MainWindow::MainWindow(const std::vector<std::filesystem::path>& files, StartTask task) :
    m_window{{.title = AppName,
              .size  = {1100, 760},
              // Saving and the other long tasks show on the taskbar button too
              .taskbar_progress = ui::bind(
                  [](bool busy, const std::optional<double>& percent)
                  {
                      if (!busy)
                      {
                          return ui::TaskbarProgress{};
                      }
                      if (percent)
                      {
                          return ui::TaskbarProgress{ui::TaskbarProgressState::Normal, *percent / 100.0};
                      }
                      return ui::TaskbarProgress{ui::TaskbarProgressState::Indeterminate, 0.0};
                  },
                  m_busy,
                  m_progress)}},
    m_settings(load_settings())
{
    use_language(m_settings.language.value_or(system_language()));
    m_tile_size       = std::clamp(m_settings.tile_size, MinTileSize, MaxTileSize);
    m_fast_web        = m_settings.writing.linearize;
    m_remove_metadata = m_settings.writing.remove_metadata;
    m_window.set_content(build_content());
    set_up_taskbar();
    add_files(files);
    reset_history();

    // All changes within one turn of the message loop become one undo step, drags in the grid included
    m_pages_changed = m_pages.observe(
        [this](const ui::CollectionChange&)
        {
            if (m_restoring || m_settle_pending)
            {
                return;
            }
            m_settle_pending = true;
            m_window.ref().post([this] { settle(); });
        });
    m_window.on_closing([this](const ui::WindowClosingArgs&) { return closing(); });
    // On a screen with more pixels per DIP the thumbnails need more pixels to stay sharp
    m_scale_changed = ui::observe([this](float) { set_tile_size(m_tile_size.get()); }, m_window.scale());
    // Pickers need the window on screen, so the task waits for the message loop
    if (task != StartTask::None)
    {
        m_window.ref().post([this, task] { start(task); });
    }
}

void MainWindow::start(StartTask task)
{
    switch (task)
    {
        case StartTask::None:
            break;
        case StartTask::Open:
            open_files();
            break;
        case StartTask::Compress:
            if (const std::optional<std::filesystem::path>
                    file = ui::pick_file(m_window, {.title = tr("Choose the PDF to compress"), .file_types = pdf_types()}))
            {
                new_document({*file});
                compress_as();
            }
            break;
        case StartTask::ImagesToPdf:
            if (std::vector<std::filesystem::path>
                    images = ui::pick_files(m_window, {.title = tr("Choose the images"), .file_types = image_types()});
                !images.empty())
            {
                add_files(images);
                save_as(all_page_refs(), true);
            }
            break;
    }
}

void MainWindow::set_up_taskbar()
{
    // A right-click on the taskbar button starts a new window with one of these
    ui::set_jump_list({
        ui::JumpTask{.title = tr("Open PDFs or images…"), .arguments = "--open"},
        ui::JumpTask{.title       = tr("Compress a PDF…"),
                     .arguments   = "--compress",
                     .description = tr("Makes the images in a PDF smaller")},
        ui::JumpTask{.title       = tr("Turn images into a PDF…"),
                     .arguments   = "--images-to-pdf",
                     .description = tr("Puts each image on a page of its own")},
    });

    // Under the preview when the pointer rests on the taskbar button

    std::vector<ui::ThumbnailButton> buttons;
    buttons.push_back(
        ui::ThumbnailButton{.icon     = ui::WindowIcon{.glyph = ui::IconGlyph{0xE710}},
                            .tool_tip = tr("Add PDFs or images"),
                            .on_click = [this]
                            {
                                add_files(ui::pick_files(m_window,
                                                         {.title = tr("Add PDFs or images"), .file_types = open_types()}));
                            }});
    buttons.push_back(ui::ThumbnailButton{.icon     = ui::WindowIcon{.glyph = ui::IconGlyph{0xE74E}},
                                          .tool_tip = tr("Save as PDF"),
                                          .on_click = [this] { save_as(all_page_refs(), true); }});
    buttons.push_back(ui::ThumbnailButton{.icon     = ui::WindowIcon{.glyph = ui::IconGlyph{0xE73F}},
                                          .tool_tip = tr("Compress and save as…"),
                                          .on_click = [this] { compress_as(); }});
    m_window.set_thumbnail_buttons(std::move(buttons));
}

MainWindow::~MainWindow()
{
    // The copies are open on the render thread, which closes them before they go
    if (!m_source_copies.empty())
    {
        m_renderer.drop_droppable();
        m_renderer
            .run_first(
                [copies = m_source_copies](RenderThread::Context& context)
                {
                    context.close_all();
                    remove_files(copies);
                })
            .wait();
    }
}

int MainWindow::run()
{
    const int result = ui::run(m_window);
    change_settings(m_settings, [size = m_tile_size.get()](Settings& settings) { settings.tile_size = size; });
    return result;
}

ui::Spec MainWindow::build_content()
{
    const auto menu_button =
        [](std::string                text,
           ui::IconSource             icon,
           std::vector<ui::MenuItem>  items,
           ui::CommandBarTextPosition text_position = ui::CommandBarTextPosition::Default) -> ui::Spec
    {
        return ui::MenuFlyout{.items               = std::move(items),
                              .placement_alignment = ui::PopupPlacementAlignment::Leading,
                              .anchor              = ui::AppBarButton{.text          = std::move(text),
                                                                      .icon          = std::move(icon),
                                                                      .text_position = text_position}};
    };
    const auto has_selection = [](const std::vector<std::size_t>& selected) { return !selected.empty(); };
    // For buttons whose icon says it all, the text shows in the tooltip
    constexpr auto icon_only = ui::CommandBarTextPosition::Collapsed;

    // A new button goes into its group: files, history, pages, scans, or the overflow when it's rarely used
    ui::Spec commands = ui::CommandBar{
        .default_text_position = ui::CommandBarDefaultTextPosition::Right,
        .primary =
            {
                ui::AppBarButton{.text = tr("Open"), .icon = ui::Symbol::OpenFile, .shortcut = ui::KeyCombo{ui::Key::O, ui::Ctrl},
                                 .on_click = [this] { open_files(); }},
                menu_button(tr("Add"), ui::Symbol::Add,
                            {
                                ui::MenuItem{.text = tr("PDFs…"), .shortcut = ui::KeyCombo{ui::Key::I, ui::Ctrl},
                                             .on_click = [this] {
                                                 add_files(ui::pick_files(m_window, {.title = tr("Add PDFs"), .file_types = pdf_types()}));
                                             }},
                                ui::MenuItem{.text = tr("Images…"),
                                             .on_click = [this] {
                                                 add_files(ui::pick_files(m_window, {.title = tr("Add images"), .file_types = image_types()}));
                                             }},
                                ui::MenuItem{.text = tr("Blank page"), .on_click = [this] { add_blank(); }},
                            }),
                menu_button(tr("Save"), ui::Symbol::Save,
                            {
                                ui::MenuItem{.text = tr("Save as PDF…"), .icon = ui::Symbol::Save,
                                             .shortcut = ui::KeyCombo{ui::Key::S, ui::Ctrl}, .on_click = [this] { save_as(all_page_refs(), true); }},
                                ui::MenuItem{.text = tr("Save selected pages as PDF…"), .enabled = ui::bind(m_selection, has_selection),
                                             .on_click = [this] { save_as(page_refs(targets())); }},
                                ui::MenuItem{.text = tr("Compress and save as…"), .on_click = [this] { compress_as(); }},
                                ui::MenuItem{.text = tr("Split into separate files…"), .on_click = [this] { split(); }},
                                ui::MenuItem::separator(),
                                ui::MenuItem::toggle(tr("Fast web view"), ui::bind(m_fast_web),
                                                     [this](bool on) {
                                                         change_settings(m_settings, [on](Settings& settings) { settings.writing.linearize = on; });
                                                     }),
                                ui::MenuItem::toggle(tr("Leave out metadata"), ui::bind(m_remove_metadata),
                                                     [this](bool on) {
                                                         change_settings(m_settings,
                                                                         [on](Settings& settings) { settings.writing.remove_metadata = on; });
                                                     }),
                            },
                            icon_only),
                menu_button(tr("Export"), ui::Symbol::Pictures,
                            {
                                ui::MenuItem{.text = tr("Pages as images…"), .on_click = [this] { export_images(); }},
                                ui::MenuItem{.text = tr("Embedded images…"), .on_click = [this] { extract_embedded(); }},
                            }),
                ui::AppBarSeparator{},
                ui::AppBarButton{.text = tr("Undo"), .icon = ui::Symbol::Undo, .text_position = icon_only,
                                 .shortcut = ui::KeyCombo{ui::Key::Z, ui::Ctrl}, .enabled = ui::bind(m_can_undo), .on_click = [this] { undo(); }},
                ui::AppBarButton{.text = tr("Redo"), .icon = ui::Symbol::Redo, .text_position = icon_only,
                                 .shortcut = ui::KeyCombo{ui::Key::Y, ui::Ctrl}, .enabled = ui::bind(m_can_redo), .on_click = [this] { redo(); }},
                ui::AppBarSeparator{},
                ui::AppBarButton{.text = tr("Rotate left"), .icon = ui::IconGlyph{0xE7AD}, .text_position = icon_only,
                                 .shortcut = ui::KeyCombo{ui::Key::L, ui::Ctrl}, .enabled = ui::bind(m_selection, has_selection),
                                 .on_click = [this] { rotate(targets(), -90); }},
                ui::AppBarButton{.text = tr("Rotate right"), .icon = ui::Symbol::Rotate, .text_position = icon_only,
                                 .shortcut = ui::KeyCombo{ui::Key::R, ui::Ctrl}, .enabled = ui::bind(m_selection, has_selection),
                                 .on_click = [this] { rotate(targets(), 90); }},
                ui::AppBarButton{.text = tr("Delete"), .icon = ui::Symbol::Delete, .text_position = icon_only,
                                 .shortcut = ui::KeyCombo{ui::Key::Delete}, .enabled = ui::bind(m_selection, has_selection),
                                 .on_click = [this] { remove(targets()); }},
                ui::AppBarButton{.text = tr("Compress"), .icon = ui::IconGlyph{0xE73F}, .on_click = [this] { compress(); }},
                ui::AppBarSeparator{},
                menu_button(tr("Scans"), ui::Symbol::Scan,
                            {
                                ui::MenuItem{.text = tr("Straighten and crop"), .on_click = [this] { straighten(); }},
                                ui::MenuItem{.text = tr("Find blank pages"), .on_click = [this] { find_blank(); }},
                                ui::MenuItem{.text = tr("Interleave fronts and backs…"), .on_click = [this] { interleave(); }},
                            }),
            },
        .secondary =
            {
                ui::AppBarButton{.text = tr("Larger thumbnails"), .icon = ui::Symbol::ZoomIn, .shortcut = ui::KeyCombo{ui::Key::Add, ui::Ctrl},
                                 .on_click = [this] { set_tile_size(m_tile_size.get() * ZoomStep); }},
                ui::AppBarButton{.text = tr("Smaller thumbnails"), .icon = ui::Symbol::ZoomOut,
                                 .shortcut = ui::KeyCombo{ui::Key::Subtract, ui::Ctrl},
                                 .on_click = [this] { set_tile_size(m_tile_size.get() / ZoomStep); }},
                ui::AppBarSeparator{},
                ui::AppBarButton{.text = tr("Copy as image"), .icon = ui::IconGlyph{0xE8B9}, .shortcut = ui::KeyCombo{ui::Key::C, ui::Ctrl},
                                 .enabled = ui::bind(m_selection, has_selection),
                                 .on_click = [this] {
                                     if (const std::vector<std::size_t> selected = targets(); !selected.empty()){
                                         copy_image(std::ranges::min(selected));
}
                                 }},
                ui::AppBarButton{.text = tr("Duplicate"), .icon = ui::Symbol::Copy, .shortcut = ui::KeyCombo{ui::Key::D, ui::Ctrl},
                                 .enabled = ui::bind(m_selection, has_selection), .on_click = [this] { duplicate(targets()); }},
                ui::AppBarButton{.text = tr("Remove all pages"), .on_click = [this] { remove_all(); }},
                ui::AppBarSeparator{},
                ui::AppBarButton{.text = trf("About {}", AppName), .icon = ui::Symbol::Help, .on_click = [this] { about(); }},
            },
    };

    ui::Spec grid = ui::TileView<PageItem>{
        .items                = m_pages,
        .selected_indices     = ui::bind(m_selection),
        .selection_mode       = ui::SelectionMode::Multiple,
        .item_invoked_enabled = true,
        .can_drag_items       = true,
        .can_reorder_items    = true,
        .allow_drop           = true,
        .margin               = ui::Edges{.left = 12.0f, .top = 8.0f, .right = 12.0f, .bottom = 8.0f},
        // Hidden under the page view, so its focus frame doesn't draw over it
        .visible = ui::bind(m_viewing, [](bool viewing) { return !viewing; }),
        .on_item_invoked =
            [this](const PageItem& item)
        {
            for (std::size_t i = 0; i < m_pages.size(); ++i)
            {
                if (m_pages[i].id == item.id)
                {
                    open_view(i);
                }
            }
        },
        .on_wheel =
            [this](const ui::PointerEvent& e)
        {
            if (!e.modifiers.ctrl || e.horizontal_wheel || e.wheel_delta == 0.0f)
            {
                return ui::NotHandled;
            }
            set_tile_size(e.wheel_delta < 0.0f ? m_tile_size.get() * ZoomStep : m_tile_size.get() / ZoomStep); // negative is a turn up
            return ui::Handled;
        },
        .control           = m_grid,
        .item              = [this](PageItem& item) { return build_tile(item); },
        .item_context_menu = [this](const PageItem& item) { return tile_menu(item); },
    };

    ui::Spec empty = ui::VerticalStack{
        .spacing              = 8.0f,
        .horizontal_alignment = ui::Alignment::Center,
        .vertical_alignment   = ui::Alignment::Center,
        .visible              = ui::bind(m_pages.count(), [](std::size_t pages) { return pages == 0; }),
        .content =
            {
                ui::Text{.text = tr("Drop PDFs or images here"), .role = ui::TextRole::Subtitle},
                ui::Text{.text = tr("or use Open and Add above")},
            },
    };

    ui::Spec selecting = ui::CommandBar{
        .default_text_position = ui::CommandBarDefaultTextPosition::Right,
        .background            = ui::colors::Transparent,
        .primary =
            {
                ui::AppBarButton{.text     = tr("Select all"),
                                 .icon     = ui::IconGlyph{0xE8B3},
                                 .shortcut = ui::KeyCombo{ui::Key::A, ui::Ctrl},
                                 .enabled  = ui::bind([](const std::vector<std::size_t>& selected, std::size_t pages)
                                                      { return selected.size() < pages; },
                                                      m_selection,
                                                      m_pages.count()),
                                 .on_click = [this] { m_grid->select_all(); }},
                ui::AppBarButton{.text     = tr("Select none"),
                                 .icon     = ui::IconGlyph{0xE8E6},
                                 .shortcut = ui::KeyCombo{ui::Key::A, ui::Ctrl + ui::Shift},
                                 .enabled  = ui::bind(m_selection, has_selection),
                                 .on_click = [this] { m_grid->deselect_all(); }},
            },
    };
    ui::Spec selection_row = ui::Grid{
        .columns = {ui::GridLength::fraction(), ui::GridLength::auto_()},
        .margin  = ui::Edges{.left = 16.0f, .right = 4.0f},
        // Nothing to select without pages, and the page view has its own bar
        .visible = ui::bind([](std::size_t pages, bool viewing) { return pages > 0 && !viewing; }, m_pages.count(), m_viewing),
        .content =
            {
                ui::Cell{.column  = 0,
                         .content = ui::Text{.text = ui::bind(
                                                 [](const std::vector<std::size_t>& selected, std::size_t pages)
                                                 {
                                                     if (selected.empty())
                                                     {
                                                         return tr("No pages selected");
                                                     }
                                                     return trn(pages,
                                                                "{1} of {0} page selected",
                                                                "{1} of {0} pages selected",
                                                                selected.size());
                                                 },
                                                 m_selection,
                                                 m_pages.count()),
                                             .vertical_alignment = ui::Alignment::Center}},
                ui::Cell{.column = 1, .content = std::move(selecting)},
            },
    };

    ui::Spec zoom = ui::Slider{
        .value              = ui::bind(m_tile_size),
        .min                = MinTileSize,
        .max                = MaxTileSize,
        .width              = 140.0f,
        .vertical_alignment = ui::Alignment::Center,
        // Nothing to size without pages
        .visible          = ui::bind(m_pages.count(), [](std::size_t pages) { return pages > 0; }),
        .tool_tip         = tr("Thumbnail size"),
        .accessibility    = {.name = tr("Thumbnail size")},
        .on_value_changed = [this](double size) { set_tile_size(size); },
    };

    ui::Spec status = ui::Grid{
        .columns        = {ui::GridLength::fraction(), ui::GridLength::dip(160.0f), ui::GridLength::auto_()},
        .column_spacing = 24.0f,
        .padding        = ui::Edges{.left = 12.0f, .top = 4.0f, .right = 12.0f, .bottom = 6.0f},
        // As tall as with the slider, so the text doesn't move when it shows
        .min_height = 42.0f,
        .content =
            {
                ui::Cell{.column = 0, .content = ui::Text{.text = ui::bind(m_status)}},
                ui::Cell{.column  = 1,
                         .content = ui::ProgressBar{.value              = ui::bind(m_progress),
                                                    .vertical_alignment = ui::Alignment::Center,
                                                    .visible            = ui::bind(m_busy)}},
                ui::Cell{.column = 2, .content = std::move(zoom)},
            },
    };

    ui::Spec message = ui::InfoBar{
        .title    = ui::bind(m_message),
        .is_open  = ui::bind(m_message_open),
        .severity = ui::bind(m_message_severity),
        .margin   = ui::Edges{.left = 12.0f, .right = 12.0f},
        // The pages a message is about, when it names some
        .action_button_content = ui::Button{.text     = tr("Select them"),
                                            .visible  = ui::bind(m_message_pages,
                                                                 [](const std::vector<std::uint64_t>& ids)
                                                                 { return !ids.empty(); }),
                                            .on_click = [this] { select_pages(m_message_pages.get()); }},
    };

    ui::Spec view_bar = ui::CommandBar{
        .default_text_position = ui::CommandBarDefaultTextPosition::Right,
        .primary =
            {
                ui::AppBarButton{.text          = tr("Back to the pages"),
                                 .icon          = ui::Symbol::Back,
                                 .text_position = icon_only,
                                 .on_click      = [this] { close_view(); }},
                ui::AppBarSeparator{},
                ui::AppBarButton{.text          = tr("Previous page"),
                                 .icon          = ui::Symbol::Previous,
                                 .text_position = icon_only,
                                 .on_click      = [this] { step_view(-1); }},
                ui::AppBarButton{.text          = tr("Next page"),
                                 .icon          = ui::Symbol::Next,
                                 .text_position = icon_only,
                                 .on_click      = [this] { step_view(1); }},
                ui::AppBarSeparator{},
                ui::AppBarButton{.text          = tr("Zoom out"),
                                 .icon          = ui::Symbol::ZoomOut,
                                 .text_position = icon_only,
                                 .on_click = [this] { m_view_zoom = std::max(MinViewZoom, m_view_zoom.get() / 1.5f); }},
                ui::AppBarButton{.text          = tr("Zoom in"),
                                 .icon          = ui::Symbol::ZoomIn,
                                 .text_position = icon_only,
                                 .on_click = [this] { m_view_zoom = std::min(MaxViewZoom, m_view_zoom.get() * 1.5f); }},
                ui::AppBarButton{.text     = tr("Fit to window"),
                                 .icon     = ui::Symbol::FullScreen,
                                 .on_click = [this] { m_view_zoom = 1.0f; }},
            },
    };
    ui::Spec view_head = ui::Grid{
        .columns = {ui::GridLength::fraction(), ui::GridLength::auto_()},
        .content =
            {
                ui::Cell{.column  = 0,
                         .content = ui::Text{.text               = ui::bind(m_view_title),
                                             .role               = ui::TextRole::BodyStrong,
                                             .trimming           = ui::TextTrimming::CharacterEllipsis,
                                             .margin             = ui::Edges{.left = 16.0f},
                                             .vertical_alignment = ui::Alignment::Center}},
                ui::Cell{.column = 1, .content = std::move(view_bar)},
            },
    };
    ui::Spec view_page = ui::Scroll{
        .zoom_factor         = ui::bind(m_view_zoom),
        .min_zoom_factor     = MinViewZoom,
        .max_zoom_factor     = MaxViewZoom,
        .content_orientation = ui::ScrollContentOrientation::None,
        .zoom_mode           = ui::ScrollZoomMode::Enabled,
        .focusable           = true,
        .on_zoom_completed =
            [this](int)
        {
            // Zoomed in further than the render has pixels for
            const int needed = std::min(MaxViewEdge, static_cast<int>(std::ceil(ViewEdge * m_view_zoom.get())));
            if (needed > m_view_edge)
            {
                render_view(needed);
            }
        },
        .content = ui::Image{.source  = ui::bind(m_view_image),
                             .stretch = ui::Stretch::Uniform,
                             .margin  = ui::Edges{.left = 16.0f, .top = 8.0f, .right = 16.0f, .bottom = 16.0f}},
    };
    // The page comes first, so focus goes there when the view opens and the arrow keys reach it
    ui::Spec view = ui::Grid{
        .rows        = {ui::GridLength::auto_(), ui::GridLength::fraction()},
        .background  = ui::theme_colors::Background,
        .visible     = ui::bind(m_viewing),
        .on_key_down = [this](const ui::KeyEvent& e) { return view_key(e); },
        .on_wheel    = [this](const ui::PointerEvent& e) { return view_wheel(e); },
        .control     = m_view,
        .content =
            {
                ui::Cell{.row = 1, .content = std::move(view_page)},
                ui::Cell{.row = 0, .content = std::move(view_head)},
            },
    };

    std::unique_ptr<ui::Element> root =
        ui::Grid{
            .rows = {ui::GridLength::auto_(),
                     ui::GridLength::auto_(),
                     ui::GridLength::auto_(),
                     ui::GridLength::fraction(),
                     ui::GridLength::auto_()},
            .content =
                {
                    ui::Cell{.row = 0, .content = std::move(commands)},
                    ui::Cell{.row = 1, .content = std::move(message)},
                    ui::Cell{.row = 2, .content = std::move(selection_row)},
                    ui::Cell{.row = 3, .content = std::move(grid)},
                    ui::Cell{.row = 3, .content = std::move(empty)},
                    ui::Cell{.row = 3, .content = drop_band(true)},
                    ui::Cell{.row = 3, .content = drop_band(false)},
                    ui::Cell{.row = 3, .content = std::move(view)},
                    ui::Cell{.row = 4, .content = std::move(status)},
                },
        }
            .build();

    // Files from Explorer dropped on the grid go where the gap opens, anywhere else at the end
    m_grid->on_drag_over(
        [](const ui::DragEventArgs& e)
        {
            if (usable_files(e.data) == 0)
            {
                return ui::DragResponse{};
            }
            return ui::DragResponse{.operation = ui::DataPackageOperation::Copy, .caption = drop_caption(e.data, true)};
        });
    m_grid->on_drop([this](const ui::DragEventArgs& e)
                    { add_files(e.data.files, m_grid->insertion_index_at(e.position)); });

    root->set_allow_drop(true);
    root->on_drag_over(
        [](const ui::DragEventArgs& e)
        {
            if (usable_files(e.data) == 0)
            {
                return ui::DragResponse{};
            }
            return ui::DragResponse{.operation = ui::DataPackageOperation::Copy, .caption = drop_caption(e.data, false)};
        });
    root->on_drop([this](const ui::DragEventArgs& e) { add_files(e.data.files); });
    return root;
}

std::unique_ptr<ui::Element> MainWindow::drop_band(bool start)
{
    ui::Property<bool>&          hot = start ? m_start_band_hot : m_end_band_hot;
    std::unique_ptr<ui::Element> band =
        ui::Border{
            .background         = ui::bind(hot,
                                           [](bool over) -> ui::Paint
                                           {
                                       return over ? ui::theme_colors::Accent : ui::theme_colors::Accent.with_alpha(0.7f);
                                           }),
            .corner_radius      = 8.0f,
            .padding            = ui::Edges{.top = 14.0f, .bottom = 14.0f},
            .margin             = ui::Edges{.left = 12.0f, .top = 8.0f, .right = 12.0f, .bottom = 8.0f},
            .vertical_alignment = start ? ui::Alignment::Leading : ui::Alignment::Trailing,
            // While files come in from outside; with no pages yet, a drop anywhere adds them
            .visible = ui::bind(
                [this](bool dragging, std::size_t pages)
                {
                    const ui::DataPackage* data = m_window.external_drag_data();
                    return dragging && pages > 0 && data && outside_files(*data);
                },
                m_window.external_drag(),
                m_pages.count()),
            .content = ui::Text{.text                 = start ? tr("Drop here to put them at the start")
                                                              : tr("Drop here to put them at the end"),
                                .role                 = ui::TextRole::BodyStrong,
                                .foreground           = ui::theme_colors::TextOnAccent,
                                .horizontal_alignment = ui::Alignment::Center},
        }
            .build();

    band->set_allow_drop(true);
    band->on_drag_enter([&hot](const ui::DragEventArgs&) { hot = true; });
    band->on_drag_leave([&hot](const ui::DragEventArgs&) { hot = false; });
    band->on_drag_over(
        [start](const ui::DragEventArgs& e)
        {
            if (!outside_files(e.data))
            {
                return ui::DragResponse{};
            }
            const std::size_t count = usable_files(e.data);
            return ui::DragResponse{.operation = ui::DataPackageOperation::Copy,
                                    .caption = start ? trn(count, "Insert {} file at the start", "Insert {} files at the start")
                                                     : trn(count, "Add {} file at the end", "Add {} files at the end")};
        });
    band->on_drop(
        [this, start, &hot](const ui::DragEventArgs& e)
        {
            hot = false;
            add_files(e.data.files, start ? 0 : std::numeric_limits<std::size_t>::max());
        });
    return band;
}

ui::Spec MainWindow::build_tile(PageItem& item)
{
    request_thumbnail(item);

    std::string label = page_label(item);

    // Top left, the check box takes the top right
    ui::SpecList marks;
    if (!item.ref.adjust.empty())
    {
        marks.push_back(tile_mark(ui::Symbol::Crop, adjust_text(item.ref.adjust)));
    }
    if (item.ref.compression)
    {
        marks.push_back(tile_mark(ui::IconGlyph{0xE73F}, compression_text(*item.ref.compression)));
    }
    ui::Spec mark = ui::HorizontalStack{
        .spacing              = 4.0f,
        .horizontal_alignment = ui::Alignment::Leading,
        .vertical_alignment   = ui::Alignment::Leading,
        .content              = std::move(marks),
    };
    ui::Spec thumbnail = ui::Grid{
        .content =
            {
                ui::Cell{.content = ui::Image{.source = ui::bind(item.thumbnail->image,
                                                                 [keep = item.thumbnail](const ui::ImageSource& image)
                                                                 { return image; }),
                                              .width  = ui::bind(m_tile_size, to_dips),
                                              .height = ui::bind(m_tile_size, to_dips)}},
                ui::Cell{.content = std::move(mark)},
            },
    };

    return ui::VerticalStack{
        .spacing = 4.0f,
        .padding = ui::Thickness{6.0f},
        .content =
            {
                std::move(thumbnail),
                ui::Text{.text           = std::move(label),
                         .text_alignment = ui::TextAlignment::Center,
                         .trimming       = ui::TextTrimming::CharacterEllipsis,
                         .width          = ui::bind(m_tile_size, to_dips)},
            },
    };
}

std::vector<ui::MenuItem> MainWindow::tile_menu(const PageItem& item)
{
    const std::vector<std::size_t> positions = targets(&item);
    // By id, since pages may come and go while the menu is open, e.g. a blank page still on its way
    std::vector<std::uint64_t> ids;
    for (std::size_t position : positions)
    {
        ids.push_back(m_pages[position].id);
    }
    const auto on_pages = [this, ids](auto action)
    {
        return [this, ids, action]
        {
            std::vector<std::size_t> now;
            for (std::size_t position = 0; position < m_pages.size(); ++position)
            {
                if (std::ranges::contains(ids, m_pages[position].id))
                {
                    now.push_back(position);
                }
            }
            // Some take no positions to mean the selection, which isn't what was clicked
            if (!now.empty())
            {
                action(std::move(now));
            }
        };
    };
    // Delete stays last, where it isn't hit by accident
    return {
        ui::MenuItem{.text     = tr("Rotate left"),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { rotate(at, -90); })},
        ui::MenuItem{.text     = tr("Rotate right"),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { rotate(at, 90); })},
        ui::MenuItem::separator(),
        ui::MenuItem{.text = tr("Copy as image"),
                     .on_click =
                         [this, id = item.id]
                     {
                         for (std::size_t position = 0; position < m_pages.size(); ++position)
                         {
                             if (m_pages[position].id == id)
                             {
                                 copy_image(position);
                             }
                         }
                     }},
        ui::MenuItem{.text = tr("Duplicate"), .on_click = on_pages([this](std::vector<std::size_t> at) { duplicate(at); })},
        ui::MenuItem::sub_item(tr("Insert a blank page"),
                               {
                                   ui::MenuItem{.text     = tr("Before this page"),
                                                .on_click = [this, id = item.id] { insert_blank(id, false); }},
                                   ui::MenuItem{.text     = tr("After this page"),
                                                .on_click = [this, id = item.id] { insert_blank(id, true); }},
                               }),
        ui::MenuItem::separator(),
        ui::MenuItem{.text     = tr("Straighten and crop"),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { straighten(at); })},
        ui::MenuItem{.text    = tr("Remove straightening and cropping"),
                     .enabled = std::ranges::any_of(positions,
                                                    [this](std::size_t at)
                                                    { return at < m_pages.size() && !m_pages[at].ref.adjust.empty(); }),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { remove_adjust(at); })},
        ui::MenuItem{.text     = tr("Compress images…"),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { compress(at); })},
        ui::MenuItem{.text     = tr("Remove compression"),
                     .enabled  = std::ranges::any_of(positions,
                                                     [this](std::size_t at)
                                                     { return at < m_pages.size() && m_pages[at].ref.compression; }),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { remove_compression(at); })},
        ui::MenuItem::separator(),
        ui::MenuItem{.text     = tr("Save as PDF…"),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { save_as(page_refs(at)); })},
        ui::MenuItem{.text     = tr("Export as images…"),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { export_images(at); })},
        ui::MenuItem{.text     = tr("Extract embedded images…"),
                     .on_click = on_pages([this](std::vector<std::size_t> at) { extract_embedded(at); })},
        ui::MenuItem::separator(),
        ui::MenuItem{.text = tr("Delete"), .on_click = on_pages([this](std::vector<std::size_t> at) { remove(at); })},
    };
}

void MainWindow::add_files(const std::vector<std::filesystem::path>& files, std::size_t at)
{
    at = std::min(at, m_pages.size());
    std::vector<std::string> failed;
    for (const std::filesystem::path& file : files)
    {
        try
        {
            const std::size_t before = m_document.pages().size();
            m_document.add_file(file);
            for (std::size_t i = before; i < m_document.pages().size(); ++i)
            {
                m_pages.insert(at++, PageItem{.id = m_next_id++, .ref = m_document.pages()[i]});
            }
        } catch (const std::exception& error)
        {
            failed.push_back(std::format("{}: {}", to_utf8(file.filename()), error_text(error)));
        }
    }
    // The document only collects sources; the page order is m_pages
    m_document.pages().clear();

    if (!failed.empty())
    {
        std::string list;
        for (std::size_t i = 0; i < failed.size(); ++i)
        {
            list += (i > 0 ? "; " : "") + failed[i];
        }
        report(trf("Couldn't open {}", list), ui::InfoBarSeverity::Error);
    }
    update_title();
}

void MainWindow::open_files()
{
    std::vector<std::filesystem::path>
        files = ui::pick_files(m_window, {.title = tr("Open PDFs or images"), .file_types = open_types()});
    if (files.empty())
    {
        return;
    }
    new_document(files);
}

void MainWindow::new_document(const std::vector<std::filesystem::path>& files)
{
    // A running save carries on with its own pages once it's done
    if (m_busy.get())
    {
        report(tr("Still busy with the last task"), ui::InfoBarSeverity::Warning);
        return;
    }
    close_view();
    // The old files' thumbnails aren't needed any more, nor are the files
    m_renderer.drop_droppable();
    m_renderer.run(
        [copies = std::exchange(m_source_copies, {})](RenderThread::Context& context)
        {
            context.close_all();
            remove_files(copies);
        });
    m_restoring = true; // not a step: the history starts over
    m_pages.erase(0, m_pages.size());
    m_restoring = false;
    m_document  = Document{};
    add_files(files);
    reset_history();
}

void MainWindow::remove_all()
{
    // The sources stay, so undo can bring the pages back
    m_pages.erase(0, m_pages.size());
    update_title();
}

PageList MainWindow::page_list() const
{
    return PageList(m_pages.begin(), m_pages.end());
}

void MainWindow::settle()
{
    m_settle_pending = false;
    PageList now     = page_list();
    if (!same_pages(now, m_committed))
    {
        m_undo.push_back(std::exchange(m_committed, std::move(now)));
        if (m_undo.size() > MaxUndo)
        {
            m_undo.erase(m_undo.begin());
        }
        m_redo.clear();
    }
    refresh_view();
    update_history();
}

void MainWindow::undo()
{
    if (m_settle_pending)
    {
        settle();
    }
    if (m_undo.empty())
    {
        return;
    }
    m_redo.push_back(page_list());
    PageList pages = std::move(m_undo.back());
    m_undo.pop_back();
    restore(std::move(pages));
}

void MainWindow::redo()
{
    if (m_settle_pending)
    {
        settle();
    }
    if (m_redo.empty())
    {
        return;
    }
    m_undo.push_back(page_list());
    PageList pages = std::move(m_redo.back());
    m_redo.pop_back();
    restore(std::move(pages));
}

void MainWindow::restore(PageList pages)
{
    m_restoring = true;
    m_pages.assign(pages);
    m_restoring = false;
    m_committed = std::move(pages);
    m_selection = std::vector<std::size_t>{};
    refresh_view();
    update_history();
}

void MainWindow::reset_history()
{
    m_committed = page_list();
    m_saved     = m_committed;
    m_undo.clear();
    m_redo.clear();
    update_history();
}

void MainWindow::update_history()
{
    m_can_undo = !m_undo.empty();
    m_can_redo = !m_redo.empty();
    m_unsaved  = !same_pages(page_list(), m_saved);
    close_outdated_message();
    update_title();
}

ui::Decision MainWindow::closing()
{
    if (m_settle_pending)
    {
        settle();
    }
    // Saving runs on another thread that still needs the window
    if (m_busy.get())
    {
        report(tr("Still busy with the last task"), ui::InfoBarSeverity::Warning);
        return ui::Cancel;
    }
    if (!m_unsaved.get() || m_pages.size() == 0)
    {
        return ui::Proceed;
    }

    m_window.show_modal(ui::Dialog{
        .title          = tr("Save the changes?"),
        .default_button = ui::DialogDefaultButton::Primary,
        .primary        = {.text = tr("Save")},
        .secondary      = {.text = tr("Don't save")},
        .close          = {.text = tr("Cancel")},
        .on_closed =
            [this](ui::DialogResult result)
        {
            if (result == ui::DialogResult::Primary)
            {
                m_close_after_save = true;
                save_as(all_page_refs(), true);
            }
            else if (result == ui::DialogResult::Secondary)
            {
                m_window.force_close();
            }
        },
        .content = ui::Text{.text = tr("The pages changed since they were last saved."), .wrapping = ui::TextWrapping::Wrap},
    });
    return ui::Cancel;
}

std::string MainWindow::page_label(const PageItem& item) const
{
    const Source& source = m_document.sources()[item.ref.source];
    if (source.kind == Source::Kind::Blank)
    {
        return tr("Blank page");
    }
    return source.kind == Source::Kind::Image
               ? to_utf8(source.file().filename())
               : std::format("{} · {}", to_utf8(source.file().stem()), item.ref.index + 1);
}

void MainWindow::open_view(std::size_t position)
{
    if (position >= m_pages.size())
    {
        return;
    }
    m_view_position = position;
    m_view_id       = 0;
    m_view_zoom     = 1.0f;
    m_viewing       = true;
    refresh_view();
    m_window.push_focus(*m_view);
}

void MainWindow::close_view()
{
    if (!m_viewing.get())
    {
        return;
    }
    m_viewing    = false;
    m_view_id    = 0;
    m_view_image = ui::ImageSource{};
    ++m_view_render;
    m_window.pop_focus();
}

void MainWindow::step_view(std::ptrdiff_t step)
{
    const auto target = static_cast<std::ptrdiff_t>(m_view_position) + step;
    if (target < 0 || target >= static_cast<std::ptrdiff_t>(m_pages.size()))
    {
        return;
    }
    m_view_position = static_cast<std::size_t>(target);
    m_view_zoom     = 1.0f;
    refresh_view();
}

void MainWindow::refresh_view()
{
    if (!m_viewing.get())
    {
        return;
    }
    if (m_pages.size() == 0)
    {
        close_view();
        return;
    }
    m_view_position      = std::min(m_view_position, m_pages.size() - 1);
    const PageItem& item = m_pages[m_view_position];
    m_view_title         = trf("{} ({} of {})", page_label(item), m_view_position + 1, m_pages.size());
    // The commands act on the page shown
    m_selection = std::vector<std::size_t>{m_view_position};

    if (item.id == m_view_id && item.ref.rotation == m_view_rotation && item.ref.adjust == m_view_adjust)
    {
        return;
    }
    m_view_id       = item.id;
    m_view_rotation = item.ref.rotation;
    m_view_adjust   = item.ref.adjust;
    // The thumbnail until the large render comes
    if (item.thumbnail->shown_rotation == item.ref.rotation && item.thumbnail->shown_adjust == item.ref.adjust)
    {
        m_view_image = item.thumbnail->image.get();
    }
    render_view(std::min(MaxViewEdge, static_cast<int>(std::ceil(ViewEdge * std::max(1.0f, m_view_zoom.get())))));
}

void MainWindow::render_view(int edge)
{
    if (!m_viewing.get() || m_view_position >= m_pages.size())
    {
        return;
    }
    m_view_edge                = edge;
    const std::uint64_t render = ++m_view_render;
    const PageItem&     item   = m_pages[m_view_position];
    const Source&       source = m_document.sources()[item.ref.source];
    m_renderer.run_first(
        [this, home = m_window.ref(), source, ref = item.ref, edge, render](RenderThread::Context& context)
        {
            ui::Bitmap bitmap;
            try
            {
                bitmap = render_bitmap(context, source, ref, edge);
            } catch (const std::exception&)
            {
                return; // the thumbnail stays
            }
            home.post(
                [this, render, bitmap = std::move(bitmap)]() mutable
                {
                    if (render == m_view_render)
                    {
                        m_view_image = ui::ImageSource(std::move(bitmap));
                    }
                });
        });
}

ui::Handling MainWindow::view_key(const ui::KeyEvent& e)
{
    if (!m_viewing.get() || e.action != ui::KeyAction::Down || e.modifiers.ctrl || e.modifiers.alt)
    {
        return ui::NotHandled;
    }
    switch (e.key)
    {
        case ui::Key::Escape:
            close_view();
            return ui::Handled;
        case ui::Key::ArrowLeft:
        case ui::Key::PageUp:
            // Zoomed in, the keys scroll
            if (m_view_zoom.get() > 1.0f)
            {
                return ui::NotHandled;
            }
            step_view(-1);
            return ui::Handled;
        case ui::Key::ArrowRight:
        case ui::Key::PageDown:
            if (m_view_zoom.get() > 1.0f)
            {
                return ui::NotHandled;
            }
            step_view(1);
            return ui::Handled;
        case ui::Key::Home:
            step_view(-static_cast<std::ptrdiff_t>(m_view_position));
            return ui::Handled;
        case ui::Key::End:
            step_view(static_cast<std::ptrdiff_t>(m_pages.size()) - 1 - static_cast<std::ptrdiff_t>(m_view_position));
            return ui::Handled;
        default:
            return ui::NotHandled;
    }
}

ui::Handling MainWindow::view_wheel(const ui::PointerEvent& e)
{
    // At fit size the wheel pages, zoomed in it scrolls
    if (!m_viewing.get() || e.modifiers.ctrl || e.horizontal_wheel || m_view_zoom.get() > 1.0f || e.wheel_delta == 0.0f)
    {
        return ui::NotHandled;
    }
    step_view(e.wheel_delta > 0.0f ? 1 : -1);
    return ui::Handled;
}

void MainWindow::set_tile_size(double size)
{
    m_tile_size = std::clamp(size, MinTileSize, MaxTileSize);
    // Renders still queued are for the old size; the new ones go in page order
    rerender_thumbnails();
}

void MainWindow::rerender_thumbnails()
{
    m_renderer.drop_droppable();
    ++m_render_round;
    for (PageItem& item : m_pages)
    {
        item.thumbnail->requested_rotation = item.thumbnail->shown_rotation;
        item.thumbnail->requested_adjust   = item.thumbnail->shown_adjust;
        item.thumbnail->requested_edge     = item.thumbnail->shown_edge;
    }
    for (PageItem& item : m_pages)
    {
        request_thumbnail(item);
    }
}

int MainWindow::thumbnail_edge() const
{
    // Rounded up to 128 pixels, so a small zoom reuses the renders there are
    constexpr int Step = 128;
    const int     edge = static_cast<int>(std::ceil(m_tile_size.get() * std::max(1.0f, m_window.scale().get())));
    return (edge + Step - 1) / Step * Step;
}

void MainWindow::request_thumbnail(PageItem& item)
{
    const int        edge      = thumbnail_edge();
    const Thumbnail& thumbnail = *item.thumbnail;
    // A render asked for before the last drop and not shown yet was thrown away, e.g. for a page
    // that was only in the undo history then
    const bool landed = thumbnail.shown_rotation == thumbnail.requested_rotation &&
                        thumbnail.shown_adjust == thumbnail.requested_adjust &&
                        thumbnail.shown_edge == thumbnail.requested_edge;
    if (thumbnail.requested_rotation == item.ref.rotation && thumbnail.requested_adjust == item.ref.adjust &&
        thumbnail.requested_edge >= edge && (landed || thumbnail.requested_round == m_render_round))
    {
        return;
    }
    item.thumbnail->requested_rotation = item.ref.rotation;
    item.thumbnail->requested_adjust   = item.ref.adjust;
    item.thumbnail->requested_edge     = edge;
    item.thumbnail->requested_round    = m_render_round;

    const Source& source = m_document.sources()[item.ref.source];
    m_renderer.run_droppable(
        [home = m_window.ref(), thumbnail = item.thumbnail, source, ref = item.ref, edge](RenderThread::Context& context)
        {
            ui::Bitmap bitmap;
            try
            {
                bitmap = render_bitmap(context, source, ref, edge);
            } catch (const std::exception&)
            {
                // The tile stays empty and asks again when it gets built the next time, e.g. once the
                // file can be read again
                home.post(
                    [thumbnail, rotation = ref.rotation, adjust = ref.adjust, edge]
                    {
                        if (thumbnail->requested_rotation == rotation && thumbnail->requested_adjust == adjust &&
                            thumbnail->requested_edge == edge)
                        {
                            thumbnail->requested_edge = 0;
                        }
                    });
                return;
            }
            home.post(
                [thumbnail, rotation = ref.rotation, adjust = ref.adjust, edge, bitmap = std::move(bitmap)]() mutable
                {
                    // A newer render for another rotation, adjustment or size may be on its way
                    if (thumbnail->requested_rotation != rotation || thumbnail->requested_adjust != adjust ||
                        thumbnail->requested_edge != edge)
                    {
                        return;
                    }
                    thumbnail->image          = ui::ImageSource(std::move(bitmap));
                    thumbnail->shown_rotation = rotation;
                    thumbnail->shown_adjust   = adjust;
                    thumbnail->shown_edge     = edge;
                });
        });
}

std::vector<std::size_t> MainWindow::targets(const PageItem* item) const
{
    std::vector<std::size_t> selected = m_selection.get();
    if (item)
    {
        for (std::size_t i = 0; i < m_pages.size(); ++i)
        {
            if (m_pages[i].id == item->id)
            {
                return std::ranges::contains(selected, i) ? selected : std::vector<std::size_t>{i};
            }
        }
    }
    return selected;
}

std::optional<ui::Dialog> MainWindow::replace_dialog(const std::vector<std::filesystem::path>& files,
                                                     const std::filesystem::path&              folder)
{
    const auto existing = std::ranges::count_if(files,
                                                [](const std::filesystem::path& file)
                                                {
                                                    std::error_code error;
                                                    return std::filesystem::exists(file, error);
                                                });
    if (existing == 0)
    {
        return std::nullopt;
    }
    return ui::Dialog{
        .title = trn(static_cast<std::size_t>(existing), "{} file is already in the folder", "{} files are already in the folder"),
        .default_button = ui::DialogDefaultButton::Close,
        .primary        = {.text = tr("Replace")},
        .close          = {.text = tr("Cancel")},
        .content        = ui::Text{.text = to_utf8(folder)},
    };
}

std::vector<std::uint64_t> MainWindow::ids_of(const std::vector<std::size_t>& positions) const
{
    std::vector<std::uint64_t> ids;
    for (std::size_t position : positions)
    {
        if (position < m_pages.size())
        {
            ids.push_back(m_pages[position].id);
        }
    }
    return ids;
}

std::vector<std::size_t> MainWindow::positions_of(const std::vector<std::uint64_t>& ids) const
{
    std::vector<std::size_t> positions;
    for (std::uint64_t id : ids)
    {
        for (std::size_t position = 0; position < m_pages.size(); ++position)
        {
            if (m_pages[position].id == id)
            {
                positions.push_back(position);
                break;
            }
        }
    }
    return positions;
}

std::vector<PageRef> MainWindow::page_refs(const std::vector<std::size_t>& positions) const
{
    std::vector<PageRef> refs;
    for (std::size_t position : positions)
    {
        if (position < m_pages.size())
        {
            refs.push_back(m_pages[position].ref);
        }
    }
    return refs;
}

std::vector<PageRef> MainWindow::all_page_refs() const
{
    std::vector<PageRef> refs;
    for (std::size_t i = 0; i < m_pages.size(); ++i)
    {
        refs.push_back(m_pages[i].ref);
    }
    return refs;
}

void MainWindow::rotate(const std::vector<std::size_t>& positions, int degrees)
{
    for (std::size_t position : positions)
    {
        if (position >= m_pages.size())
        {
            continue;
        }
        PageItem item     = m_pages[position];
        item.ref.rotation = normalize_rotation(item.ref.rotation + degrees);
        m_pages.replace(position, std::move(item));
    }
    m_selection = positions;
}

std::vector<std::size_t> MainWindow::selection_or_all(std::size_t minimum) const
{
    std::vector<std::size_t> positions = m_selection.get();
    std::erase_if(positions, [this](std::size_t position) { return position >= m_pages.size(); });
    std::ranges::sort(positions);
    if (positions.size() >= minimum)
    {
        return positions;
    }
    positions.clear();
    for (std::size_t i = 0; i < m_pages.size(); ++i)
    {
        positions.push_back(i);
    }
    return positions;
}

ui::FireAndForget MainWindow::interleave()
{
    // A single page selected is no scan to put in order, so that takes them all
    std::vector<std::size_t> positions = selection_or_all(2);
    if (positions.size() < 2)
    {
        co_return;
    }
    const std::vector<std::uint64_t> ids    = ids_of(positions);
    const std::size_t                fronts = (positions.size() + 1) / 2;

    ui::Property<std::optional<bool>> reversed{true};
    ui::Dialog                        dialog{
        .title          = tr("Interleave fronts and backs"),
        .default_button = ui::DialogDefaultButton::Primary,
        .primary        = {.text = tr("Interleave")},
        .close          = {.text = tr("Cancel")},
        .content =
            ui::VerticalStack{
                .spacing = 12.0f,
                .content =
                    {
                        ui::Text{.text = trf("Of these {} pages, the first {} are taken as the fronts and the other {} as the backs.",
                                             positions.size(),
                                             fronts,
                                             positions.size() - fronts),
                                 .wrapping  = ui::TextWrapping::Wrap,
                                 .max_width = 380.0f},
                        ui::CheckBox{.text = tr("The backs were scanned last page first"), .checked = ui::bind(reversed)},
                    },
            },
    };
    const ui::DialogResult answer = co_await ui::show_dialog(m_window, std::move(dialog));
    if (answer != ui::DialogResult::Primary)
    {
        co_return;
    }
    // The count is what the dialog said, so a page gone meanwhile puts nothing in order
    positions = positions_of(ids);
    if (positions.size() != ids.size())
    {
        co_return;
    }

    std::vector<PageItem> items;
    for (std::size_t position : positions)
    {
        items.push_back(m_pages[position]);
    }
    const std::vector<std::size_t> order = interleave_order(items.size(), reversed.get().value_or(true));
    for (std::size_t i = 0; i < positions.size(); ++i)
    {
        m_pages.replace(positions[i], items[order[i]]);
    }
    m_selection = positions;
    update_title();
}

ui::FireAndForget MainWindow::straighten(std::vector<std::size_t> positions)
{
    if (positions.empty())
    {
        positions = selection_or_all();
    }
    if (positions.empty())
    {
        co_return;
    }
    if (m_busy.get())
    {
        report(tr("Still busy with the last task"), ui::InfoBarSeverity::Warning);
        co_return;
    }
    m_busy     = true;
    m_progress = 0.0;
    m_status   = tr("Looking at the pages…");

    // The pages may move while this runs, so the results find them again by id
    std::vector<std::uint64_t> ids;
    std::vector<PageRef>       refs;
    for (std::size_t position : positions)
    {
        ids.push_back(m_pages[position].id);
        refs.push_back(m_pages[position].ref);
    }
    const ui::WindowRef                  home  = m_window.ref();
    std::future<std::vector<PageAdjust>> found = m_renderer.run(
        [this, home, refs, sources = m_document.sources()](RenderThread::Context& context)
        {
            std::vector<PageAdjust> adjusts;
            for (std::size_t i = 0; i < refs.size(); ++i)
            {
                const Source& source = sources[refs[i].source];
                try
                {
                    adjusts.push_back(
                        find_page_adjust(source,
                                         refs[i].index,
                                         source.kind == Source::Kind::Pdf ? &context.document(source.path, source.password)
                                                                          : nullptr));
                } catch (const std::exception&)
                {
                    adjusts.push_back(refs[i].adjust); // left as it was
                }
                home.post(
                    [this, done = i + 1, total = refs.size()]
                    {
                        m_progress = 100.0 * static_cast<double>(done) / static_cast<double>(total);
                        m_status   = trf("Looking at page {} of {}…", done, total);
                    });
            }
            return adjusts;
        });

    co_await ui::on_background();
    std::vector<PageAdjust> adjusts;
    std::string             error;
    try
    {
        adjusts = found.get();
    } catch (const std::exception& exception)
    {
        error = error_text(exception);
    }
    co_await ui::on_ui_thread(home);

    m_busy     = false;
    m_progress = std::nullopt;
    if (!error.empty())
    {
        report(trf("Failed: {}", error), ui::InfoBarSeverity::Error);
        update_title();
        co_return;
    }
    std::size_t                straightened = 0;
    std::size_t                trimmed      = 0;
    std::vector<std::size_t>   adjusted; // where the adjusted pages are now
    std::vector<std::uint64_t> adjusted_ids;
    for (std::size_t i = 0; i < adjusts.size(); ++i)
    {
        const bool turned  = adjusts[i].angle != 0.0;
        const bool cropped = adjusts[i].left + adjusts[i].top + adjusts[i].right + adjusts[i].bottom > 0.0;
        straightened += turned ? 1 : 0;
        trimmed += cropped ? 1 : 0;
        for (std::size_t position = 0; position < m_pages.size(); ++position)
        {
            if (m_pages[position].id != ids[i])
            {
                continue;
            }
            if (turned || cropped)
            {
                adjusted.push_back(position);
                adjusted_ids.push_back(ids[i]);
            }
            if (m_pages[position].ref.adjust != adjusts[i])
            {
                PageItem item   = m_pages[position];
                item.ref.adjust = adjusts[i];
                m_pages.replace(position, std::move(item));
            }
        }
    }

    std::string message;
    if (adjusted.empty())
    {
        message = trn(adjusts.size(),
                      "The page needed no straightening or trimming",
                      "None of the {} pages needed straightening or trimming");
    }
    else if (adjusts.size() == 1)
    {
        message = straightened && trimmed ? tr("Straightened the page and trimmed its edges")
                  : straightened          ? tr("Straightened the page")
                                          : tr("Trimmed the page's edges");
    }
    else
    {
        message = trf("Adjusted {} of {} pages: {} ({} straightened, {} trimmed)",
                      adjusted.size(),
                      adjusts.size(),
                      page_numbers(adjusted),
                      straightened,
                      trimmed);
    }
    report(std::move(message), ui::InfoBarSeverity::Success);
    // One page was what was asked for; for several the message offers to select the adjusted ones
    if (adjusts.size() > 1)
    {
        m_message_pages = std::move(adjusted_ids);
    }
    update_title();
}

void MainWindow::remove_adjust(const std::vector<std::size_t>& positions)
{
    std::size_t removed = 0;
    for (std::size_t position : positions)
    {
        if (position >= m_pages.size() || m_pages[position].ref.adjust.empty())
        {
            continue;
        }
        PageItem item   = m_pages[position];
        item.ref.adjust = {};
        m_pages.replace(position, std::move(item));
        ++removed;
    }
    if (removed > 0)
    {
        report(trn(removed, "The page is back as it was scanned", "{} pages are back as they were scanned"),
               ui::InfoBarSeverity::Success);
    }
    update_title();
}

ui::FireAndForget MainWindow::find_blank()
{
    const std::vector<std::size_t> positions = selection_or_all();
    if (positions.empty())
    {
        co_return;
    }
    if (m_busy.get())
    {
        report(tr("Still busy with the last task"), ui::InfoBarSeverity::Warning);
        co_return;
    }
    m_busy     = true;
    m_progress = 0.0;
    m_status   = tr("Looking at the pages…");

    // The pages may move while this runs, so the results find them again by id
    std::vector<std::uint64_t> ids;
    std::vector<PageRef>       refs;
    for (std::size_t position : positions)
    {
        ids.push_back(m_pages[position].id);
        refs.push_back(m_pages[position].ref);
    }
    const ui::WindowRef            home  = m_window.ref();
    std::future<std::vector<bool>> found = m_renderer.run(
        [this, home, refs, sources = m_document.sources()](RenderThread::Context& context)
        {
            std::vector<bool> blank;
            for (std::size_t i = 0; i < refs.size(); ++i)
            {
                const Source& source = sources[refs[i].source];
                try
                {
                    blank.push_back(
                        is_blank_page(source,
                                      refs[i],
                                      source.kind == Source::Kind::Pdf ? &context.document(source.path, source.password)
                                                                       : nullptr));
                } catch (const std::exception&)
                {
                    blank.push_back(false); // a page that can't be shown isn't taken for blank
                }
                home.post(
                    [this, done = i + 1, total = refs.size()]
                    {
                        m_progress = 100.0 * static_cast<double>(done) / static_cast<double>(total);
                        m_status   = trf("Looking at page {} of {}…", done, total);
                    });
            }
            return blank;
        });

    co_await ui::on_background();
    std::vector<bool> blank;
    std::string       error;
    try
    {
        blank = found.get();
    } catch (const std::exception& exception)
    {
        error = error_text(exception);
    }
    co_await ui::on_ui_thread(home);

    m_busy     = false;
    m_progress = std::nullopt;
    update_title();
    if (!error.empty())
    {
        report(trf("Failed: {}", error), ui::InfoBarSeverity::Error);
        co_return;
    }
    std::vector<std::uint64_t> blank_ids;
    for (std::size_t i = 0; i < blank.size(); ++i)
    {
        if (blank[i])
        {
            blank_ids.push_back(ids[i]);
        }
    }
    if (blank_ids.empty())
    {
        report(trn(refs.size(), "The page isn't blank", "None of the {} pages is blank"), ui::InfoBarSeverity::Success);
        co_return;
    }
    // Pages can be deleted while the scan runs
    std::erase_if(blank_ids, [this](std::uint64_t id) { return !std::ranges::contains(m_pages, id, &PageItem::id); });
    if (blank_ids.empty())
    {
        co_return;
    }
    select_pages(blank_ids);
    report(trn(blank_ids.size(),
               "Page {1} looks blank and is selected now, Delete removes it",
               "{} pages look blank and are selected now, Delete removes them: {}",
               page_numbers(m_selection.get())),
           ui::InfoBarSeverity::Success);
    m_message_pages = std::move(blank_ids);
}

void MainWindow::add_blank()
{
    if (m_pages.size() > 0)
    {
        insert_blank(m_pages[m_pages.size() - 1].id, true);
        return;
    }
    m_pages.insert(0, PageItem{.id = m_next_id++, .ref = {.source = m_document.blank_source(A4.first, A4.second)}});
    m_selection = std::vector<std::size_t>{0};
    update_title();
}

ui::FireAndForget MainWindow::insert_blank(std::uint64_t id, bool after)
{
    const auto position_of = [this](std::uint64_t page) -> std::optional<std::size_t>
    {
        for (std::size_t position = 0; position < m_pages.size(); ++position)
        {
            if (m_pages[position].id == page)
            {
                return position;
            }
        }
        return std::nullopt;
    };
    const std::optional<std::size_t> position = position_of(id);
    if (!position)
    {
        co_return;
    }

    // The neighbor's shown size needs its file, so the render thread asks for it
    const ui::WindowRef                    home = m_window.ref();
    std::future<std::pair<double, double>> size = m_renderer.run_first(
        [source = m_document.sources()[m_pages[*position].ref.source],
         ref    = m_pages[*position].ref](RenderThread::Context& context)
        {
            return shown_page_size(source,
                                   ref,
                                   source.kind == Source::Kind::Pdf ? &context.document(source.path, source.password)
                                                                    : nullptr);
        });
    co_await ui::on_background();
    std::pair<double, double> points  = A4; // when the page can't be read
    bool                      blocked = false;
    try
    {
        points = size.get();
    } catch (const FileBlocked&)
    {
        blocked = true;
    } catch (const std::exception&)
    {
    }
    co_await ui::on_ui_thread(home);

    // A save is replacing the file, so its page size can't be told yet
    if (blocked)
    {
        report(tr("Still busy with the last save"), ui::InfoBarSeverity::Warning);
        co_return;
    }

    // The page may have moved meanwhile
    const std::optional<std::size_t> now = position_of(id);
    if (!now)
    {
        co_return;
    }
    const std::size_t at = *now + (after ? 1 : 0);
    m_pages.insert(at, PageItem{.id = m_next_id++, .ref = {.source = m_document.blank_source(points.first, points.second)}});
    m_selection = std::vector<std::size_t>{at};
    // At the end it's often out of sight, and nothing else would tell where it went
    m_grid->scroll_into_view(at);
    update_title();
}

ui::FireAndForget MainWindow::copy_image(std::size_t position)
{
    if (position >= m_pages.size())
    {
        co_return;
    }
    // About 200 DPI for a letter or A4 page, enough to print and not too much to paste
    constexpr int           Edge     = 2200;
    const ui::WindowRef     home     = m_window.ref();
    const std::size_t       number   = position + 1;
    std::future<ui::Bitmap> rendered = m_renderer.run_first(
        [source = m_document.sources()[m_pages[position].ref.source], ref = m_pages[position].ref](
            RenderThread::Context& context) { return render_bitmap(context, source, ref, Edge); });
    co_await ui::on_background();
    std::optional<std::string> error;
    bool                       copied = false;
    try
    {
        // Encoding a picture this size for the clipboard takes long enough to freeze the window
        copied = ui::clipboard().set_content({.bitmap = rendered.get()});
    } catch (const std::exception& exception)
    {
        error = error_text(exception);
    }
    co_await ui::on_ui_thread(home);

    if (error)
    {
        report(trf("Failed: {}", *error), ui::InfoBarSeverity::Error);
    }
    else if (!copied)
    {
        report(tr("The clipboard is busy, try again"), ui::InfoBarSeverity::Warning);
    }
    else
    {
        report(trf("Copied page {} as an image", number), ui::InfoBarSeverity::Success);
    }
}

void MainWindow::remove_compression(const std::vector<std::size_t>& positions)
{
    std::size_t removed = 0;
    for (std::size_t position : positions)
    {
        if (position >= m_pages.size() || !m_pages[position].ref.compression)
        {
            continue;
        }
        PageItem item = m_pages[position];
        item.ref.compression.reset();
        m_pages.replace(position, std::move(item));
        ++removed;
    }
    if (removed > 0)
    {
        report(trn(removed,
                   "The page's images stay as they are when saving",
                   "The images of {} pages stay as they are when saving"),
               ui::InfoBarSeverity::Success);
    }
    update_title();
}

void MainWindow::select_pages(const std::vector<std::uint64_t>& ids)
{
    std::vector<std::size_t> positions;
    for (std::size_t position = 0; position < m_pages.size(); ++position)
    {
        if (std::ranges::contains(ids, m_pages[position].id))
        {
            positions.push_back(position);
        }
    }
    m_selection = std::move(positions);
}

void MainWindow::update_compare(const std::shared_ptr<ComparePreview>& preview, std::size_t position, const CompressOptions& options)
{
    if (position >= m_pages.size())
    {
        return;
    }
    preview->position           = position;
    const std::uint64_t request = ++preview->generation;
    const std::size_t   count   = m_pages.size();
    preview->caption            = trf("Page {} of {}: making the preview…", position + 1, count);

    m_renderer.run(
        [preview,
         request,
         position,
         count,
         options,
         home    = m_window.ref(),
         sources = m_document.sources(),
         ref     = m_pages[position].ref](RenderThread::Context& context)
        {
            if (preview->generation != request)
            {
                return; // a newer request is waiting
            }
            // The page on its own, as saving would write it, plain and compressed
            const std::filesystem::path folder = std::filesystem::temp_directory_path();
            const std::filesystem::path plain = folder /
                                                std::format("pdfkram-compare-{}-{}.pdf", GetCurrentProcessId(), request);
            const std::filesystem::path compressed = folder / std::format("pdfkram-compare-{}-{}-compressed.pdf",
                                                                          GetCurrentProcessId(),
                                                                          request);
            PageRef                     plain_ref  = ref;
            plain_ref.compression.reset();
            const std::vector<PageRef> pages{plain_ref};
            std::string                caption;
            ui::Bitmap                 before;
            ui::Bitmap                 after;
            try
            {
                assemble(sources, pages, plain);
                assemble(sources, pages, compressed, &options);
                // The middle of the page enlarged: 240 x 200 DIPs at twice the pixels, 192 DPI
                constexpr int Width  = 480;
                constexpr int Height = 400;
                before               = to_bitmap(render_middle(context.document(plain), 0, 192.0, Width, Height));
                after                = to_bitmap(render_middle(context.document(compressed), 0, 192.0, Width, Height));
                caption              = trf("Page {} of {}: {} now, {} compressed",
                                           position + 1,
                                           count,
                                           size_text(std::filesystem::file_size(plain)),
                                           size_text(std::filesystem::file_size(compressed)));
            } catch (const std::exception& exception)
            {
                caption = trf("Failed: {}", exception.what());
            }
            context.close(plain);
            context.close(compressed);
            std::error_code ignored;
            std::filesystem::remove(plain, ignored);
            std::filesystem::remove(compressed, ignored);

            home.post(
                [preview, request, caption = std::move(caption), before = std::move(before), after = std::move(after)]() mutable
                {
                    if (preview->generation != request)
                    {
                        return;
                    }
                    preview->caption = std::move(caption);
                    if (!before.empty())
                    {
                        preview->before = ui::ImageSource(std::move(before));
                    }
                    if (!after.empty())
                    {
                        preview->after = ui::ImageSource(std::move(after));
                    }
                });
        });
}

void MainWindow::remove(std::vector<std::size_t> positions)
{
    std::ranges::sort(positions, std::greater{});
    for (std::size_t position : positions)
    {
        if (position < m_pages.size())
        {
            m_pages.erase(position);
        }
    }
    m_selection = std::vector<std::size_t>{};
    update_title();
}

void MainWindow::duplicate(const std::vector<std::size_t>& positions)
{
    std::vector<std::size_t> sorted = positions;
    std::ranges::sort(sorted);
    std::size_t              insert_at = sorted.empty() ? 0 : sorted.back() + 1;
    std::vector<std::size_t> copies;
    for (std::size_t position : sorted)
    {
        if (position >= m_pages.size())
        {
            continue;
        }
        PageItem copy = m_pages[position];
        copy.id       = m_next_id++;
        // A thumbnail of its own, or turning the copy would turn the original's tile too
        const Thumbnail& original      = *m_pages[position].thumbnail;
        copy.thumbnail                 = std::make_shared<Thumbnail>();
        copy.thumbnail->image          = original.image.get();
        copy.thumbnail->shown_rotation = original.shown_rotation;
        copy.thumbnail->shown_adjust   = original.shown_adjust;
        copy.thumbnail->shown_edge     = original.shown_edge;
        m_pages.insert(insert_at, std::move(copy));
        copies.push_back(insert_at++);
    }
    m_selection = copies;
    update_title();
}

ui::FireAndForget MainWindow::save_as(std::vector<PageRef> pages, bool whole)
{
    if (pages.empty())
    {
        m_close_after_save = false;
        report(tr("There are no pages to save"), ui::InfoBarSeverity::Warning);
        co_return;
    }
    const std::optional<std::filesystem::path> output = ui::pick_save_file(m_window,
                                                                           {.title             = tr("Save as PDF"),
                                                                            .file_types        = pdf_types(),
                                                                            .default_extension = ".pdf",
                                                                            .suggested_name    = document_name()});
    if (!output)
    {
        m_close_after_save = false;
        co_return;
    }
    write({*output}, {std::move(pages)}, std::nullopt, whole);
}

ui::FireAndForget MainWindow::about()
{
    // The order of the choices in the language box
    const std::vector<std::optional<Language>> languages{std::nullopt, Language::English, Language::German};
    ui::Property<std::optional<std::size_t>>   choice{
        static_cast<std::size_t>(std::ranges::find(languages, m_settings.language) - languages.begin())};

    ui::Dialog dialog{
        .title = trf("About {}", AppName),
        .close = {.text = tr("Close")},
        .content =
            ui::VerticalStack{
                .spacing = 8.0f,
                .content =
                    {
                        ui::Text{.text = std::format("{} {}\nPDFium {}\nqpdf {}", AppName, version(), pdfium_version(), qpdf_version())},
                        ui::ComboBox{.header = tr("Language"),
                                     .items  = std::vector<std::string>{tr("As in Windows"), "English", "Deutsch"},
                                     .selected_index = ui::bind(choice),
                                     .width          = 220.0f},
                        ui::Text{.text = tr("Third-party notices"), .role = ui::TextRole::BodyStrong},
                        ui::Scroll{.width  = 520.0f,
                                   .height = 320.0f,
                                   .content = ui::Text{.text = third_party_notices(), .wrapping = ui::TextWrapping::Wrap}},
                    },
            },
    };
    [[maybe_unused]] const ui::DialogResult result = co_await ui::show_dialog(m_window, std::move(dialog));

    const std::optional<Language> chosen = languages[std::min(choice.get().value_or(0), languages.size() - 1)];
    if (chosen == m_settings.language)
    {
        co_return;
    }
    change_settings(m_settings, [chosen](Settings& settings) { settings.language = chosen; });
    // Every text is set when the controls get built, so build them again
    use_language(chosen.value_or(system_language()));
    m_window.set_content(build_content());
    set_up_taskbar();
    update_title();
}

std::string MainWindow::document_name() const
{
    const std::filesystem::path file = first_file();
    return file.empty() ? tr("Document") : to_utf8(file.stem());
}

std::filesystem::path MainWindow::first_file() const
{
    for (const PageItem& item : m_pages)
    {
        if (const Source& source = m_document.sources()[item.ref.source]; source.kind != Source::Kind::Blank)
        {
            return source.file();
        }
    }
    return {};
}

ui::FireAndForget MainWindow::compress_as()
{
    std::vector<std::size_t> all(m_pages.size());
    std::iota(all.begin(), all.end(), std::size_t{0});
    compress(std::move(all), true);
    co_return;
}

ui::FireAndForget MainWindow::compress(std::vector<std::size_t> positions, bool save)
{
    if (positions.empty())
    {
        positions = selection_or_all();
    }
    if (positions.empty())
    {
        co_return;
    }
    if (m_busy.get())
    {
        report(tr("Still busy with the last task"), ui::InfoBarSeverity::Warning);
        co_return;
    }
    std::vector<std::uint64_t> ids;
    for (std::size_t position : positions)
    {
        ids.push_back(m_pages[position].id);
    }

    // The whole document, an image on these pages may be on others too. The analysis counts positions,
    // so it runs again until the pages hold still.
    m_busy                     = true;
    m_status                   = tr("Looking at the images…");
    const ui::WindowRef   home = m_window.ref();
    std::vector<PageRef>  refs;
    std::vector<ImageUse> uses;
    for (PageList looked_at; !same_pages(looked_at, page_list());)
    {
        looked_at                         = page_list();
        refs                              = all_page_refs();
        const std::vector<Source> sources = m_document.sources();
        co_await ui::on_background();
        uses.clear();
        try
        {
            uses = analyze_document(sources, refs);
        } catch (const std::exception&)
        {
            // A file that can't be read fails when saving, with a message
        }
        co_await ui::on_ui_thread(home);
    }
    m_busy = false;
    update_title();

    // A page still on its way may land while the dialog is open, so applying looks them up by id again
    positions.clear();
    for (std::size_t position = 0; position < m_pages.size(); ++position)
    {
        if (save || std::ranges::contains(ids, m_pages[position].id))
        {
            positions.push_back(position);
        }
    }
    if (positions.empty())
    {
        co_return;
    }

    // Saving right away compresses every page alike; otherwise the other pages keep what they have
    std::vector<std::optional<CompressOptions>> page_options;
    for (const PageRef& ref : refs)
    {
        page_options.push_back(save ? std::nullopt : ref.compression);
    }
    CompressOptions current = m_settings.compression;
    if (!save)
    {
        for (std::size_t position : positions)
        {
            if (position < refs.size() && refs[position].compression)
            {
                current = *refs[position].compression;
                break;
            }
        }
    }

    // `held` counts the images also on pages that keep more quality, they get those pages' settings
    const auto plan = [&](const CompressOptions& options, std::size_t& held)
    {
        std::vector<std::optional<CompressOptions>> each = page_options;
        for (std::size_t position : positions)
        {
            each[position] = options;
        }
        std::vector<ImageUse>                       mine;
        std::vector<std::optional<CompressOptions>> mine_options;
        held = 0;
        for (const ImageUse& use : uses)
        {
            if (std::ranges::none_of(use.pages,
                                     [&](std::size_t page) { return std::ranges::binary_search(positions, page); }))
            {
                continue;
            }
            mine.push_back(use);
            mine_options.push_back(image_options(use, each));
            held += mine_options.back() != options ? 1 : 0;
        }
        return preview_compression(mine, mine_options);
    };
    const auto describe = [&](const CompressOptions& options)
    {
        std::size_t           held    = 0;
        const CompressPreview preview = plan(options, held);
        std::string           text    = describe_preview(preview, options);
        if (held > 0)
        {
            text += trn(held,
                        "\n- {} is also on other pages that keep more of it, and gets their settings",
                        "\n- {} are also on other pages that keep more of them, and get their settings");
        }
        // Held-back images still allow Apply, they follow once their other pages get these settings
        return std::pair{text, preview.to_change() > 0 || held > 0};
    };

    // Black and white and separating text don't go together, ticking one unticks the other
    ui::Property<std::optional<bool>> bilevel{current.bilevel};
    ui::Property<std::optional<bool>> layers{current.mrc};
    ui::Property<std::string>         summary{describe(current).first};
    ui::Property<bool>                changes{describe(current).second};
    // One page as it is and compressed, made again whenever the settings change
    const auto compare = std::make_shared<ComparePreview>();
    const auto refresh = [&]
    {
        auto [text, any] = describe(current);
        summary          = std::move(text);
        changes          = any;
        update_compare(compare, compare->position, current);
    };
    update_compare(compare, positions.front(), current);
    // Previous and next go through these pages only
    std::size_t        shown = 0; // into positions
    ui::Property<bool> has_previous{false};
    ui::Property<bool> has_next{positions.size() > 1};
    const auto         step = [&, compare](std::ptrdiff_t by)
    {
        const auto next = static_cast<std::ptrdiff_t>(shown) + by;
        if (next < 0 || next >= static_cast<std::ptrdiff_t>(positions.size()))
        {
            return;
        }
        shown        = static_cast<std::size_t>(next);
        has_previous = shown > 0;
        has_next     = shown + 1 < positions.size();
        update_compare(compare, positions[shown], current);
    };

    ui::Spec compare_images = ui::HorizontalStack{
        .spacing = 12.0f,
        .content =
            {
                ui::VerticalStack{.spacing = 4.0f,
                                  .content = {ui::Text{.text = tr("Now"), .role = ui::TextRole::BodyStrong},
                                              ui::Image{.source = ui::bind(compare->before), .width = 240.0f, .height = 200.0f}}},
                ui::VerticalStack{.spacing = 4.0f,
                                  .content = {ui::Text{.text = tr("Compressed"), .role = ui::TextRole::BodyStrong},
                                              ui::Image{.source = ui::bind(compare->after), .width = 240.0f, .height = 200.0f}}},
            },
    };
    ui::Spec compare_pages = ui::HorizontalStack{
        .spacing = 8.0f,
        .visible = positions.size() > 1,
        .content =
            {
                ui::Button{.text = tr("Previous page"), .enabled = ui::bind(has_previous), .on_click = [&] { step(-1); }},
                ui::Button{.text = tr("Next page"), .enabled = ui::bind(has_next), .on_click = [&] { step(1); }},
            },
    };
    ui::Spec compare_panel = ui::VerticalStack{
        .spacing = 8.0f,
        .content =
            {
                ui::Text{.text = ui::bind(compare->caption), .wrapping = ui::TextWrapping::Wrap, .max_width = 492.0f},
                std::move(compare_images),
                std::move(compare_pages),
            },
    };

    ui::Spec settings = ui::VerticalStack{
                .spacing = 12.0f,
                .width   = 400.0f,
                .content =
                    {
                        ui::Text{.text = ui::bind(summary), .wrapping = ui::TextWrapping::Wrap, .max_width = 400.0f},
                        ui::NumberBox{.header = tr("Resolution (DPI)"), .description = tr("150 suits screens and most printing; 300 keeps fine print sharp"),
                                      .value = current.target_dpi, .min = 36.0, .max = 1200.0,
                                      .spin_button_placement = ui::NumberBoxSpinButtonPlacementMode::Inline,
                                      .on_value_changed = [&](std::optional<double> value) {
                                          current.target_dpi = value.value_or(150.0);
                                          refresh();
                                      }},
                        ui::NumberBox{.header = tr("JPEG quality"), .value = static_cast<double>(current.jpeg_quality), .min = 1.0, .max = 100.0,
                                      .spin_button_placement = ui::NumberBoxSpinButtonPlacementMode::Inline,
                                      .on_value_changed = [&](std::optional<double> value) {
                                          current.jpeg_quality = std::clamp(static_cast<int>(value.value_or(75.0)), 1, 100);
                                          refresh();
                                      }},
                        ui::CheckBox{.text = tr("Always re-encode JPEGs at this quality"),
                                     .checked = current.recompress_jpeg,
                                     .on_checked_changed = [&](std::optional<bool> checked) {
                                         current.recompress_jpeg = checked.value_or(false);
                                         refresh();
                                     }},
                        ui::CheckBox{.text = tr("Turn color images gray"), .checked = current.grayscale,
                                     .on_checked_changed = [&](std::optional<bool> checked) {
                                         current.grayscale = checked.value_or(false);
                                         refresh();
                                     }},
                        ui::CheckBox{.text = tr("Black and white, for scans of text (smallest, photos suffer)"), .checked = ui::bind(bilevel),
                                     .on_checked_changed = [&](std::optional<bool> checked) {
                                         current.bilevel = checked.value_or(false);
                                         if (current.bilevel && current.mrc)
                                         {
                                             current.mrc = false;
                                             layers      = false;
                                         }
                                         refresh();
                                     }},
                        ui::CheckBox{.text = tr("Sharp text over a smaller background, for color scans"), .checked = ui::bind(layers),
                                     .on_checked_changed = [&](std::optional<bool> checked) {
                                         current.mrc = checked.value_or(false);
                                         if (current.mrc && current.bilevel)
                                         {
                                             current.bilevel = false;
                                             bilevel         = false;
                                         }
                                         refresh();
                                     }},
                    },
            };

    // Made before co_await: MSVC ends the temporaries of a co_await expression too early
    const std::string title = save || positions.size() == m_pages.size()
                                  ? tr("Compress images")
                                  : trn(positions.size(),
                                        "Compress the images of page {1}",
                                        "Compress the images of {} pages",
                                        page_numbers(positions));
    ui::Dialog        dialog{
        .title          = title,
        .default_button = ui::DialogDefaultButton::Primary,
        .primary        = {.text = save ? tr("Save as…") : tr("Apply"), .enabled = ui::bind(changes)},
        .close          = {.text = tr("Cancel")},
        // Wider than the standard 548, so the preview fits beside the settings
        .max_width = 1000.0f,
        .content   = ui::HorizontalStack{.spacing = 32.0f, .content = {std::move(settings), std::move(compare_panel)}},
    };
    const ui::DialogResult answer = co_await ui::show_dialog(m_window, std::move(dialog));
    // Jobs still queued for the preview have nothing to show any more
    ++compare->generation;
    if (answer != ui::DialogResult::Primary)
    {
        co_return;
    }

    change_settings(m_settings, [current](Settings& settings) { settings.compression = current; });

    if (!save)
    {
        // A page landing while the dialog was open may have moved them
        positions = positions_of(ids);
        std::ranges::sort(positions);
        if (positions.empty())
        {
            co_return;
        }
        for (std::size_t position : positions)
        {
            if (m_pages[position].ref.compression == current)
            {
                continue;
            }
            PageItem item        = m_pages[position];
            item.ref.compression = current;
            m_pages.replace(position, std::move(item));
        }
        report(positions.size() == m_pages.size()
                   ? tr("The images of all pages get compressed when saving")
                   : trn(positions.size(),
                         "The images of page {1} get compressed when saving",
                         "The images of {} pages get compressed when saving: {}",
                         page_numbers(positions)),
               ui::InfoBarSeverity::Success);
        update_title();
        co_return;
    }

    const std::optional<std::filesystem::path>
        output = ui::pick_save_file(m_window,
                                    {.title             = tr("Save the compressed PDF"),
                                     .file_types        = pdf_types(),
                                     .default_extension = ".pdf",
                                     .suggested_name    = trf("{}_small", document_name())});
    if (!output)
    {
        co_return;
    }
    write({*output}, {all_page_refs()}, m_settings.compression, true);
}

ui::FireAndForget MainWindow::split()
{
    if (m_pages.size() == 0)
    {
        co_return;
    }

    // Reading them takes a moment only for files with thousands of bookmarks
    std::vector<Bookmark> bookmarks;
    try
    {
        bookmarks = top_bookmarks(m_document.sources(), all_page_refs());
    } catch (const std::exception&)
    {
        // Saving reports a file that can't be read
    }
    const std::vector<PagePart> chapters = parts_at_bookmarks(bookmarks, m_pages.size(), document_name());
    // Pages can still land while the dialog is open
    std::vector<std::vector<std::uint64_t>> chapter_ids;
    for (const PagePart& chapter : chapters)
    {
        chapter_ids.push_back(ids_of(chapter.pages));
    }

    ui::Property<std::optional<std::size_t>> mode{std::size_t{bookmarks.empty() ? 0u : 2u}};
    ui::Property<std::optional<double>>      every{1.0};
    ui::Property<std::string>                ranges;
    std::vector<std::string>                 modes{tr("Every few pages"), tr("By page ranges")};
    if (!bookmarks.empty())
    {
        modes.push_back(trn(chapters.size(), "At the bookmarks, into {} file", "At the bookmarks, into {} files"));
    }

    ui::Dialog dialog{
        .title          = tr("Split into separate files"),
        .default_button = ui::DialogDefaultButton::Primary,
        .primary        = {.text = tr("Choose folder…")},
        .close          = {.text = tr("Cancel")},
        .content =
            ui::VerticalStack{
                .spacing = 12.0f,
                .content =
                    {
                        ui::RadioButtons{.items = std::move(modes), .selected_index = ui::bind(mode)},
                        ui::NumberBox{.header                = tr("Pages per file"),
                                      .value                 = ui::bind(every),
                                      .min                   = 1.0,
                                      .spin_button_placement = ui::NumberBoxSpinButtonPlacementMode::Inline},
                        ui::TextBox{.header           = tr("Ranges, one file each"),
                                    .placeholder_text = "1-3,4-9,10-",
                                    .text             = ui::bind(ranges)},
                    },
            },
    };
    const ui::DialogResult answer = co_await ui::show_dialog(m_window, std::move(dialog));
    if (answer != ui::DialogResult::Primary)
    {
        co_return;
    }

    std::vector<std::vector<std::size_t>> groups;
    std::vector<std::string>              titles; // at the bookmarks
    try
    {
        if (mode.get().value_or(0) == 2)
        {
            for (std::size_t chapter = 0; chapter < chapters.size(); ++chapter)
            {
                titles.push_back(chapters[chapter].title);
                groups.push_back(positions_of(chapter_ids[chapter]));
            }
        }
        else if (mode.get().value_or(0) == 0)
        {
            // Capped before the conversion, which a huge typed number would overflow
            const double      typed = std::max(1.0, every.get().value_or(1.0));
            const std::size_t size  = static_cast<std::size_t>(
                std::min(typed, static_cast<double>(std::max<std::size_t>(m_pages.size(), 1))));
            for (std::size_t first = 0; first < m_pages.size(); first += size)
            {
                groups.emplace_back();
                for (std::size_t page = first; page < std::min(first + size, m_pages.size()); ++page)
                {
                    groups.back().push_back(page);
                }
            }
        }
        else
        {
            groups = parse_page_groups(ranges.get(), m_pages.size());
        }
    } catch (const std::exception& error)
    {
        report(error_text(error), ui::InfoBarSeverity::Error);
        co_return;
    }

    // Taken now, since pages can also land while the folder picker is open. A chapter whose pages
    // are all gone by now makes no file.
    std::vector<std::vector<PageRef>> parts;
    std::vector<std::string>          part_titles;
    for (std::size_t group = 0; group < groups.size(); ++group)
    {
        if (groups[group].empty())
        {
            continue;
        }
        parts.push_back(page_refs(groups[group]));
        if (!titles.empty())
        {
            part_titles.push_back(titles[group]);
        }
    }
    if (parts.empty())
    {
        co_return;
    }

    const std::optional<std::filesystem::path> folder = ui::pick_folder(m_window, {.title = tr("Folder for the parts")});
    if (!folder)
    {
        co_return;
    }

    const std::string                  stem   = document_name();
    const std::size_t                  digits = std::to_string(parts.size()).size();
    std::vector<std::filesystem::path> outputs;
    for (std::size_t part = 0; part < parts.size(); ++part)
    {
        outputs.push_back(
            *folder /
            path_from_utf8(part_titles.empty()
                               ? trf("{}_part{:0{}}.pdf", stem, part + 1, digits)
                               : std::format("{:0{}} {}.pdf", part + 1, digits, file_name_part(part_titles[part]))));
    }
    if (std::optional<ui::Dialog> question = replace_dialog(outputs, *folder))
    {
        if (co_await ui::show_dialog(m_window, std::move(*question)) != ui::DialogResult::Primary)
        {
            co_return;
        }
    }
    write(std::move(outputs), std::move(parts));
}

ui::FireAndForget MainWindow::write(std::vector<std::filesystem::path> outputs,
                                    std::vector<std::vector<PageRef>>  parts,
                                    std::optional<CompressOptions>     compression,
                                    bool                               whole)
{
    if (m_busy.get())
    {
        m_close_after_save = false;
        report(tr("Still busy with the last save"), ui::InfoBarSeverity::Warning);
        co_return;
    }

    const std::vector<Source> sources = m_document.sources();
    const WriteOptions        writing = m_settings.writing;
    const ui::WindowRef       home    = m_window.ref();

    // An output may replace one of the sources, which the renderer keeps open
    std::vector<std::filesystem::path> replaced;
    for (const std::filesystem::path& output : outputs)
    {
        for (const Source& source : sources)
        {
            std::error_code error;
            if (std::filesystem::equivalent(output, source.path, error) && !std::ranges::contains(replaced, source.path))
            {
                replaced.push_back(source.path);
            }
        }
    }
    // Only a save of all pages can go on with the saved file; the pages that weren't saved would be
    // lost, or point into a file that changed
    if (!replaced.empty() && !whole)
    {
        m_close_after_save = false;
        report(trf("{} is open, save the selected pages under another name", to_utf8(replaced.front().filename())),
               ui::InfoBarSeverity::Error);
        co_return;
    }

    // The pages as they are saved; changes made while it runs stay unsaved
    if (m_settle_pending)
    {
        settle();
    }
    const PageList saving = whole ? page_list() : PageList{};
    m_busy                = true;
    m_status              = outputs.size() == 1 ? trf("Saving {}…", to_utf8(outputs.front().filename()))
                                                : trf("Saving {} files…", outputs.size());

    // Blocked until the save is done, a render that opens one again keeps it from being replaced.
    // First in the queue, the waiting thumbnails would hold the save up.
    std::future<void> closed = m_renderer.run_first(
        [sources, replaced](RenderThread::Context& context)
        {
            for (const Source& source : sources)
            {
                context.close(source.path);
            }
            for (const std::filesystem::path& path : replaced)
            {
                context.block(path);
            }
        });

    co_await ui::on_background();

    std::string                        error;
    CompressStats                      stats;
    std::vector<std::filesystem::path> copies; // of the replaced files, in their order
    try
    {
        closed.get();
        // Pages changed while saving still need the replaced files' old pages
        for (const std::filesystem::path& path : replaced)
        {
            copies.push_back(copy_source(path));
        }
        for (std::size_t i = 0; i < outputs.size(); ++i)
        {
            const std::string name = to_utf8(outputs[i].filename());
            // Compressing takes most of the time when there is any
            const bool compressing = compression ||
                                     std::ranges::any_of(parts[i],
                                                         [](const PageRef& ref) { return ref.compression.has_value(); });
            const double share    = compressing ? 0.9 : 0.0;
            int          shown    = -1;
            const auto   progress = [&, i](const Progress& step)
            {
                const double within = step.total == 0 ? 0.0
                                                      : static_cast<double>(step.done) / static_cast<double>(step.total);
                const double fraction = step.stage == Progress::Stage::Compressing ? within * share
                                                                                   : share + within * (1.0 - share);
                const int    percent  = static_cast<int>(
                    100.0 * (static_cast<double>(i) + fraction) / static_cast<double>(outputs.size()));
                // Each image is news, the writer only once per percent
                if (step.stage == Progress::Stage::Writing && percent == shown)
                {
                    return;
                }
                shown = percent;

                std::string text = step.stage == Progress::Stage::Compressing
                                       ? trf("Compressing image {} of {}…", step.done + 1, step.total)
                                       : trf("Writing {}…", name);
                if (outputs.size() > 1)
                {
                    text = trf("{} ({} of {})", text, i + 1, outputs.size());
                }
                home.post(
                    [this, percent, text = std::move(text)]
                    {
                        m_progress = static_cast<double>(percent);
                        m_status   = text;
                    });
            };
            const CompressStats
                part = assemble(sources, parts[i], outputs[i], compression ? &*compression : nullptr, progress, writing);
            stats.images += part.images;
            stats.images_changed += part.images_changed;
            stats.bytes_before += part.bytes_before;
            stats.bytes_after += part.bytes_after;
        }
    } catch (const std::exception& exception)
    {
        error = error_text(exception);
    }

    co_await ui::on_ui_thread(home);

    m_busy     = false;
    m_progress = std::nullopt;
    // To the front of the queue, ahead of the renders waiting for these files, the page view's included
    const auto unblock = [&]
    {
        if (replaced.empty())
        {
            return;
        }
        m_renderer.run_first(
            [replaced](RenderThread::Context& context)
            {
                for (const std::filesystem::path& path : replaced)
                {
                    context.unblock(path);
                }
            });
    };
    if (!error.empty())
    {
        m_close_after_save = false;
        remove_files(copies);
        report(trf("Saving failed: {}", error), ui::InfoBarSeverity::Error);
        // Renders asked for while the files were blocked came back empty
        if (!replaced.empty())
        {
            rerender_thumbnails();
            render_view(m_view_edge);
        }
        unblock();
    }
    else
    {
        unblock();
        std::string message = outputs.size() == 1
                                  ? trf("Saved {}", to_utf8(outputs.front()))
                                  : trf("Saved {} files to {}", outputs.size(), to_utf8(outputs.front().parent_path()));
        // Compressed for all pages, or by pages' own settings
        if (compression || stats.images_changed > 0)
        {
            std::uintmax_t  size = 0;
            std::error_code ignored;
            for (const std::filesystem::path& output : outputs)
            {
                size += std::filesystem::file_size(output, ignored);
            }
            message += trf(" ({:.1Lf} MB, shrank {} of {} images from {:.1Lf} to {:.1Lf} MB)",
                           size / 1e6,
                           stats.images_changed,
                           stats.images,
                           stats.bytes_before / 1e6,
                           stats.bytes_after / 1e6);
        }
        report(std::move(message), ui::InfoBarSeverity::Success);
        if (whole)
        {
            m_saved = saving;
        }
        const bool changed = whole && !same_pages(page_list(), saving);
        if (!replaced.empty())
        {
            if (!changed)
            {
                // The replaced file's pages changed, so go on with what was saved
                remove_files(copies);
                new_document({outputs.front()});
            }
            else
            {
                // Pages changed while saving, which come from the replaced files' copies now
                for (std::size_t i = 0; i < m_document.sources().size(); ++i)
                {
                    const auto replacing = std::ranges::find(replaced, m_document.sources()[i].path);
                    if (replacing != replaced.end())
                    {
                        m_document.relocate_source(i, copies[static_cast<std::size_t>(replacing - replaced.begin())]);
                    }
                }
                std::ranges::move(copies, std::back_inserter(m_source_copies));
                rerender_thumbnails();
                render_view(m_view_edge);
            }
        }
        if (m_close_after_save)
        {
            // Closing would lose what changed while it saved
            if (changed)
            {
                m_close_after_save = false;
                report(tr("The pages changed while saving, so the window stays open"), ui::InfoBarSeverity::Warning);
            }
            else
            {
                m_window.force_close();
                co_return;
            }
        }
    }
    update_history();
}

ui::FireAndForget MainWindow::export_images(std::vector<std::size_t> positions)
{
    if (positions.empty())
    {
        positions = targets();
    }
    if (positions.empty())
    {
        for (std::size_t i = 0; i < m_pages.size(); ++i)
        {
            positions.push_back(i);
        }
    }
    if (positions.empty())
    {
        co_return;
    }
    const std::vector<std::uint64_t> ids = ids_of(positions);

    ui::Property<std::optional<double>> dpi{m_settings.exporting.dpi};
    ui::Property<std::optional<std::size_t>> format{std::size_t{m_settings.exporting.format == ImageFormat::Png ? 0u : 1u}};
    ui::Property<std::optional<double>> quality{static_cast<double>(m_settings.exporting.quality)};
    ui::Dialog                          dialog{
        .title          = trn(positions.size(), "Export {} page as images", "Export {} pages as images"),
        .default_button = ui::DialogDefaultButton::Primary,
        .primary        = {.text = tr("Choose folder…")},
        .close          = {.text = tr("Cancel")},
        .content =
            ui::VerticalStack{
                .spacing = 12.0f,
                .content =
                    {
                        ui::NumberBox{.header                = tr("Resolution (DPI)"),
                                      .value                 = ui::bind(dpi),
                                      .min                   = 36.0,
                                      .max                   = 1200.0,
                                      .spin_button_placement = ui::NumberBoxSpinButtonPlacementMode::Inline},
                        ui::RadioButtons{.header         = tr("Format"),
                                         .items          = std::vector<std::string>{"PNG", "JPEG"},
                                         .selected_index = ui::bind(format)},
                        ui::NumberBox{.header                = tr("JPEG quality"),
                                      .value                 = ui::bind(quality),
                                      .min                   = 1.0,
                                      .max                   = 100.0,
                                      .spin_button_placement = ui::NumberBoxSpinButtonPlacementMode::Inline},
                    },
            },
    };
    const ui::DialogResult answer = co_await ui::show_dialog(m_window, std::move(dialog));
    if (answer != ui::DialogResult::Primary)
    {
        co_return;
    }

    const std::optional<std::filesystem::path> folder = ui::pick_folder(m_window, {.title = tr("Folder for the images")});
    if (!folder)
    {
        co_return;
    }
    // A page landing while the dialog was open may have moved them
    positions = positions_of(ids);
    if (positions.empty())
    {
        co_return;
    }

    const ExportOptions options{
        .dpi     = dpi.get().value_or(150.0),
        .format  = format.get().value_or(0) == 0 ? ImageFormat::Png : ImageFormat::Jpeg,
        .quality = std::clamp(static_cast<int>(quality.get().value_or(90.0)), 1, 100),
    };
    change_settings(m_settings, [options](Settings& settings) { settings.exporting = options; });

    const std::vector<PageRef>         refs    = page_refs(positions);
    const std::vector<Source>          sources = m_document.sources();
    std::vector<std::filesystem::path> files;
    const std::size_t                  digits = std::to_string(refs.size()).size();
    for (std::size_t i = 0; i < refs.size(); ++i)
    {
        const Source&     source = sources[refs[i].source];
        const std::string name   = source.kind == Source::Kind::Blank ? "blank" : to_utf8(source.file().stem());
        files.push_back(
            *folder / path_from_utf8(std::format("{}_{:0{}}{}", name, i + 1, digits, extension(options.format))));
    }
    // An image page's own file may have such a name, and writing over it would lose the page
    for (const std::filesystem::path& file : files)
    {
        for (const Source& source : sources)
        {
            std::error_code error;
            if (source.kind != Source::Kind::Blank && (std::filesystem::equivalent(file, source.path, error) ||
                                                       std::filesystem::equivalent(file, source.file(), error)))
            {
                report(trf("{} is one of the open files, choose another folder", to_utf8(file.filename())),
                       ui::InfoBarSeverity::Error);
                co_return;
            }
        }
    }
    if (std::optional<ui::Dialog> question = replace_dialog(files, *folder))
    {
        if (co_await ui::show_dialog(m_window, std::move(*question)) != ui::DialogResult::Primary)
        {
            co_return;
        }
    }

    run_job(trn(positions.size(), "Exporting {} page…", "Exporting {} pages…"),
            [refs, sources, options, files, folder = *folder](RenderThread::Context& context)
            {
                for (std::size_t i = 0; i < refs.size(); ++i)
                {
                    const Source&                source = sources[refs[i].source];
                    const std::filesystem::path& file   = files[i];
                    if (source.kind == Source::Kind::Image)
                    {
                        // At the resolution asked for, as large as the page is, but never past the image's own pixels
                        const ImageInfo info = read_image_info(source.path, refs[i].index);
                        const auto      sane = [](double dpi) { return dpi >= 10.0 && dpi <= 4800.0 ? dpi : 96.0; };
                        const double inches  = std::max(info.width / sane(info.dpi_x), info.height / sane(info.dpi_y));
                        const int    edge    = std::clamp(static_cast<int>(std::lround(inches * options.dpi)),
                                                          1,
                                                          std::max(info.width, info.height));
                        const Image image = rotate_image(adjust_image(decode_thumbnail(source.path, refs[i].index, edge),
                                                                      refs[i].adjust),
                                                         refs[i].rotation);
                        write_file(file, encode_image(image, options.format, options.quality, edge / inches));
                    }
                    else if (source.kind == Source::Kind::Blank)
                    {
                        const int edge = static_cast<int>(
                            std::lround(std::max(source.width, source.height) / 72.0 * options.dpi));
                        write_file(file,
                                   encode_image(blank_image(source, refs[i].rotation, edge),
                                                options.format,
                                                options.quality,
                                                options.dpi));
                    }
                    else
                    {
                        export_page(context.document(source.path, source.password),
                                    refs[i].index,
                                    refs[i].rotation,
                                    refs[i].adjust,
                                    options,
                                    file);
                    }
                }
                return trn(refs.size(), "Exported {} image to {}", "Exported {} images to {}", to_utf8(folder));
            });
}

ui::FireAndForget MainWindow::extract_embedded(std::vector<std::size_t> positions)
{
    if (positions.empty())
    {
        positions = targets();
    }
    if (positions.empty())
    {
        for (std::size_t i = 0; i < m_pages.size(); ++i)
        {
            positions.push_back(i);
        }
    }

    // The pages of each PDF; image files have nothing embedded
    std::map<std::size_t, std::vector<int>> pages;
    for (const PageRef& ref : page_refs(positions))
    {
        if (m_document.sources()[ref.source].kind == Source::Kind::Pdf)
        {
            pages[ref.source].push_back(ref.index);
        }
    }
    if (pages.empty())
    {
        report(tr("There are no PDF pages to extract images from"), ui::InfoBarSeverity::Warning);
        co_return;
    }

    const std::optional<std::filesystem::path> folder = ui::pick_folder(m_window, {.title = tr("Folder for the images")});
    if (!folder)
    {
        co_return;
    }

    // Files of the same name from different folders are numbered from the second on, or one would
    // overwrite the other's images. Windows doesn't tell case apart in file names.
    const auto same_name = [](std::wstring_view a, std::wstring_view b)
    {
        return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) ==
               CSTR_EQUAL;
    };
    const std::vector<Source>          sources = m_document.sources();
    std::vector<std::filesystem::path> names; // in the order of `pages`
    std::vector<std::filesystem::path> stems;
    for (const auto& [index, indices] : pages)
    {
        const std::filesystem::path stem = sources[index].file().stem();
        const auto                  same = std::ranges::count_if(stems,
                                                                 [&](const std::filesystem::path& other)
                                                                 { return same_name(other.native(), stem.native()); });
        stems.push_back(stem);
        names.push_back(same > 0 ? path_from_utf8(std::format("{}_{}", to_utf8(stem), same + 1)) : stem);
    }

    // The images are named <name>_p<page>_<n>, with an extension only extracting tells
    std::vector<std::filesystem::path> existing;
    std::error_code                    error;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(*folder, error))
    {
        const std::wstring file = entry.path().filename().native();
        for (const std::filesystem::path& name : names)
        {
            const std::wstring prefix = name.native() + L"_p";
            if (file.size() > prefix.size() && same_name(std::wstring_view(file).substr(0, prefix.size()), prefix) &&
                std::iswdigit(file[prefix.size()]))
            {
                // An image page's own file may have such a name, and writing over it would lose it
                for (const Source& source : sources)
                {
                    std::error_code ignored;
                    if (source.kind == Source::Kind::Image &&
                        (std::filesystem::equivalent(entry.path(), source.path, ignored) ||
                         std::filesystem::equivalent(entry.path(), source.file(), ignored)))
                    {
                        report(trf("{} is one of the open files, choose another folder", to_utf8(entry.path().filename())),
                               ui::InfoBarSeverity::Error);
                        co_return;
                    }
                }
                existing.push_back(entry.path());
                break;
            }
        }
    }
    if (std::optional<ui::Dialog> question = replace_dialog(existing, *folder))
    {
        if (co_await ui::show_dialog(m_window, std::move(*question)) != ui::DialogResult::Primary)
        {
            co_return;
        }
    }

    run_job(tr("Extracting images…"),
            [pages, sources, names, folder = *folder](RenderThread::Context& context)
            {
                std::size_t count = 0;
                std::size_t next  = 0;
                for (const auto& [index, indices] : pages)
                {
                    const Source& source = sources[index];
                    count += extract_images(context.document(source.path, source.password),
                                            indices,
                                            folder,
                                            to_utf8(names[next++]))
                                 .size();
                }
                return trn(count, "Extracted {} image to {}", "Extracted {} images to {}", to_utf8(folder));
            });
}

ui::FireAndForget MainWindow::run_job(std::string what, std::function<std::string(RenderThread::Context&)> job)
{
    if (m_busy.get())
    {
        report(tr("Still busy with the last task"), ui::InfoBarSeverity::Warning);
        co_return;
    }
    m_busy   = true;
    m_status = std::move(what);

    const ui::WindowRef      home   = m_window.ref();
    std::future<std::string> result = m_renderer.run(std::move(job));

    co_await ui::on_background();

    std::string message;
    std::string error;
    try
    {
        message = result.get();
    } catch (const std::exception& exception)
    {
        error = exception.what();
    }

    co_await ui::on_ui_thread(home);

    m_busy = false;
    if (error.empty())
    {
        report(std::move(message), ui::InfoBarSeverity::Success);
    }
    else
    {
        report(trf("Failed: {}", error), ui::InfoBarSeverity::Error);
    }
    update_title();
}

void MainWindow::report(std::string message, ui::InfoBarSeverity severity)
{
    m_message          = std::move(message);
    m_message_severity = severity;
    m_message_pages    = std::vector<std::uint64_t>{};
    m_message_open     = true;
}

void MainWindow::close_outdated_message()
{
    const auto gone = [this](std::uint64_t id) { return !std::ranges::contains(m_pages, id, &PageItem::id); };
    if (std::ranges::any_of(m_message_pages.get(), gone))
    {
        m_message_open = false;
    }
}

void MainWindow::update_title()
{
    std::set<std::filesystem::path> used;
    for (std::size_t i = 0; i < m_pages.size(); ++i)
    {
        if (const Source& source = m_document.sources()[m_pages[i].ref.source]; source.kind != Source::Kind::Blank)
        {
            used.insert(source.file());
        }
    }

    if (m_pages.size() == 0)
    {
        m_status = tr("No pages");
    }
    else
    {
        m_status = trf("{} from {}", trn(m_pages.size(), "{} page", "{} pages"), trn(used.size(), "{} file", "{} files"));
    }

    if (const std::filesystem::path file = first_file(); file.empty())
    {
        m_window.set_title(std::format("{}{}", m_unsaved.get() && m_pages.size() > 0 ? "*" : "", AppName));
    }
    else
    {
        m_window.set_title(std::format("{}{} - {}", m_unsaved.get() ? "*" : "", to_utf8(file.filename()), AppName));
    }
}

} // namespace pdfkram::app
