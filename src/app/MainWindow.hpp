#pragma once

#include "app/App.hpp"
#include "app/Settings.hpp"
#include "core/Compressor.hpp"
#include "core/Document.hpp"
#include "core/Renderer.hpp"

import std;

import winui;

namespace pdfkram::app
{

/// Shared by the copies of a page in the history and the render job that fills it in
struct Thumbnail
{
    ui::Property<ui::ImageSource> image;
    int                           requested_rotation = -1; ///< Of the last render asked for, -1 before the first
    PageAdjust                    requested_adjust;
    int                           requested_edge = 0; ///< Pixels of the longer edge of the last render asked for
    /// m_render_round when asked for, a render from an older round was dropped
    std::uint64_t requested_round = 0;
    int           shown_rotation  = -1; ///< Of the render in `image`
    PageAdjust    shown_adjust;
    int           shown_edge = 0;
};

struct PageItem
{
    std::uint64_t              id = 0;
    PageRef                    ref;
    std::shared_ptr<Thumbnail> thumbnail = std::make_shared<Thumbnail>();

    friend bool operator==(const PageItem& a, const PageItem& b)
    {
        return a.id == b.id;
    }
};

/// The pages in their order at one point in time: what undo goes back to
using PageList = std::vector<PageItem>;

struct ComparePreview;

class MainWindow
{
public:
    MainWindow(const std::vector<std::filesystem::path>& files, StartTask task);
    ~MainWindow();

    int run();

private:
    ui::Spec                  build_content();
    ui::Spec                  build_tile(PageItem& item);
    std::vector<ui::MenuItem> tile_menu(const PageItem& item);

    /// Adds the pages of `files` before position `at`, at the end by default
    void add_files(const std::vector<std::filesystem::path>& files,
                   std::size_t                               at = std::numeric_limits<std::size_t>::max());
    void open_files();
    /// Starts over with `files`: a new document with no history and nothing unsaved
    void new_document(const std::vector<std::filesystem::path>& files);
    void start(StartTask task);
    /// The jump list, the buttons under the taskbar preview and the taskbar's progress bar
    void set_up_taskbar();
    void remove_all();
    void set_tile_size(double size);
    /// Pixels of the longer edge thumbnails get rendered at for the tile size
    [[nodiscard]] int thumbnail_edge() const;
    void              request_thumbnail(PageItem& item);
    /// Drops the thumbnail renders still queued and asks for every thumbnail again
    void rerender_thumbnails();

    /// The selected positions, or the position of `item` when it isn't part of the selection
    [[nodiscard]] std::vector<std::size_t> targets(const PageItem* item = nullptr) const;
    /// The ids of the pages at `positions`, to find them again after a dialog, during which a page
    /// still on its way may land and move the others
    [[nodiscard]] std::vector<std::uint64_t> ids_of(const std::vector<std::size_t>& positions) const;
    /// Where the pages with `ids` are now, in the order of `ids`, without the ones that are gone
    [[nodiscard]] std::vector<std::size_t> positions_of(const std::vector<std::uint64_t>& ids) const;
    [[nodiscard]] std::vector<PageRef>     page_refs(const std::vector<std::size_t>& positions) const;
    /// The question whether to replace the `files` that are already there, nothing when none are
    [[nodiscard]] static std::optional<ui::Dialog> replace_dialog(const std::vector<std::filesystem::path>& files,
                                                                  const std::filesystem::path&              folder);
    [[nodiscard]] std::vector<PageRef>             all_page_refs() const;

    // ---- history: every change to the pages within one turn of the message loop is one step ----
    [[nodiscard]] PageList page_list() const;
    /// Records the change m_pages saw since the last step
    void settle();
    void undo();
    void redo();
    void restore(PageList pages);
    /// Forgets the steps and takes the pages as they are as saved
    void reset_history();
    void update_history();
    /// Asks to save unsaved changes before the window closes
    ui::Decision closing();

    // ---- the page view ----
    [[nodiscard]] std::string page_label(const PageItem& item) const;
    void                      open_view(std::size_t position);
    void                      close_view();
    /// Shows the page `step` pages away from the one shown
    void step_view(std::ptrdiff_t step);
    /// Shows the page at m_view_position again, after it or the pages changed
    void         refresh_view();
    void         render_view(int edge);
    ui::Handling view_key(const ui::KeyEvent& e);
    ui::Handling view_wheel(const ui::PointerEvent& e);

    // ---- files dragged in from outside ----
    /// A drop band for files, at the top (start) or the bottom (end) of the pages
    [[nodiscard]] std::unique_ptr<ui::Element> drop_band(bool start);

    void rotate(const std::vector<std::size_t>& positions, int degrees);
    /// The positions a command works on: the selection when it has `minimum` pages or more, else all
    [[nodiscard]] std::vector<std::size_t> selection_or_all(std::size_t minimum = 1) const;
    ui::FireAndForget                      interleave();
    ui::FireAndForget                      straighten(std::vector<std::size_t> positions = {});
    /// Selects the pages among the selection, or all, that show next to nothing
    ui::FireAndForget find_blank();
    /// Puts a blank page at the end, as large as the last page, or A4 when there's none
    void add_blank();
    /// Puts a blank page as large as the page with this id before or after it
    ui::FireAndForget insert_blank(std::uint64_t id, bool after);
    /// Puts the page at `position` on the clipboard as a picture
    ui::FireAndForget copy_image(std::size_t position);
    /// Takes the straightening and trimming off the pages at `positions`
    void remove_adjust(const std::vector<std::size_t>& positions);
    /// Lets the images of the pages at `positions` (the selection, or all, when empty) be compressed
    /// when saving; with `save`, compresses them all alike and saves right away instead
    ui::FireAndForget compress(std::vector<std::size_t> positions = {}, bool save = false);
    /// Leaves the images of the pages at `positions` as they are when saving
    void remove_compression(const std::vector<std::size_t>& positions);
    /// Selects the pages with these ids, wherever they are now
    void select_pages(const std::vector<std::uint64_t>& ids);
    /// Renders the page at `position` as it is and compressed with `options` into `preview`
    void update_compare(const std::shared_ptr<ComparePreview>& preview, std::size_t position, const CompressOptions& options);
    void remove(std::vector<std::size_t> positions);
    void duplicate(const std::vector<std::size_t>& positions);

    /// `whole` says the pages are all of them, so saving them saves the changes
    ui::FireAndForget save_as(std::vector<PageRef> pages, bool whole = false);
    ui::FireAndForget split();
    /// Without positions, the selection, or every page when nothing is selected
    ui::FireAndForget export_images(std::vector<std::size_t> positions = {});
    ui::FireAndForget extract_embedded(std::vector<std::size_t> positions = {});
    /// Runs `job` on the render thread while showing that the window is busy, then reports
    ui::FireAndForget run_job(std::string what, std::function<std::string(RenderThread::Context&)> job);
    ui::FireAndForget compress_as();
    ui::FireAndForget about();
    ui::FireAndForget write(std::vector<std::filesystem::path> outputs,
                            std::vector<std::vector<PageRef>>  parts,
                            std::optional<CompressOptions>     compression = {},
                            bool                               whole       = false);

    /// The name outputs get suggested from: the first file's
    [[nodiscard]] std::string document_name() const;
    /// The file of the first page that has one, empty when none has
    [[nodiscard]] std::filesystem::path first_file() const;

    void report(std::string message, ui::InfoBarSeverity severity = ui::InfoBarSeverity::Informational);
    /// Closes the message once a page it names is gone
    void close_outdated_message();
    void update_title();

    // Declared before m_window, which binds its taskbar progress to them
    ui::Property<bool>                  m_busy{false};
    ui::Property<std::optional<double>> m_progress; ///< 0 to 100, unset while it isn't known

    ui::Window                               m_window;
    Document                                 m_document; ///< Holds the sources; the page order lives in m_pages
    ui::ObservableVector<PageItem>           m_pages;
    ui::Control<ui::TileView<PageItem>>      m_grid;
    ui::Property<std::vector<std::size_t>>   m_selection;
    ui::Property<std::string>                m_status;
    ui::Property<std::string>                m_message;
    ui::Property<bool>                       m_message_open{false};
    ui::Property<ui::InfoBarSeverity>        m_message_severity{ui::InfoBarSeverity::Informational};
    ui::Property<std::vector<std::uint64_t>> m_message_pages; ///< The pages the message is about, for its Select button
    ui::Property<double>                     m_tile_size;
    ui::Property<bool>                       m_fast_web{false}; ///< Settings::writing, for the Save menu
    ui::Property<bool>                       m_remove_metadata{false};
    ui::Subscription                         m_scale_changed;

    // History
    ui::Subscription      m_pages_changed;
    PageList              m_committed; ///< The pages after the last step
    PageList              m_saved;     ///< The pages as last opened or saved
    std::vector<PageList> m_undo;
    std::vector<PageList> m_redo;
    bool                  m_restoring        = false; ///< Undo and redo change m_pages themselves
    bool                  m_settle_pending   = false;
    bool                  m_close_after_save = false;
    ui::Property<bool>    m_can_undo{false};
    ui::Property<bool>    m_can_redo{false};
    ui::Property<bool>    m_unsaved{false};

    // Files dragged in from outside
    ui::Property<bool> m_start_band_hot{false};
    ui::Property<bool> m_end_band_hot{false};

    // The page view
    ui::Control<ui::Grid>         m_view;
    ui::Property<bool>            m_viewing{false};
    ui::Property<ui::ImageSource> m_view_image;
    ui::Property<std::string>     m_view_title;
    ui::Property<float>           m_view_zoom{1.0f};
    std::size_t                   m_view_position = 0;
    std::uint64_t                 m_view_id       = 0; ///< The page shown, 0 for none
    int                           m_view_rotation = 0;
    PageAdjust                    m_view_adjust;
    int                           m_view_edge    = 0; ///< Pixels of the longer edge of the render shown or coming
    std::uint64_t                 m_view_render  = 0; ///< Counts renders, so a late one is dropped
    std::uint64_t                 m_next_id      = 1;
    std::uint64_t                 m_render_round = 0; ///< Counts the drops of queued thumbnail renders
    Settings                      m_settings;
    /// Copies of files a save replaced while the pages had changed, which the pages now come from
    std::vector<std::filesystem::path> m_source_copies;
    RenderThread                       m_renderer;
};

} // namespace pdfkram::app
