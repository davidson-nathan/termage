#ifndef TERMAGE_CONTEXT_HPP
#define TERMAGE_CONTEXT_HPP

#include <termage/animation.hpp>
#include <termage/config.hpp>
#include <termage/image.hpp>
#include <termage/placement.hpp>
#include <termage/result.hpp>
#include <termage/types.hpp>

#include <cstddef>
#include <utility>

namespace termage
{

class Context;

struct Origin
{
    uint32_t col = 0;
    uint32_t row = 0;
    bool preserveCursor = false;
    bool synchronizedOutput = false;

    [[nodiscard]] termage_origin ToC() const noexcept
    {
        termage_origin out{};
        out.col = col;
        out.row = row;
        out.preserve_cursor = preserveCursor ? 1 : 0;
        out.synchronized_output = synchronizedOutput ? 1 : 0;
        return out;
    }
};

struct SurfaceOptions
{
    Origin origin{};
    Placement placement{};
};

struct SurfaceStats
{
    uint64_t frames = 0;
    uint64_t bytesWritten = 0;
    uint64_t writeNs = 0;
    uint64_t packets = 0;
};

class Surface
{
  public:
    Surface() noexcept = default;
    Surface(Surface &&other) noexcept;
    Surface &operator=(Surface &&other) noexcept;
    Surface(const Surface &) = delete;
    Surface &operator=(const Surface &) = delete;
    ~Surface()
    {
        (void)Reset();
    }

    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_surface != nullptr;
    }
    [[nodiscard]] Status Present(const termage_frame_view &view) noexcept
    {
        return m_surface == nullptr ? Status::InvalidArgument
                                    : FromCStatus(termage_surface_present(m_surface, &view));
    }
    [[nodiscard]] Status PresentAtGeneration(const termage_frame_view &view, uint64_t generation) noexcept
    {
        return m_surface == nullptr ? Status::InvalidArgument
            : FromCStatus(termage_surface_present_generation(m_surface, &view, generation));
    }
    [[nodiscard]] Result<uint32_t> GetCaps() const noexcept
    {
        uint32_t caps = 0;
        const auto status = termage_surface_get_caps(m_surface, &caps);
        return status == TERMAGE_STATUS_OK ? Result<uint32_t>(caps) : Result<uint32_t>(FromCStatus(status));
    }
    [[nodiscard]] Result<termage_rect> GetDamage() const noexcept
    {
        termage_rect damage{};
        const auto status = termage_surface_get_damage(m_surface, &damage);
        return status == TERMAGE_STATUS_OK ? Result<termage_rect>(damage) : Result<termage_rect>(FromCStatus(status));
    }
    [[nodiscard]] Status AckDamage() noexcept
    {
        return FromCStatus(termage_surface_ack_damage(m_surface));
    }
    [[nodiscard]] Status SetCellSize(uint32_t width, uint32_t height) noexcept
    {
        return FromCStatus(termage_surface_set_cell_size(m_surface, width, height));
    }
    [[nodiscard]] Result<uint64_t> GetGeneration() const noexcept
    {
        uint64_t generation = 0;
        const auto status = termage_surface_get_generation(m_surface, &generation);
        return status == TERMAGE_STATUS_OK ? Result<uint64_t>(generation) : Result<uint64_t>(FromCStatus(status));
    }
    [[nodiscard]] Status Draw(const Image &image) noexcept
    {
        return m_surface == nullptr || !image.IsValid()
                   ? Status::InvalidArgument
                   : FromCStatus(termage_surface_draw(m_surface, image.Get()));
    }
    [[nodiscard]] Status Configure(const SurfaceOptions &options) noexcept
    {
        if (m_surface == nullptr)
            return Status::InvalidArgument;
        const auto origin = options.origin.ToC();
        const auto placement = options.placement.ToC();
        return FromCStatus(termage_surface_configure(m_surface, &origin, &placement));
    }
    [[nodiscard]] Status SetOcclusions(const termage_rect *rects, size_t count) noexcept
    {
        return m_surface == nullptr
                   ? Status::InvalidArgument
                   : FromCStatus(termage_surface_set_occlusions(m_surface, rects, count));
    }
    [[nodiscard]] Status ClearOcclusions() noexcept
    {
        return m_surface == nullptr
                   ? Status::InvalidArgument
                   : FromCStatus(termage_surface_set_occlusions(m_surface, nullptr, 0));
    }
    [[nodiscard]] Status SetLayer(Layer layer) noexcept
    {
        return m_surface == nullptr
                   ? Status::InvalidArgument
                   : FromCStatus(termage_surface_set_layer(m_surface, layer.ToC()));
    }
    [[nodiscard]] Status Clear() noexcept
    {
        return m_surface == nullptr ? Status::InvalidArgument
                                    : FromCStatus(termage_surface_clear(m_surface));
    }
    [[nodiscard]] Result<SurfaceStats> GetStats() const noexcept
    {
        if (m_surface == nullptr)
            return Result<SurfaceStats>(Status::InvalidArgument);
        termage_surface_stats stats{};
        const auto status = termage_surface_get_stats(m_surface, &stats);
        if (status != TERMAGE_STATUS_OK)
            return Result<SurfaceStats>(FromCStatus(status));
        return Result<SurfaceStats>(
            SurfaceStats{stats.frames, stats.bytes_written, stats.write_ns, stats.packets});
    }
    [[nodiscard]] Status Close() noexcept
    {
        return Reset();
    }

  private:
    friend class Context;
    explicit Surface(termage_surface *surface) noexcept : m_surface(surface)
    {
    }
    Status Reset() noexcept;
    void Attach(Context *parent) noexcept;
    void Detach() noexcept;
    termage_surface *m_surface = nullptr;
    Context *m_parent = nullptr;
    Surface **m_link = nullptr;
    Surface *m_next = nullptr;
};

/* ------------------------------ Context ------------------------------- */

class Context
{
  public:
    Context() noexcept = default;

    Context(Context &&other) noexcept
        : m_context(other.m_context), m_animations(other.m_animations), m_surfaces(other.m_surfaces)
    {
        if (m_animations != nullptr)
        {
            m_animations->m_link = &m_animations;
            for (Animation *animation = m_animations; animation != nullptr;
                 animation = animation->m_next)
            {
                animation->m_context = this;
            }
        }
        other.m_context = nullptr;
        other.m_animations = nullptr;
        if (m_surfaces != nullptr)
        {
            m_surfaces->m_link = &m_surfaces;
            for (Surface *surface = m_surfaces; surface != nullptr; surface = surface->m_next)
                surface->m_parent = this;
        }
        other.m_surfaces = nullptr;
    }

    Context &operator=(Context &&other) noexcept
    {
        if (this != &other)
        {
            Reset();
            m_context = other.m_context;
            m_animations = other.m_animations;
            m_surfaces = other.m_surfaces;
            if (m_animations != nullptr)
            {
                m_animations->m_link = &m_animations;
                for (Animation *animation = m_animations; animation != nullptr;
                     animation = animation->m_next)
                {
                    animation->m_context = this;
                }
            }
            other.m_context = nullptr;
            other.m_animations = nullptr;
            if (m_surfaces != nullptr)
            {
                m_surfaces->m_link = &m_surfaces;
                for (Surface *surface = m_surfaces; surface != nullptr; surface = surface->m_next)
                    surface->m_parent = this;
            }
            other.m_surfaces = nullptr;
        }
        return *this;
    }

    Context(const Context &) = delete;
    Context &operator=(const Context &) = delete;

    ~Context()
    {
        Reset();
    }

    [[nodiscard]] static Result<Context> Create() noexcept
    {
        return Create(Config{});
    }

    [[nodiscard]] static Result<Context> Create(const Config &config) noexcept
    {
        termage_context *handle = nullptr;
        const termage_config cConfig = config.ToC();
        const termage_status status = termage_context_create(&handle, &cConfig);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Context>(FromCStatus(status));
        }

        if (handle == nullptr)
        {
            return Result<Context>(Status::OutOfMemory);
        }

        return Result<Context>(Context(handle));
    }

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return m_context != nullptr;
    }

    [[nodiscard]] bool IsValid() const noexcept
    {
        return m_context != nullptr;
    }

    [[nodiscard]] Result<Protocol> GetProtocol() const noexcept
    {
        if (m_context == nullptr)
        {
            return Result<Protocol>(Status::InvalidArgument);
        }

        termage_protocol protocol = TERMAGE_PROTOCOL_NONE;
        const termage_status status = termage_context_get_protocol(m_context, &protocol);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Protocol>(FromCStatus(status));
        }

        return Result<Protocol>(FromCProtocol(protocol));
    }

    [[nodiscard]] Result<uint32_t> GetLayerCapabilities() const noexcept
    {
        if (m_context == nullptr)
        {
            return Result<uint32_t>(Status::InvalidArgument);
        }

        uint32_t caps = 0;
        const termage_status status = termage_context_get_layer_caps(m_context, &caps);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<uint32_t>(FromCStatus(status));
        }

        return Result<uint32_t>(caps);
    }

    [[nodiscard]] Result<CellMetrics> GetCellMetrics() const noexcept
    {
        if (m_context == nullptr)
        {
            return Result<CellMetrics>(Status::InvalidArgument);
        }

        termage_cell_metrics metrics{};
        const termage_status status = termage_context_get_cell_metrics(m_context, &metrics);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<CellMetrics>(FromCStatus(status));
        }

        return Result<CellMetrics>(CellMetrics::FromC(metrics));
    }

    [[nodiscard]] Status Detect(int ttyFd) noexcept
    {
        if (m_context == nullptr)
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_detect(m_context, ttyFd));
    }

    [[nodiscard]] Status ProbeBegin() noexcept
    {
        if (m_context == nullptr)
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_probe_begin(m_context));
    }

    [[nodiscard]] Status ProbeFeed(const void *data, std::size_t size) noexcept
    {
        if (m_context == nullptr)
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_probe_feed(m_context, data, size));
    }

    [[nodiscard]] Result<Protocol> ProbeEnd() noexcept
    {
        if (m_context == nullptr)
        {
            return Result<Protocol>(Status::InvalidArgument);
        }

        termage_protocol protocol = TERMAGE_PROTOCOL_NONE;
        const termage_status status = termage_probe_end(m_context, &protocol);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Protocol>(FromCStatus(status));
        }

        return Result<Protocol>(FromCProtocol(protocol));
    }

    [[nodiscard]] Status ProbeReadPassthrough(void *data, std::size_t capacity,
                                              std::size_t *size) noexcept
    {
        if (m_context == nullptr)
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_probe_read_passthrough(m_context, data, capacity, size));
    }

    [[nodiscard]] Result<Image> Load(const void *data, std::size_t size) noexcept
    {
        return LoadImage(termage_image_load, data, size);
    }

    [[nodiscard]] Result<Image> LoadFile(const char *path) noexcept
    {
        return LoadImagePath(termage_image_load_file, path);
    }

    [[nodiscard]] Result<Image> LoadPng(const void *data, std::size_t size) noexcept
    {
        return LoadImage(termage_image_load_png, data, size);
    }

    [[nodiscard]] Result<Image> LoadPngFile(const char *path) noexcept
    {
        return LoadImagePath(termage_image_load_png_file, path);
    }

    [[nodiscard]] Result<Image> LoadJpeg(const void *data, std::size_t size) noexcept
    {
        return LoadImage(termage_image_load_jpeg, data, size);
    }

    [[nodiscard]] Result<Image> LoadWebp(const void *data, std::size_t size) noexcept
    {
        return LoadImage(termage_image_load_webp, data, size);
    }

    [[nodiscard]] Result<Image> LoadGif(const void *data, std::size_t size) noexcept
    {
        return LoadImage(termage_image_load_gif, data, size);
    }

    [[nodiscard]] Result<Image> CreateRgba(const uint8_t *rgba, uint32_t width, uint32_t height,
                                           uint32_t stride) noexcept
    {
        if (m_context == nullptr)
        {
            return Result<Image>(Status::InvalidArgument);
        }

        termage_image *handle = nullptr;
        const termage_status status =
            termage_image_create_rgba(m_context, rgba, width, height, stride, &handle);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Image>(FromCStatus(status));
        }

        if (handle == nullptr)
        {
            return Result<Image>(Status::OutOfMemory);
        }

        return Result<Image>(Image(handle));
    }

    [[nodiscard]] Result<Animation> CreateAnimation() noexcept
    {
        if (m_context == nullptr)
        {
            return Result<Animation>(Status::InvalidArgument);
        }

        termage_animation *handle = nullptr;
        const termage_status status = termage_animation_create(m_context, &handle);
        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Animation>(FromCStatus(status));
        }

        if (handle == nullptr)
        {
            return Result<Animation>(Status::OutOfMemory);
        }

        Animation animation(handle);
        animation.Attach(this);
        return Result<Animation>(std::move(animation));
    }

    [[nodiscard]] Result<Surface> CreateSurfaceWithPolicy(const SurfaceOptions &options,
                                                         const termage_surface_options &policy) noexcept
    {
        if (m_context == nullptr)
            return Result<Surface>(Status::InvalidArgument);
        const auto origin = options.origin.ToC();
        const auto placement = options.placement.ToC();
        termage_surface *handle = nullptr;
        const auto status = termage_surface_create_ex(m_context, &origin, &placement, &policy, &handle);
        if (status != TERMAGE_STATUS_OK)
            return Result<Surface>(FromCStatus(status));
        if (handle == nullptr)
            return Result<Surface>(Status::OutOfMemory);
        Surface surface(handle);
        surface.Attach(this);
        return Result<Surface>(std::move(surface));
    }

    [[nodiscard]] Result<Surface> CreateSurface(const SurfaceOptions &options) noexcept
    {
        if (m_context == nullptr)
            return Result<Surface>(Status::InvalidArgument);
        const auto origin = options.origin.ToC();
        const auto placement = options.placement.ToC();
        termage_surface *handle = nullptr;
        const auto status = termage_surface_create(m_context, &origin, &placement, &handle);
        if (status != TERMAGE_STATUS_OK)
            return Result<Surface>(FromCStatus(status));
        if (handle == nullptr)
            return Result<Surface>(Status::OutOfMemory);
        Surface surface(handle);
        surface.Attach(this);
        return Result<Surface>(std::move(surface));
    }

    [[nodiscard]] Status SetProtocolAuto() noexcept
    {
        return m_context == nullptr ? Status::InvalidArgument
                                    : FromCStatus(termage_set_protocol_auto(m_context));
    }

    [[nodiscard]] Status SetProtocolPreferred(Protocol protocol) noexcept
    {
        return m_context == nullptr ? Status::InvalidArgument
                                    : FromCStatus(termage_set_protocol_preferred(
                                          m_context, static_cast<termage_protocol>(protocol)));
    }

    [[nodiscard]] Status SetOrigin(const Origin &origin) noexcept
    {
        if (m_context == nullptr)
            return Status::InvalidArgument;
        const auto raw = origin.ToC();
        return FromCStatus(termage_set_origin(m_context, &raw));
    }

    [[nodiscard]] Status ResetOrigin() noexcept
    {
        return m_context == nullptr ? Status::InvalidArgument
                                    : FromCStatus(termage_set_origin(m_context, nullptr));
    }

    [[nodiscard]] Result<Animation> LoadGifAnimation(const void *data, std::size_t size) noexcept
    {
        return LoadAnimation(termage_animation_load_gif, data, size);
    }

    [[nodiscard]] Result<Animation> LoadWebpAnimation(const void *data, std::size_t size) noexcept
    {
        return LoadAnimation(termage_animation_load_webp, data, size);
    }

    [[nodiscard]] Status Draw(const Image &image) noexcept
    {
        return Draw(image, nullptr);
    }

    [[nodiscard]] Status Draw(const Image &image, const Placement &placement) noexcept
    {
        const termage_placement cPlacement = placement.ToC();
        return Draw(image, &cPlacement);
    }

    [[nodiscard]] Status ClearScreen() noexcept
    {
        if (m_context == nullptr)
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_clear_screen(m_context));
    }

    [[nodiscard]] Status ClearRegion(uint32_t col, uint32_t row, uint32_t cols,
                                     uint32_t rows) noexcept
    {
        if (m_context == nullptr)
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_clear_region(m_context, col, row, cols, rows));
    }

    [[nodiscard]] Status Flush() noexcept
    {
        if (m_context == nullptr)
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_flush(m_context));
    }

    [[nodiscard]] termage_context *Release() noexcept
    {
        /* Destroy bound children while this wrapper still owns the context. */
        DestroyBoundSurfaces();
        DestroyBoundAnimations();
        termage_context *handle = m_context;
        m_context = nullptr;
        return handle;
    }

    [[nodiscard]] termage_context *Get() const noexcept
    {
        return m_context;
    }

  private:
    friend class Animation;
    friend class Surface;

    explicit Context(termage_context *context) noexcept : m_context(context)
    {
    }

    void Reset() noexcept
    {
        DestroyBoundSurfaces();
        DestroyBoundAnimations();
        if (m_context != nullptr)
        {
            termage_context_destroy(m_context);
            m_context = nullptr;
        }
    }

    [[nodiscard]] Status Draw(const Image &image, const termage_placement *placement) noexcept
    {
        if (m_context == nullptr || !image.IsValid())
        {
            return Status::InvalidArgument;
        }

        return FromCStatus(termage_draw(m_context, image.Get(), placement));
    }

    using LoadBytesFn = termage_status (*)(termage_context *, const void *, size_t,
                                           termage_image **);
    using LoadPathFn = termage_status (*)(termage_context *, const char *, termage_image **);
    using LoadAnimationFn = termage_status (*)(termage_context *, const void *, std::size_t,
                                               termage_animation **);

    [[nodiscard]] Result<Image> LoadImage(LoadBytesFn loadFn, const void *data,
                                          std::size_t size) noexcept
    {
        if (m_context == nullptr || loadFn == nullptr)
        {
            return Result<Image>(Status::InvalidArgument);
        }

        termage_image *handle = nullptr;
        const termage_status status = loadFn(m_context, data, size, &handle);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Image>(FromCStatus(status));
        }

        if (handle == nullptr)
        {
            return Result<Image>(Status::OutOfMemory);
        }

        return Result<Image>(Image(handle));
    }

    [[nodiscard]] Result<Image> LoadImagePath(LoadPathFn loadFn, const char *path) noexcept
    {
        if (m_context == nullptr || loadFn == nullptr || path == nullptr)
        {
            return Result<Image>(Status::InvalidArgument);
        }

        termage_image *handle = nullptr;
        const termage_status status = loadFn(m_context, path, &handle);

        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Image>(FromCStatus(status));
        }

        if (handle == nullptr)
        {
            return Result<Image>(Status::OutOfMemory);
        }

        return Result<Image>(Image(handle));
    }

    [[nodiscard]] Result<Animation> LoadAnimation(LoadAnimationFn loadFn, const void *data,
                                                  std::size_t size) noexcept
    {
        if (m_context == nullptr || loadFn == nullptr)
        {
            return Result<Animation>(Status::InvalidArgument);
        }

        termage_animation *handle = nullptr;
        const termage_status status = loadFn(m_context, data, size, &handle);
        if (status != TERMAGE_STATUS_OK)
        {
            return Result<Animation>(FromCStatus(status));
        }

        if (handle == nullptr)
        {
            return Result<Animation>(Status::OutOfMemory);
        }

        Animation animation(handle);
        animation.Attach(this);
        return Result<Animation>(std::move(animation));
    }

    void DestroyBoundAnimations() noexcept
    {
        while (m_animations != nullptr)
        {
            m_animations->Reset();
        }
    }

    void DestroyBoundSurfaces() noexcept
    {
        while (m_surfaces != nullptr)
            (void)m_surfaces->Reset();
    }

    termage_context *m_context = nullptr;
    Animation *m_animations = nullptr;
    Surface *m_surfaces = nullptr;
};

inline Surface::Surface(Surface &&other) noexcept
    : m_surface(other.m_surface), m_parent(other.m_parent), m_link(other.m_link),
      m_next(other.m_next)
{
    if (m_link != nullptr)
        *m_link = this;
    if (m_next != nullptr)
        m_next->m_link = &m_next;
    other.m_surface = nullptr;
    other.m_parent = nullptr;
    other.m_link = nullptr;
    other.m_next = nullptr;
}

inline Surface &Surface::operator=(Surface &&other) noexcept
{
    if (this != &other)
    {
        (void)Reset();
        m_surface = other.m_surface;
        m_parent = other.m_parent;
        m_link = other.m_link;
        m_next = other.m_next;
        if (m_link != nullptr)
            *m_link = this;
        if (m_next != nullptr)
            m_next->m_link = &m_next;
        other.m_surface = nullptr;
        other.m_parent = nullptr;
        other.m_link = nullptr;
        other.m_next = nullptr;
    }
    return *this;
}

inline Status Surface::Reset() noexcept
{
    Status status = Status::Ok;
    if (m_surface != nullptr)
    {
        status = FromCStatus(termage_surface_destroy(m_surface));
        m_surface = nullptr;
    }
    Detach();
    return status;
}

inline void Surface::Attach(Context *parent) noexcept
{
    m_parent = parent;
    m_link = &parent->m_surfaces;
    m_next = parent->m_surfaces;
    if (m_next != nullptr)
        m_next->m_link = &m_next;
    parent->m_surfaces = this;
}

inline void Surface::Detach() noexcept
{
    if (m_link != nullptr)
        *m_link = m_next;
    if (m_next != nullptr)
        m_next->m_link = m_link;
    m_parent = nullptr;
    m_link = nullptr;
    m_next = nullptr;
}

inline void Animation::Attach(Context *context) noexcept
{
    if (context == nullptr)
    {
        return;
    }

    m_context = context;
    m_link = &context->m_animations;
    m_next = context->m_animations;
    if (m_next != nullptr)
    {
        m_next->m_link = &m_next;
    }
    context->m_animations = this;
}

} // namespace termage

#endif /* TERMAGE_CONTEXT_HPP */
