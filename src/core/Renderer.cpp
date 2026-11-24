#include "core/Renderer.hpp"

#include "core/ImageCodec.hpp"
#include "core/Straighten.hpp"
#include "core/Utf8.hpp"

import std;

namespace pdfkram
{

namespace
{

struct PageCloser
{
    void operator()(fpdf_page_t__* page) const
    {
        FPDF_ClosePage(page);
    }
};

struct BitmapCloser
{
    void operator()(fpdf_bitmap_t__* bitmap) const
    {
        FPDFBitmap_Destroy(bitmap);
    }
};

} // namespace

void render_page_bgra(const PdfiumDocument& document,
                      int                   index,
                      int                   rotation,
                      const RenderOptions&  options,
                      const PixelAllocator& allocate,
                      const PageAdjust&     adjust)
{
    const std::unique_ptr<fpdf_page_t__, PageCloser> page(FPDF_LoadPage(document.get(), index));
    if (!page)
    {
        throw std::runtime_error(std::format("Can't load page {}", index + 1));
    }

    if (!adjust.empty())
    {
        // The whole page unturned, at the scale the trimmed page needs, then straightened,
        // trimmed and turned in pixels
        const double width   = FPDF_GetPageWidthF(page.get());
        const double height  = FPDF_GetPageHeightF(page.get());
        const double trimmed = std::max(width * (1.0 - adjust.left - adjust.right),
                                        height * (1.0 - adjust.top - adjust.bottom));
        const double scale   = options.max_edge > 0 ? options.max_edge / std::max(1.0, trimmed)
                                                    : (options.dpi > 0.0 ? options.dpi : 96.0) / 72.0;
        Image        whole{.width  = std::max(1, static_cast<int>(std::lround(width * scale))),
                           .height = std::max(1, static_cast<int>(std::lround(height * scale)))};
        whole.rgba.resize(static_cast<std::size_t>(whole.width) * static_cast<std::size_t>(whole.height) * 4);
        const std::unique_ptr<fpdf_bitmap_t__, BitmapCloser> bitmap(
            FPDFBitmap_CreateEx(whole.width, whole.height, FPDFBitmap_BGRA, whole.rgba.data(), whole.width * 4));
        if (!bitmap)
        {
            throw std::runtime_error(std::format("Can't allocate a {} x {} bitmap", whole.width, whole.height));
        }
        FPDFBitmap_FillRect(bitmap.get(), 0, 0, whole.width, whole.height, 0xFFFF'FFFF);
        FPDF_RenderPageBitmap(bitmap.get(), page.get(), 0, 0, whole.width, whole.height, 0, FPDF_ANNOT);

        const Image                   done   = rotate_image(adjust_image(whole, adjust), normalize_rotation(rotation));
        const std::span<std::uint8_t> pixels = allocate(done.width, done.height);
        if (pixels.size() < done.rgba.size())
        {
            throw std::runtime_error(std::format("Can't allocate a {} x {} bitmap", done.width, done.height));
        }
        std::copy(done.rgba.begin(), done.rgba.end(), pixels.begin());
        return;
    }

    // The size already includes the page's own rotation
    double    width  = FPDF_GetPageWidthF(page.get());
    double    height = FPDF_GetPageHeightF(page.get());
    const int turns  = ((rotation / 90) % 4 + 4) % 4;
    if (turns % 2 == 1)
    {
        std::swap(width, height);
    }

    const double scale        = options.max_edge > 0 ? options.max_edge / std::max(width, height)
                                                     : (options.dpi > 0.0 ? options.dpi : 96.0) / 72.0;
    const int    pixel_width  = std::max(1, static_cast<int>(std::lround(width * scale)));
    const int    pixel_height = std::max(1, static_cast<int>(std::lround(height * scale)));

    const std::span<std::uint8_t> pixels = allocate(pixel_width, pixel_height);
    if (pixels.size() < static_cast<std::size_t>(pixel_width) * static_cast<std::size_t>(pixel_height) * 4)
    {
        throw std::runtime_error(std::format("Can't allocate a {} x {} bitmap", pixel_width, pixel_height));
    }

    // Rendered onto opaque white, every pixel stays opaque, so the colors count as premultiplied too
    const std::unique_ptr<fpdf_bitmap_t__, BitmapCloser> bitmap(
        FPDFBitmap_CreateEx(pixel_width, pixel_height, FPDFBitmap_BGRA, pixels.data(), pixel_width * 4));
    if (!bitmap)
    {
        throw std::runtime_error(std::format("Can't allocate a {} x {} bitmap", pixel_width, pixel_height));
    }
    FPDFBitmap_FillRect(bitmap.get(), 0, 0, pixel_width, pixel_height, 0xFFFF'FFFF);
    FPDF_RenderPageBitmap(bitmap.get(), page.get(), 0, 0, pixel_width, pixel_height, turns, FPDF_ANNOT);
}

Image render_middle(const PdfiumDocument& document, int index, double dpi, int width, int height)
{
    const std::unique_ptr<fpdf_page_t__, PageCloser> page(FPDF_LoadPage(document.get(), index));
    if (!page)
    {
        throw std::runtime_error(std::format("Can't load page {}", index + 1));
    }

    // The whole page's size in pixels, of which only the window gets a bitmap
    const double scale       = dpi / 72.0;
    const int    page_width  = std::max(1, static_cast<int>(std::lround(FPDF_GetPageWidthF(page.get()) * scale)));
    const int    page_height = std::max(1, static_cast<int>(std::lround(FPDF_GetPageHeightF(page.get()) * scale)));
    Image        image{.width = std::min(width, page_width), .height = std::min(height, page_height)};
    image.rgba.resize(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) * 4);

    const std::unique_ptr<fpdf_bitmap_t__, BitmapCloser> bitmap(
        FPDFBitmap_CreateEx(image.width, image.height, FPDFBitmap_BGRA, image.rgba.data(), image.width * 4));
    if (!bitmap)
    {
        throw std::runtime_error(std::format("Can't allocate a {} x {} bitmap", image.width, image.height));
    }
    FPDFBitmap_FillRect(bitmap.get(), 0, 0, image.width, image.height, 0xFFFF'FFFF);
    // Drawn shifted up and left, so the middle lands in the bitmap and PDFium clips the rest
    FPDF_RenderPageBitmap(bitmap.get(),
                          page.get(),
                          -(page_width - image.width) / 2,
                          -(page_height - image.height) / 2,
                          page_width,
                          page_height,
                          0,
                          FPDF_ANNOT);
    for (std::size_t i = 0; i < image.rgba.size(); i += 4)
    {
        std::swap(image.rgba[i], image.rgba[i + 2]);
    }
    return image;
}

Image render_page(const PdfiumDocument& document, int index, int rotation, const RenderOptions& options, const PageAdjust& adjust)
{
    Image image;
    render_page_bgra(
        document,
        index,
        rotation,
        options,
        [&](int width, int height)
        {
            image.width  = width;
            image.height = height;
            image.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
            return std::span<std::uint8_t>(image.rgba);
        },
        adjust);
    for (std::size_t i = 0; i < image.rgba.size(); i += 4)
    {
        std::swap(image.rgba[i], image.rgba[i + 2]);
    }
    return image;
}

const PdfiumDocument& RenderThread::Context::document(const std::filesystem::path& path, const std::string& password)
{
    if (m_blocked.contains(path))
    {
        throw FileBlocked(std::format("{} is being saved", to_utf8(path)));
    }

    // Other programs may write to the file while it's open, and PDFium would mix the old with the new
    std::error_code                       error;
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(path, error);
    const std::uintmax_t                  size = error ? 0 : std::filesystem::file_size(path, error);

    auto it = m_documents.find(path);
    if (it != m_documents.end() && !error && (it->second.time != time || it->second.size != size))
    {
        m_documents.erase(it);
        it = m_documents.end();
    }
    if (it == m_documents.end())
    {
        it = m_documents
                 .emplace(path,
                          OpenDocument{.document = PdfiumDocument(path, password.empty() ? nullptr : password.c_str()),
                                       .time     = time,
                                       .size     = size})
                 .first;
    }
    return it->second.document;
}

void RenderThread::Context::close(const std::filesystem::path& path)
{
    m_documents.erase(path);
}

void RenderThread::Context::close_all()
{
    m_documents.clear();
}

void RenderThread::Context::block(const std::filesystem::path& path)
{
    close(path);
    m_blocked.insert(path);
}

void RenderThread::Context::unblock(const std::filesystem::path& path)
{
    m_blocked.erase(path);
}

RenderThread::RenderThread(std::chrono::milliseconds idle_close) :
    m_idle_close(idle_close),
    m_thread([this](std::stop_token stop) { work(stop); })
{
}

RenderThread::~RenderThread()
{
    m_thread.request_stop();
    m_wake.notify_all();
}

std::future<Image> RenderThread::render(std::filesystem::path path, int index, int rotation, RenderOptions options, std::string password)
{
    return run([path = std::move(path), index, rotation, options, password = std::move(password)](Context& context)
               { return render_page(context.document(path, password), index, rotation, options); });
}

void RenderThread::drop_droppable()
{
    std::vector<Queued> dropped;
    {
        const std::lock_guard lock(m_mutex);
        const auto kept = std::ranges::stable_partition(m_jobs, [](const Queued& queued) { return !queued.droppable; });
        std::ranges::move(kept, std::back_inserter(dropped));
        m_jobs.erase(kept.begin(), kept.end());
    }
    // Destroying the jobs outside the lock breaks their promises
}

void RenderThread::enqueue(std::function<void(Context&)> job, Queue where)
{
    {
        const std::lock_guard lock(m_mutex);
        Queued                queued{.job = std::move(job), .droppable = where == Queue::Droppable};
        if (where == Queue::First)
        {
            m_jobs.push_front(std::move(queued));
        }
        else
        {
            m_jobs.push_back(std::move(queued));
        }
    }
    m_wake.notify_one();
}

void RenderThread::work(std::stop_token stop)
{
    Context    context;
    const auto queued = [this] { return !m_jobs.empty(); };
    while (true)
    {
        std::function<void(Context&)> job;
        {
            std::unique_lock lock(m_mutex);
            // The waits return true while jobs are left, also once the thread should stop
            const bool busy = m_wake.wait_for(lock, stop, m_idle_close, queued);
            if (stop.stop_requested())
            {
                break;
            }
            if (!busy)
            {
                // Nothing to do for a while: let go of the files, so other programs can replace
                // them. Opening one again costs little next to rendering.
                lock.unlock();
                context.close_all();
                lock.lock();
                if (!m_wake.wait(lock, stop, queued) || stop.stop_requested())
                {
                    break;
                }
            }
            job = std::move(m_jobs.front().job);
            m_jobs.pop_front();
        }
        job(context);
    }
    // Jobs still queued get destroyed with the thread, which breaks their promises, before the
    // context and with it PDFium go away
    const std::lock_guard lock(m_mutex);
    m_jobs.clear();
}

} // namespace pdfkram
