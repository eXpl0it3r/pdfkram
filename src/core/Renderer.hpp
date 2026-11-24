#pragma once

#include "core/Document.hpp"
#include "core/Pdfium.hpp"

import std;

namespace pdfkram
{

/// Pixels, 4 bytes each in R, G, B, A order, row after row
struct Image
{
    int                       width  = 0;
    int                       height = 0;
    std::vector<std::uint8_t> rgba;
};

struct RenderOptions
{
    double dpi      = 0.0; ///< Pixels per inch, used when max_edge is 0
    int    max_edge = 0;   ///< Fits the page into a square this many pixels wide
};

/// Renders one page with its annotations on white. `rotation` (0, 90, 180, 270) turns it clockwise
/// on top of the page's own rotation, after `adjust` straightened and trimmed it. The size options
/// apply to the page as it comes out. Throws std::runtime_error.
[[nodiscard]] Image render_page(const PdfiumDocument& document,
                                int                   index,
                                int                   rotation,
                                const RenderOptions&  options,
                                const PageAdjust&     adjust = {});

/// The middle `width` x `height` pixels of a page rendered at `dpi`, the whole page when it's
/// smaller, without rendering the rest. Throws std::runtime_error.
[[nodiscard]] Image render_middle(const PdfiumDocument& document, int index, double dpi, int width, int height);

/// Gives the bytes to render a `width` x `height` page into, 4 per pixel and `width * 4` per row
using PixelAllocator = std::function<std::span<std::uint8_t>(int width, int height)>;

/// Renders like render_page(), but in PDFium's own layout: B, G, R, A, opaque, into the bytes
/// `allocate` gives, so a caller that shows them in that layout needs no pass over the pixels
void render_page_bgra(const PdfiumDocument& document,
                      int                   index,
                      int                   rotation,
                      const RenderOptions&  options,
                      const PixelAllocator& allocate,
                      const PageAdjust&     adjust = {});

/// Thrown for a file that's blocked while a save replaces it
class FileBlocked : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// A thread that owns PDFium, since PDFium may only be used from one thread. Jobs run in the order
/// they're queued, each with access to the documents opened so far.
class RenderThread
{
public:
    class Context
    {
    public:
        /// Opens the file on first use and keeps it open, until another program changes it. Throws
        /// FileBlocked for a blocked file.
        const PdfiumDocument& document(const std::filesystem::path& path, const std::string& password = {});
        void                  close(const std::filesystem::path& path);
        void                  close_all();

        /// Closes the file and keeps it closed until unblock(), e.g. while a save replaces it
        void block(const std::filesystem::path& path);
        void unblock(const std::filesystem::path& path);

    private:
        struct OpenDocument
        {
            PdfiumDocument                  document;
            std::filesystem::file_time_type time; ///< Of the file when it was opened
            std::uintmax_t                  size = 0;
        };

        PdfiumLibrary                                 m_library;
        std::map<std::filesystem::path, OpenDocument> m_documents;
        std::set<std::filesystem::path>               m_blocked;
    };

    /// Closes the open files once no job came for `idle_close`
    explicit RenderThread(std::chrono::milliseconds idle_close = std::chrono::seconds(3));
    ~RenderThread();

    RenderThread(const RenderThread&)            = delete;
    RenderThread& operator=(const RenderThread&) = delete;

    /// Queues `job` and returns a future for its result. A job that throws hands the exception to
    /// the future.
    template <typename Job>
    auto run(Job job) -> std::future<decltype(job(std::declval<Context&>()))>
    {
        return queue(std::move(job), Queue::Last);
    }

    /// run(), ahead of the jobs already waiting
    template <typename Job>
    auto run_first(Job job) -> std::future<decltype(job(std::declval<Context&>()))>
    {
        return queue(std::move(job), Queue::First);
    }

    /// run(), for a job that drop_droppable() may throw away before it starts, e.g. a thumbnail
    template <typename Job>
    auto run_droppable(Job job) -> std::future<decltype(job(std::declval<Context&>()))>
    {
        return queue(std::move(job), Queue::Droppable);
    }

    std::future<Image> render(std::filesystem::path path,
                              int                   index,
                              int                   rotation,
                              RenderOptions         options,
                              std::string           password = {});

    /// Drops the jobs from run_droppable() that haven't started yet; their futures report
    /// std::future_errc::broken_promise. Every other job still runs.
    void drop_droppable();

private:
    enum class Queue
    {
        Last,
        First,
        Droppable,
    };

    struct Queued
    {
        std::function<void(Context&)> job;
        bool                          droppable = false;
    };

    template <typename Job>
    auto queue(Job job, Queue where) -> std::future<decltype(job(std::declval<Context&>()))>
    {
        using Result = decltype(job(std::declval<Context&>()));
        auto task    = std::make_shared<std::packaged_task<Result(Context&)>>(std::move(job));
        auto future  = task->get_future();
        enqueue([task](Context& context) { (*task)(context); }, where);
        return future;
    }

    void enqueue(std::function<void(Context&)> job, Queue where);
    void work(std::stop_token stop);

    std::chrono::milliseconds   m_idle_close;
    std::mutex                  m_mutex;
    std::condition_variable_any m_wake;
    std::deque<Queued>          m_jobs;
    std::jthread                m_thread;
};

} // namespace pdfkram
