// Gets the pixels from PipeWire. The desktop draws into a few buffers that it shares with us, and
// we keep the newest one until there is another.
#include "screen_capture.h"

#include <linux/dma-buf.h>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

// The macros of PipeWire need it.
#pragma clang diagnostic ignored "-Wgnu-statement-expression-from-macro-expansion"

// Rows of pixels one after the other, as the processor reads them (DRM_FORMAT_MOD_LINEAR).
#define PLAIN_ROWS   0
#define FPS_MAX      60
#define SIDE_DEFAULT 1024
#define SIDE_MAX     16384
#define BUFFERS      4
#define BUFFERS_MIN  2
#define BUFFERS_MAX  8
#define PARAM_SIZE   1024

// A buffer in our memory.
typedef struct {
    void *start;
    size_t size;
} Mapping;

struct ScreenCapture {
    struct pw_loop *loop;
    struct pw_context *context;
    struct pw_core *core;
    struct pw_stream *stream;
    struct spa_hook listener;
    struct spa_video_info_raw format;
    struct pw_buffer *newest; // The desktop does not draw into it while we have it.
    bool is_new;
    bool failed;
};

// Tells the graphics card that we start or stop to read. Only for its own memory.
static void sync_buffer(const struct pw_buffer *buffer, uint64_t when)
{
    const struct spa_data *data = &buffer->buffer->datas[0];
    if (data->type == SPA_DATA_DmaBuf) {
        struct dma_buf_sync sync = {.flags = DMA_BUF_SYNC_READ | when};
        ioctl((int)data->fd, DMA_BUF_IOCTL_SYNC, &sync);
    }
}

static void give_back(ScreenCapture *capture)
{
    if (capture->newest != NULL) {
        sync_buffer(capture->newest, DMA_BUF_SYNC_END);
        pw_stream_queue_buffer(capture->stream, capture->newest);
        capture->newest = NULL;
    }
}

static void on_state(void *data, enum pw_stream_state old, enum pw_stream_state state,
                     const char *error)
{
    (void)error;
    ScreenCapture *capture = data;
    if (state == PW_STREAM_STATE_ERROR ||
        (state == PW_STREAM_STATE_UNCONNECTED && old != PW_STREAM_STATE_UNCONNECTED)) {
        capture->failed = true;
    }
}

// The desktop chose one of our formats. Now we tell which kinds of memory we can read.
static void on_param(void *data, uint32_t id, const struct spa_pod *param)
{
    ScreenCapture *capture = data;
    if (id != SPA_PARAM_Format || param == NULL) {
        return;
    }
    if (spa_format_video_raw_parse(param, &capture->format) < 0) {
        capture->failed = true;
        return;
    }
    bool on_card = spa_pod_find_prop(param, NULL, SPA_FORMAT_VIDEO_modifier) != NULL;
    int types = on_card ? 1 << SPA_DATA_DmaBuf : 1 << SPA_DATA_MemFd | 1 << SPA_DATA_MemPtr;
    uint8_t bytes[PARAM_SIZE];
    struct spa_pod_builder builder = SPA_POD_BUILDER_INIT(bytes, sizeof bytes);
    const struct spa_pod *buffers = spa_pod_builder_add_object(
        &builder, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_buffers,
        SPA_POD_CHOICE_RANGE_Int(BUFFERS, BUFFERS_MIN, BUFFERS_MAX), SPA_PARAM_BUFFERS_blocks,
        SPA_POD_Int(1), SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(types));
    pw_stream_update_params(capture->stream, &buffers, 1);
}

static void on_add_buffer(void *data, struct pw_buffer *buffer)
{
    (void)data;
    const struct spa_data *memory = &buffer->buffer->datas[0];
    Mapping *mapping = calloc(1, sizeof *mapping);
    buffer->user_data = mapping;
    if (mapping == NULL || (memory->type != SPA_DATA_DmaBuf && memory->type != SPA_DATA_MemFd)) {
        return;
    }
    // The size in memory->maxsize may be wrong for the memory of a graphics card.
    off_t size = lseek((int)memory->fd, 0, SEEK_END);
    if (size <= 0) {
        return;
    }
    void *start = mmap(NULL, (size_t)size, PROT_READ, MAP_SHARED, (int)memory->fd, 0);
    if (start != MAP_FAILED) {
        *mapping = (Mapping){start, (size_t)size};
    }
}

static void on_remove_buffer(void *data, struct pw_buffer *buffer)
{
    ScreenCapture *capture = data;
    if (capture->newest == buffer) {
        capture->newest = NULL;
        capture->is_new = false;
    }
    Mapping *mapping = buffer->user_data;
    if (mapping != NULL && mapping->start != NULL) {
        munmap(mapping->start, mapping->size);
    }
    free(mapping);
    buffer->user_data = NULL;
}

// Some buffers only tell that the mouse moved, or that drawing failed.
static bool has_pixels(const struct pw_buffer *buffer)
{
    const struct spa_chunk *chunk = buffer->buffer->datas[0].chunk;
    return chunk->size > 0 && ((uint32_t)chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) == 0;
}

static void on_process(void *data)
{
    ScreenCapture *capture = data;
    struct pw_buffer *buffer;
    while ((buffer = pw_stream_dequeue_buffer(capture->stream)) != NULL) {
        if (!has_pixels(buffer)) {
            pw_stream_queue_buffer(capture->stream, buffer);
            continue;
        }
        give_back(capture);
        capture->newest = buffer;
        capture->is_new = true;
        sync_buffer(buffer, DMA_BUF_SYNC_START);
    }
}

static const struct pw_stream_events EVENTS = {
    .version = PW_VERSION_STREAM_EVENTS,
    .state_changed = on_state,
    .param_changed = on_param,
    .add_buffer = on_add_buffer,
    .remove_buffer = on_remove_buffer,
    .process = on_process,
};

// Describes the pixels that we can read, in the memory of the graphics card or in normal memory.
static const struct spa_pod *make_format(struct spa_pod_builder *builder, bool on_card)
{
    struct spa_pod_frame frame;
    spa_pod_builder_push_object(builder, &frame, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
    spa_pod_builder_add(builder, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
                        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
                        SPA_FORMAT_VIDEO_format,
                        SPA_POD_CHOICE_ENUM_Id(3, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx,
                                               SPA_VIDEO_FORMAT_BGRA),
                        0);
    if (on_card) {
        spa_pod_builder_prop(builder, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY);
        spa_pod_builder_long(builder, PLAIN_ROWS);
    }
    spa_pod_builder_add(
        builder, SPA_FORMAT_VIDEO_size,
        SPA_POD_CHOICE_RANGE_Rectangle(&SPA_RECTANGLE(SIDE_DEFAULT, SIDE_DEFAULT),
                                       &SPA_RECTANGLE(1, 1), &SPA_RECTANGLE(SIDE_MAX, SIDE_MAX)),
        // 0 means that pixels come only when something changes.
        SPA_FORMAT_VIDEO_framerate,
        SPA_POD_CHOICE_RANGE_Fraction(&SPA_FRACTION(0, 1), &SPA_FRACTION(0, 1),
                                      &SPA_FRACTION(FPS_MAX, 1)),
        SPA_FORMAT_VIDEO_maxFramerate,
        SPA_POD_CHOICE_RANGE_Fraction(&SPA_FRACTION(FPS_MAX, 1), &SPA_FRACTION(1, 1),
                                      &SPA_FRACTION(FPS_MAX, 1)),
        0);
    return spa_pod_builder_pop(builder, &frame);
}

static bool connect_stream(ScreenCapture *capture, uint32_t node)
{
    capture->stream = pw_stream_new(capture->core, "Patchcord",
                                    pw_properties_new(PW_KEY_MEDIA_TYPE, "Video",
                                                      PW_KEY_MEDIA_CATEGORY, "Capture",
                                                      PW_KEY_MEDIA_ROLE, "Screen", NULL));
    if (capture->stream == NULL) {
        return false;
    }
    pw_stream_add_listener(capture->stream, &capture->listener, &EVENTS, capture);
    uint8_t bytes[2 * PARAM_SIZE];
    struct spa_pod_builder builder = SPA_POD_BUILDER_INIT(bytes, sizeof bytes);
    const struct spa_pod *formats[] = {make_format(&builder, true), make_format(&builder, false)};
    // Two flags together are not a value of the enum. NOLINTNEXTLINE(*EnumCastOutOfRange)
    enum pw_stream_flags flags = PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_DONT_RECONNECT;
    return pw_stream_connect(capture->stream, PW_DIRECTION_INPUT, node, flags, formats, 2) >= 0;
}

ScreenCapture *screen_capture_open(ScreenSource *source)
{
    ScreenCapture *capture = calloc(1, sizeof *capture);
    if (capture == NULL) {
        screen_source_close(source);
        return NULL;
    }
    pw_init(NULL, NULL);
    capture->loop = pw_loop_new(NULL);
    if (capture->loop != NULL) {
        pw_loop_enter(capture->loop);
        capture->context = pw_context_new(capture->loop, NULL, 0);
    }
    if (capture->context != NULL) {
        // From now on, PipeWire closes the file, also if this fails.
        capture->core = pw_context_connect_fd(capture->context, source->pipewire, NULL, 0);
        source->chosen = false;
    }
    bool connected = capture->core != NULL && connect_stream(capture, source->node);
    screen_source_close(source);
    if (!connected) {
        screen_capture_close(capture);
        return NULL;
    }
    return capture;
}

// Finds the pixels in the newest buffer. False if it is smaller than the desktop says.
static bool find_pixels(const ScreenCapture *capture, Pixels *out)
{
    const struct spa_data *data = &capture->newest->buffer->datas[0];
    const Mapping *mapping = capture->newest->user_data;
    const unsigned char *start = data->data;
    size_t size = data->maxsize;
    size_t offset = data->chunk->offset;
    if (mapping != NULL && mapping->start != NULL) {
        start = mapping->start;
        size = mapping->size;
        offset += data->mapoffset;
    }
    int64_t width = capture->format.size.width;
    int64_t height = capture->format.size.height;
    int64_t stride = data->chunk->stride;
    if (start == NULL || width < 1 || height < 1 || width > SIDE_MAX || height > SIDE_MAX ||
        stride < width * PIXEL_BYTES || offset > size ||
        (uint64_t)(stride * height) > size - offset) {
        return false;
    }
    *out = (Pixels){start + offset, (int)width, (int)height, (int)stride};
    return true;
}

ScreenCaptureResult screen_capture_update(ScreenCapture *capture, Pixels *out)
{
    int handled;
    do {
        handled = pw_loop_iterate(capture->loop, 0);
    } while (handled > 0);
    if (capture->failed) {
        return SCREEN_CAPTURE_FAILED;
    }
    if (!capture->is_new) {
        return SCREEN_CAPTURE_SAME;
    }
    capture->is_new = false;
    return find_pixels(capture, out) ? SCREEN_CAPTURE_NEW : SCREEN_CAPTURE_FAILED;
}

bool screen_capture_last(ScreenCapture *capture, Pixels *out)
{
    return capture->newest != NULL && find_pixels(capture, out);
}

void screen_capture_close(ScreenCapture *capture)
{
    if (capture == NULL) {
        return;
    }
    if (capture->stream != NULL) {
        give_back(capture);
        pw_stream_destroy(capture->stream);
    }
    if (capture->core != NULL) {
        pw_core_disconnect(capture->core);
    }
    if (capture->context != NULL) {
        pw_context_destroy(capture->context);
    }
    if (capture->loop != NULL) {
        pw_loop_leave(capture->loop);
        pw_loop_destroy(capture->loop);
    }
    free(capture);
    pw_deinit();
}
