// Gets the pixels from Windows Graphics Capture. It also draws the mouse, and works on laptops with
// two graphics cards. Windows copies the monitor into textures of the graphics card, and we copy
// the newest one into memory that the processor can read.
#include "screen_capture.h"

#define COBJMACROS
#define WIDL_using_Windows_Graphics
#define WIDL_using_Windows_Graphics_Capture
#define WIDL_using_Windows_Graphics_DirectX
#define WIDL_using_Windows_Graphics_DirectX_Direct3D11
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <pthread.h>
#include <roapi.h>
#include <stdlib.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.capture.interop.h>
#include <winstring.h>

// How many textures Windows may fill before we take one.
#define BUFFERS 2

// MinGW has no header for these two.
typedef struct TextureAccess TextureAccess;
typedef struct {
    HRESULT(WINAPI *QueryInterface)(TextureAccess *self, REFIID id, void **out);
    ULONG(WINAPI *AddRef)(TextureAccess *self);
    ULONG(WINAPI *Release)(TextureAccess *self);
    HRESULT(WINAPI *GetInterface)(TextureAccess *self, REFIID id, void **out);
} TextureAccessFunctions;
struct TextureAccess {
    const TextureAccessFunctions *functions;
};
static const GUID TEXTURE_ACCESS_ID = {
    0xA9B3D012, 0x3DF2, 0x4EE3, {0xB8, 0xD1, 0x86, 0x95, 0xF4, 0x57, 0xD3, 0xC1}};
HRESULT WINAPI CreateDirect3D11DeviceFromDXGIDevice(IDXGIDevice *device, IInspectable **out);

struct ScreenCapture {
    HMONITOR monitor;
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    IDirect3DDevice *runtime_device; // The same device, for the capture functions.
    IGraphicsCaptureItem *item;
    IDirect3D11CaptureFramePool *pool;
    IGraphicsCaptureSession *session;
    SizeInt32 size;
    ID3D11Texture2D *copy; // The processor can read it. NULL until the first picture.
    bool mapped;
};

static void keep_runtime(void)
{
    CO_MTA_USAGE_COOKIE cookie;
    CoIncrementMTAUsage(&cookie);
}

// Starts the runtime of Windows for all threads, until Patchcord closes. If it ended with each
// stream, Windows would unload the capture functions while its own threads may still run them, and
// Patchcord would crash.
static void start_runtime(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, keep_runtime);
}

static void release(void *object)
{
    if (object != NULL) {
        IUnknown_Release((IUnknown *)object);
    }
}

// Finds the functions of a class of Windows by its name.
static bool find_class(const wchar_t *name, REFIID id, void **out)
{
    HSTRING_HEADER header;
    HSTRING text;
    return SUCCEEDED(WindowsCreateStringReference(name, (UINT32)wcslen(name), &header, &text)) &&
           SUCCEEDED(RoGetActivationFactory(text, id, out));
}

bool screen_capture_is_possible(void)
{
    start_runtime();
    IGraphicsCaptureSessionStatics *sessions = NULL;
    IGraphicsCaptureItemInterop *items = NULL;
    IDirect3D11CaptureFramePoolStatics2 *pools = NULL;
    boolean supported = false;
    bool possible = find_class(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureSession,
                               &IID_IGraphicsCaptureSessionStatics, (void **)&sessions) &&
                    SUCCEEDED(IGraphicsCaptureSessionStatics_IsSupported(sessions, &supported)) &&
                    supported &&
                    find_class(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureItem,
                               &IID_IGraphicsCaptureItemInterop, (void **)&items) &&
                    find_class(RuntimeClass_Windows_Graphics_Capture_Direct3D11CaptureFramePool,
                               &IID_IDirect3D11CaptureFramePoolStatics2, (void **)&pools);
    release(sessions);
    release(items);
    release(pools);
    return possible;
}

static bool create_device(ScreenCapture *capture)
{
    // The second one works without a graphics card.
    static const D3D_DRIVER_TYPE types[] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};
    for (size_t i = 0; i < sizeof types / sizeof types[0] && capture->device == NULL; i++) {
        D3D11CreateDevice(NULL, types[i], NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0,
                          D3D11_SDK_VERSION, &capture->device, NULL, &capture->context);
    }
    if (capture->device == NULL) {
        return false;
    }
    IDXGIDevice *device = NULL;
    IInspectable *object = NULL;
    bool ok = SUCCEEDED(ID3D11Device_QueryInterface(capture->device, &IID_IDXGIDevice,
                                                    (void **)&device)) &&
              SUCCEEDED(CreateDirect3D11DeviceFromDXGIDevice(device, &object)) &&
              SUCCEEDED(IInspectable_QueryInterface(object, &IID_IDirect3DDevice,
                                                    (void **)&capture->runtime_device));
    release(object);
    release(device);
    return ok;
}

static bool create_item(ScreenCapture *capture)
{
    IGraphicsCaptureItemInterop *items = NULL;
    bool ok = find_class(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureItem,
                         &IID_IGraphicsCaptureItemInterop, (void **)&items) &&
              SUCCEEDED(IGraphicsCaptureItemInterop_CreateForMonitor(
                  items, capture->monitor, &IID_IGraphicsCaptureItem, (void **)&capture->item)) &&
              SUCCEEDED(IGraphicsCaptureItem_get_Size(capture->item, &capture->size));
    release(items);
    return ok;
}

static bool start_session(ScreenCapture *capture)
{
    IDirect3D11CaptureFramePoolStatics2 *pools = NULL;
    bool ok = find_class(RuntimeClass_Windows_Graphics_Capture_Direct3D11CaptureFramePool,
                         &IID_IDirect3D11CaptureFramePoolStatics2, (void **)&pools) &&
              SUCCEEDED(IDirect3D11CaptureFramePoolStatics2_CreateFreeThreaded(
                  pools, capture->runtime_device, DirectXPixelFormat_B8G8R8A8UIntNormalized,
                  BUFFERS, capture->size, &capture->pool)) &&
              SUCCEEDED(IDirect3D11CaptureFramePool_CreateCaptureSession(
                  capture->pool, capture->item, &capture->session)) &&
              SUCCEEDED(IGraphicsCaptureSession_StartCapture(capture->session));
    release(pools);
    return ok;
}

ScreenCapture *screen_capture_open(ScreenSource *source)
{
    HMONITOR monitor = source->monitor;
    screen_source_close(source);
    ScreenCapture *capture = calloc(1, sizeof *capture);
    if (capture == NULL) {
        return NULL;
    }
    capture->monitor = monitor;
    start_runtime();
    if (!create_device(capture) || !create_item(capture) || !start_session(capture)) {
        screen_capture_close(capture);
        return NULL;
    }
    return capture;
}

// Takes the newest picture and gives the older ones back. It is NULL if there is none. False if
// Windows gives no more pictures.
static bool take_newest(ScreenCapture *capture, IDirect3D11CaptureFrame **out)
{
    IDirect3D11CaptureFrame *newest = NULL;
    IDirect3D11CaptureFrame *frame = NULL;
    // Never more than there can be, so that a fast monitor cannot keep us here.
    for (int i = 0; i < BUFFERS; i++) {
        if (FAILED(IDirect3D11CaptureFramePool_TryGetNextFrame(capture->pool, &frame))) {
            release(newest);
            return false;
        }
        if (frame == NULL) {
            break;
        }
        release(newest);
        newest = frame;
        frame = NULL;
    }
    *out = newest;
    return true;
}

// Without this, a monitor that was unplugged or a graphics driver that started again would look
// like a screen that does not change.
static bool is_alive(const ScreenCapture *capture)
{
    MONITORINFO info = {.cbSize = sizeof info};
    return GetMonitorInfoW(capture->monitor, &info) &&
           ID3D11Device_GetDeviceRemovedReason(capture->device) == S_OK;
}

// Gets the texture of a picture. NULL if that is not possible.
static ID3D11Texture2D *find_texture(IDirect3D11CaptureFrame *frame)
{
    IDirect3DSurface *surface = NULL;
    TextureAccess *access = NULL;
    ID3D11Texture2D *texture = NULL;
    if (SUCCEEDED(IDirect3D11CaptureFrame_get_Surface(frame, &surface)) &&
        SUCCEEDED(IDirect3DSurface_QueryInterface(surface, &TEXTURE_ACCESS_ID, (void **)&access))) {
        access->functions->GetInterface(access, &IID_ID3D11Texture2D, (void **)&texture);
    }
    release(access);
    release(surface);
    return texture;
}

// Copies a texture into memory that the processor can read.
static bool copy_texture(ScreenCapture *capture, ID3D11Texture2D *texture)
{
    if (capture->copy == NULL) {
        D3D11_TEXTURE2D_DESC format;
        ID3D11Texture2D_GetDesc(texture, &format);
        format.Usage = D3D11_USAGE_STAGING;
        format.BindFlags = 0;
        format.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        format.MiscFlags = 0;
        if (FAILED(ID3D11Device_CreateTexture2D(capture->device, &format, NULL, &capture->copy))) {
            return false;
        }
    }
    ID3D11DeviceContext_CopyResource(capture->context, (ID3D11Resource *)capture->copy,
                                     (ID3D11Resource *)texture);
    return true;
}

static void unmap(ScreenCapture *capture)
{
    if (capture->mapped) {
        ID3D11DeviceContext_Unmap(capture->context, (ID3D11Resource *)capture->copy, 0);
        capture->mapped = false;
    }
}

// Starts again with textures of the new size, after the user changed the resolution.
static bool change_size(ScreenCapture *capture, SizeInt32 size)
{
    release(capture->copy);
    capture->copy = NULL;
    capture->size = size;
    return SUCCEEDED(IDirect3D11CaptureFramePool_Recreate(capture->pool, capture->runtime_device,
                                                          DirectXPixelFormat_B8G8R8A8UIntNormalized,
                                                          BUFFERS, size));
}

// Lets the processor read the copy, until unmap.
static bool map_copy(ScreenCapture *capture, Pixels *out)
{
    D3D11_MAPPED_SUBRESOURCE memory;
    if (FAILED(ID3D11DeviceContext_Map(capture->context, (ID3D11Resource *)capture->copy, 0,
                                       D3D11_MAP_READ, 0, &memory))) {
        return false;
    }
    capture->mapped = true;
    *out = (Pixels){memory.pData, capture->size.Width, capture->size.Height, (int)memory.RowPitch};
    return true;
}

static ScreenCaptureResult read_frame(ScreenCapture *capture, IDirect3D11CaptureFrame *frame,
                                      Pixels *out)
{
    SizeInt32 size;
    if (FAILED(IDirect3D11CaptureFrame_get_ContentSize(frame, &size)) || size.Width < 1 ||
        size.Height < 1) {
        return SCREEN_CAPTURE_FAILED;
    }
    if (size.Width != capture->size.Width || size.Height != capture->size.Height) {
        // This picture does not fit into its texture. The next one will.
        return change_size(capture, size) ? SCREEN_CAPTURE_SAME : SCREEN_CAPTURE_FAILED;
    }
    ID3D11Texture2D *texture = find_texture(frame);
    bool copied = texture != NULL && copy_texture(capture, texture);
    release(texture);
    return copied && map_copy(capture, out) ? SCREEN_CAPTURE_NEW : SCREEN_CAPTURE_FAILED;
}

ScreenCaptureResult screen_capture_update(ScreenCapture *capture, Pixels *out)
{
    unmap(capture);
    IDirect3D11CaptureFrame *frame = NULL;
    if (!take_newest(capture, &frame)) {
        return SCREEN_CAPTURE_FAILED;
    }
    if (frame == NULL) {
        return is_alive(capture) ? SCREEN_CAPTURE_SAME : SCREEN_CAPTURE_FAILED;
    }
    ScreenCaptureResult result = read_frame(capture, frame, out);
    release(frame);
    return result;
}

bool screen_capture_last(ScreenCapture *capture, Pixels *out)
{
    unmap(capture);
    return capture->copy != NULL && map_copy(capture, out);
}

// Ends an object of Windows at once, even if Windows itself still holds it.
static void end(void *object)
{
    __x_ABI_CWindows_CFoundation_CIClosable *closable = NULL;
    if (object != NULL && SUCCEEDED(IUnknown_QueryInterface(
                              (IUnknown *)object, &IID___x_ABI_CWindows_CFoundation_CIClosable,
                              (void **)&closable))) {
        __x_ABI_CWindows_CFoundation_CIClosable_Close(closable);
        release(closable);
    }
    release(object);
}

void screen_capture_close(ScreenCapture *capture)
{
    if (capture == NULL) {
        return;
    }
    unmap(capture);
    end(capture->session); // The yellow border goes away here.
    end(capture->pool);
    release(capture->item);
    release(capture->copy);
    release(capture->runtime_device);
    release(capture->context);
    release(capture->device);
    free(capture);
}
