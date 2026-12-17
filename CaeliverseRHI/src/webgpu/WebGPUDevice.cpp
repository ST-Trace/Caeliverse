#include <Caeliverse/RHI/Device.hpp>

#include <webgpu/webgpu.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#include <Caeliverse/Base/Window.hpp>

namespace Caeliverse::RHI {

namespace {

constexpr int kRequestTimeoutMs = 15000;

std::string ToString(WGPUStringView view) {
    if (view.data == nullptr || view.length == 0) return {};
    if (view.length == WGPU_STRLEN) return std::string(view.data);
    return std::string(view.data, view.length);
}

WGPUStringView MakeStringView(const char* text) {
    return WGPUStringView{text, WGPU_STRLEN};
}

Base::Error MakeError(Base::ErrorCode code, std::string message, std::uint32_t systemCode = 0) {
    return Base::Error{code, systemCode, std::move(message)};
}

struct AdapterRequestState {
    bool done = false;
    WGPURequestAdapterStatus status = static_cast<WGPURequestAdapterStatus>(0);
    WGPUAdapter adapter = nullptr;
    std::string message;
};

struct DeviceRequestState {
    bool done = false;
    WGPURequestDeviceStatus status = static_cast<WGPURequestDeviceStatus>(0);
    WGPUDevice device = nullptr;
    std::string message;
};

void OnAdapterRequested(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message,
                        void* userdata1, void* userdata2) {
    (void)userdata2;
    auto* state = static_cast<AdapterRequestState*>(userdata1);
    state->done = true;
    state->status = status;
    state->adapter = adapter;
    state->message = ToString(message);
}

void OnDeviceRequested(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message,
                       void* userdata1, void* userdata2) {
    (void)userdata2;
    auto* state = static_cast<DeviceRequestState*>(userdata1);
    state->done = true;
    state->status = status;
    state->device = device;
    state->message = ToString(message);
}

// wgpu-native 的异步请求使用 AllowProcessEvents 模式: 回调只在 wgpuInstanceProcessEvents 内触发。
// 创建阶段同步等待回调完成 (带超时); 不涉及事件轮询或窗口消息泵。
template <typename Predicate>
bool PumpUntil(WGPUInstance instance, Predicate&& isDone, int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        wgpuInstanceProcessEvents(instance);
        if (isDone()) return true;
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

// 把 Base 的原生窗口句柄转换为 WGPU surface。平台分支只允许出现在这里。
WGPUSurface CreateSurface(WGPUInstance instance, const Base::NativeWindowHandle& handle, Base::Error& error) {
#if defined(_WIN32)
    if (handle.platform != Base::NativePlatform::Win32 || handle.window == nullptr || handle.display == nullptr) {
        error = MakeError(Base::ErrorCode::InvalidArgument, "WebGPU: window is not a valid Win32 window");
        return nullptr;
    }
    WGPUSurfaceSourceWindowsHWND source = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    source.hinstance = handle.display;
    source.hwnd = handle.window;
    WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
    descriptor.label = MakeStringView("Caeliverse surface");
    descriptor.nextInChain = &source.chain;
    return wgpuInstanceCreateSurface(instance, &descriptor);
#elif defined(__ANDROID__)
    if (handle.platform != Base::NativePlatform::Android || handle.window == nullptr) {
        error = MakeError(Base::ErrorCode::InvalidArgument, "WebGPU: window is not a valid Android native window");
        return nullptr;
    }
    WGPUSurfaceSourceAndroidNativeWindow source = WGPU_SURFACE_SOURCE_ANDROID_NATIVE_WINDOW_INIT;
    source.window = handle.window;
    WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
    descriptor.label = MakeStringView("Caeliverse surface");
    descriptor.nextInChain = &source.chain;
    return wgpuInstanceCreateSurface(instance, &descriptor);
#elif defined(__APPLE__)
    // macOS / iOS 的 WebGPU surface 需要 CAMetalLayer (WGPUSurfaceSourceMetalLayer);
    // Base 提供的是 NSView* / UIView*, 目前尚缺 CAMetalLayer 适配层。
    (void)instance;
    (void)handle;
    error = MakeError(Base::ErrorCode::UnsupportedPlatform,
                      "WebGPU: macOS/iOS surface creation needs a CAMetalLayer adapter (not implemented yet)");
    return nullptr;
#elif defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
    if (handle.platform == Base::NativePlatform::X11) {
        if (handle.display == nullptr || handle.windowId == 0) {
            error = MakeError(Base::ErrorCode::InvalidArgument, "WebGPU: window is not a valid X11 window");
            return nullptr;
        }
        WGPUSurfaceSourceXlibWindow source = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
        source.display = handle.display;
        source.window = static_cast<std::uint64_t>(handle.windowId);
        WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
        descriptor.label = MakeStringView("Caeliverse surface");
        descriptor.nextInChain = &source.chain;
        return wgpuInstanceCreateSurface(instance, &descriptor);
    }
    if (handle.platform == Base::NativePlatform::Wayland) {
        if (handle.display == nullptr || handle.window == nullptr) {
            error = MakeError(Base::ErrorCode::InvalidArgument, "WebGPU: window is not a valid Wayland surface");
            return nullptr;
        }
        WGPUSurfaceSourceWaylandSurface source = WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
        source.display = handle.display;
        source.surface = handle.window;
        WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
        descriptor.label = MakeStringView("Caeliverse surface");
        descriptor.nextInChain = &source.chain;
        return wgpuInstanceCreateSurface(instance, &descriptor);
    }
    error = MakeError(Base::ErrorCode::UnsupportedPlatform, "WebGPU: unsupported native window platform on Unix");
    return nullptr;
#else
    (void)instance;
    (void)handle;
    error = MakeError(Base::ErrorCode::UnsupportedPlatform, "WebGPU: unsupported platform");
    return nullptr;
#endif
}

} // namespace

struct Device::Impl {
    WGPUInstance _instance = nullptr;
    WGPUSurface _surface = nullptr;
    WGPUAdapter _adapter = nullptr;
    WGPUDevice _device = nullptr;
    WGPUQueue _queue = nullptr;

    WGPUTextureFormat _format = WGPUTextureFormat_Undefined;
    WGPUCompositeAlphaMode _alphaMode = WGPUCompositeAlphaMode_Auto;
    WGPUPresentMode _presentMode = WGPUPresentMode_Fifo;

    std::uint32_t _width = 0;
    std::uint32_t _height = 0;
    std::uint32_t _pendingWidth = 0;
    std::uint32_t _pendingHeight = 0;
    bool _configured = false;

    bool _frameActive = false;
    WGPUCommandEncoder _encoder = nullptr;
    WGPURenderPassEncoder _pass = nullptr;
    WGPUTextureView _view = nullptr;
    WGPUTexture _texture = nullptr;

    void ConfigureSurface(std::uint32_t newWidth, std::uint32_t newHeight) {
        WGPUSurfaceConfiguration config = WGPU_SURFACE_CONFIGURATION_INIT;
        config.device = _device;
        config.format = _format;
        config.usage = WGPUTextureUsage_RenderAttachment;
        config.width = newWidth;
        config.height = newHeight;
        config.alphaMode = _alphaMode;
        config.presentMode = _presentMode;
        wgpuSurfaceConfigure(_surface, &config);
        _width = newWidth;
        _height = newHeight;
        _configured = true;
    }

    void ReleaseFrameResources() {
        if (_pass != nullptr) {
            wgpuRenderPassEncoderRelease(_pass);
            _pass = nullptr;
        }
        if (_encoder != nullptr) {
            wgpuCommandEncoderRelease(_encoder);
            _encoder = nullptr;
        }
        if (_view != nullptr) {
            wgpuTextureViewRelease(_view);
            _view = nullptr;
        }
        if (_texture != nullptr) {
            wgpuTextureRelease(_texture);
            _texture = nullptr;
        }
        _frameActive = false;
    }

    ~Impl() {
        // 未结束的帧直接丢弃 (不提交、不呈现)
        if (_frameActive) {
            if (_pass != nullptr) wgpuRenderPassEncoderEnd(_pass);
            ReleaseFrameResources();
        }
        if (_queue != nullptr) {
            wgpuQueueRelease(_queue);
            _queue = nullptr;
        }
        if (_device != nullptr) {
            wgpuDeviceRelease(_device);
            _device = nullptr;
        }
        if (_adapter != nullptr) {
            wgpuAdapterRelease(_adapter);
            _adapter = nullptr;
        }
        if (_surface != nullptr) {
            wgpuSurfaceRelease(_surface);
            _surface = nullptr;
        }
        if (_instance != nullptr) {
            wgpuInstanceRelease(_instance);
            _instance = nullptr;
        }
    }
};

Base::Result<Device> Device::Create(const Base::Window& window, const DeviceDesc& desc) {
    const Base::NativeWindowHandle handle = window.NativeHandle();
    if (!window.IsOpen() || handle.platform == Base::NativePlatform::Unknown) {
        return std::unexpected(MakeError(Base::ErrorCode::InvalidArgument, "WebGPU: window is not open"));
    }

    auto impl = std::make_unique<Impl>();

    WGPUInstanceDescriptor instanceDescriptor = WGPU_INSTANCE_DESCRIPTOR_INIT;
    impl->_instance = wgpuCreateInstance(&instanceDescriptor);
    if (impl->_instance == nullptr) {
        return std::unexpected(MakeError(Base::ErrorCode::GraphicsInitializationFailed, "WebGPU: wgpuCreateInstance failed"));
    }

    Base::Error surfaceError;
    impl->_surface = CreateSurface(impl->_instance, handle, surfaceError);
    if (impl->_surface == nullptr) {
        if (surfaceError.message.empty()) {
            surfaceError = MakeError(Base::ErrorCode::GraphicsInitializationFailed, "WebGPU: surface creation failed");
        }
        return std::unexpected(std::move(surfaceError));
    }

    // ---- adapter ----
    AdapterRequestState adapterState;
    WGPURequestAdapterOptions adapterOptions = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    adapterOptions.compatibleSurface = impl->_surface;
    adapterOptions.powerPreference =
        desc.highPerformance ? WGPUPowerPreference_HighPerformance : WGPUPowerPreference_LowPower;
    adapterOptions.forceFallbackAdapter = desc.forceFallbackAdapter ? WGPU_TRUE : WGPU_FALSE;

    WGPURequestAdapterCallbackInfo adapterCallback = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    adapterCallback.mode = WGPUCallbackMode_AllowProcessEvents;
    adapterCallback.callback = OnAdapterRequested;
    adapterCallback.userdata1 = &adapterState;
    (void)wgpuInstanceRequestAdapter(impl->_instance, &adapterOptions, adapterCallback);
    if (!PumpUntil(impl->_instance, [&adapterState] { return adapterState.done; }, kRequestTimeoutMs)) {
        return std::unexpected(MakeError(Base::ErrorCode::GraphicsInitializationFailed,
                                         "WebGPU: timed out waiting for adapter"));
    }
    if (adapterState.status != WGPURequestAdapterStatus_Success || adapterState.adapter == nullptr) {
        std::string message = "WebGPU: no suitable adapter";
        if (!adapterState.message.empty()) message += ": " + adapterState.message;
        return std::unexpected(MakeError(Base::ErrorCode::GraphicsInitializationFailed, std::move(message),
                                         static_cast<std::uint32_t>(adapterState.status)));
    }
    impl->_adapter = adapterState.adapter;

    // ---- device + default queue ----
    DeviceRequestState deviceState;
    WGPUDeviceDescriptor deviceDescriptor = WGPU_DEVICE_DESCRIPTOR_INIT;
    deviceDescriptor.label = MakeStringView("Caeliverse device");
    WGPURequestDeviceCallbackInfo deviceCallback = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    deviceCallback.mode = WGPUCallbackMode_AllowProcessEvents;
    deviceCallback.callback = OnDeviceRequested;
    deviceCallback.userdata1 = &deviceState;
    (void)wgpuAdapterRequestDevice(impl->_adapter, &deviceDescriptor, deviceCallback);
    if (!PumpUntil(impl->_instance, [&deviceState] { return deviceState.done; }, kRequestTimeoutMs)) {
        return std::unexpected(MakeError(Base::ErrorCode::GraphicsInitializationFailed,
                                         "WebGPU: timed out waiting for device"));
    }
    if (deviceState.status != WGPURequestDeviceStatus_Success || deviceState.device == nullptr) {
        std::string message = "WebGPU: device creation failed";
        if (!deviceState.message.empty()) message += ": " + deviceState.message;
        return std::unexpected(MakeError(Base::ErrorCode::GraphicsInitializationFailed, std::move(message),
                                         static_cast<std::uint32_t>(deviceState.status)));
    }
    impl->_device = deviceState.device;

    impl->_queue = wgpuDeviceGetQueue(impl->_device);
    if (impl->_queue == nullptr) {
        return std::unexpected(MakeError(Base::ErrorCode::GraphicsInitializationFailed,
                                         "WebGPU: failed to get the default queue"));
    }

    // ---- surface 能力 -> 交换链格式 ----
    WGPUSurfaceCapabilities capabilities = WGPU_SURFACE_CAPABILITIES_INIT;
    const WGPUStatus capabilitiesStatus = wgpuSurfaceGetCapabilities(impl->_surface, impl->_adapter, &capabilities);
    if (capabilitiesStatus != WGPUStatus_Success || capabilities.formatCount == 0) {
        if (capabilitiesStatus == WGPUStatus_Success) wgpuSurfaceCapabilitiesFreeMembers(capabilities);
        return std::unexpected(MakeError(Base::ErrorCode::GraphicsInitializationFailed,
                                         "WebGPU: surface reports no supported texture format",
                                         static_cast<std::uint32_t>(capabilitiesStatus)));
    }
    impl->_format = capabilities.formats[0];
    if (capabilities.alphaModeCount > 0) impl->_alphaMode = capabilities.alphaModes[0];
    impl->_presentMode = WGPUPresentMode_Fifo; // 规范保证所有实现都支持
    wgpuSurfaceCapabilitiesFreeMembers(capabilities);

    const int pixelWidth = window.PixelWidth();
    const int pixelHeight = window.PixelHeight();
    if (pixelWidth > 0 && pixelHeight > 0) {
        impl->ConfigureSurface(static_cast<std::uint32_t>(pixelWidth), static_cast<std::uint32_t>(pixelHeight));
    }

    return Device(std::move(impl));
}

Device::Device(std::unique_ptr<Impl> impl) noexcept : _impl(std::move(impl)) {}
Device::~Device() = default;
Device::Device(Device&& other) noexcept = default;
Device& Device::operator=(Device&& other) noexcept = default;

bool Device::IsValid() const noexcept {
    return _impl != nullptr && _impl->_device != nullptr;
}

int Device::Width() const noexcept {
    if (_impl == nullptr) return 0;
    return static_cast<int>(_impl->_width);
}

int Device::Height() const noexcept {
    if (_impl == nullptr) return 0;
    return static_cast<int>(_impl->_height);
}

bool Device::IsFrameActive() const noexcept {
    return _impl != nullptr && _impl->_frameActive;
}

bool Device::Resize(int pixelWidth, int pixelHeight) {
    if (_impl == nullptr || pixelWidth <= 0 || pixelHeight <= 0) return false;
    Impl& impl = *_impl;
    if (impl._device == nullptr || impl._surface == nullptr) return false;

    const auto newWidth = static_cast<std::uint32_t>(pixelWidth);
    const auto newHeight = static_cast<std::uint32_t>(pixelHeight);

    if (impl._frameActive) {
        // 帧进行中不能立即重配交换链, 记录到 EndFrame 之后应用
        impl._pendingWidth = newWidth;
        impl._pendingHeight = newHeight;
        return true;
    }
    if (impl._configured && impl._width == newWidth && impl._height == newHeight) return true;

    impl.ConfigureSurface(newWidth, newHeight);
    impl._pendingWidth = 0;
    impl._pendingHeight = 0;
    return true;
}

bool Device::BeginFrame(const ClearColor& clear) {
    if (_impl == nullptr) return false;
    Impl& impl = *_impl;
    if (impl._device == nullptr || impl._surface == nullptr || impl._frameActive) return false;

    // 应用上一帧结束时挂起的 Resize
    if (impl._pendingWidth > 0 && impl._pendingHeight > 0) {
        if (!impl._configured || impl._width != impl._pendingWidth || impl._height != impl._pendingHeight) {
            impl.ConfigureSurface(impl._pendingWidth, impl._pendingHeight);
        }
        impl._pendingWidth = 0;
        impl._pendingHeight = 0;
    }
    if (!impl._configured) return false;

    WGPUSurfaceTexture surfaceTexture = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(impl._surface, &surfaceTexture);
    switch (surfaceTexture.status) {
    case WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal:
    case WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal:
        break;
    case WGPUSurfaceGetCurrentTextureStatus_Outdated:
    case WGPUSurfaceGetCurrentTextureStatus_Lost:
        if (surfaceTexture.texture != nullptr) wgpuTextureRelease(surfaceTexture.texture);
        // 交换链过期/丢失: 按当前尺寸重新配置, 本帧跳过
        impl.ConfigureSurface(impl._width, impl._height);
        return false;
    case WGPUSurfaceGetCurrentTextureStatus_Timeout:
    default:
        // 含 Timeout、wgpu-native 扩展的 Occluded (0x00030001)、Error 与未知值: 跳过本帧, 无需重配
        if (surfaceTexture.texture != nullptr) wgpuTextureRelease(surfaceTexture.texture);
        return false;
    }
    if (surfaceTexture.texture == nullptr) return false;

    WGPUTextureView view = wgpuTextureCreateView(surfaceTexture.texture, nullptr);
    if (view == nullptr) {
        wgpuTextureRelease(surfaceTexture.texture);
        return false;
    }

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(impl._device, nullptr);
    if (encoder == nullptr) {
        wgpuTextureViewRelease(view);
        wgpuTextureRelease(surfaceTexture.texture);
        return false;
    }

    WGPURenderPassColorAttachment attachment = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    attachment.view = view;
    attachment.loadOp = WGPULoadOp_Clear;
    attachment.storeOp = WGPUStoreOp_Store;
    attachment.clearValue.r = clear.r;
    attachment.clearValue.g = clear.g;
    attachment.clearValue.b = clear.b;
    attachment.clearValue.a = clear.a;

    WGPURenderPassDescriptor passDescriptor = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    passDescriptor.label = MakeStringView("Caeliverse clear pass");
    passDescriptor.colorAttachmentCount = 1;
    passDescriptor.colorAttachments = &attachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDescriptor);
    if (pass == nullptr) {
        wgpuCommandEncoderRelease(encoder);
        wgpuTextureViewRelease(view);
        wgpuTextureRelease(surfaceTexture.texture);
        return false;
    }

    impl._encoder = encoder;
    impl._pass = pass;
    impl._view = view;
    impl._texture = surfaceTexture.texture;
    impl._frameActive = true;
    return true;
}

void Device::EndFrame() {
    if (_impl == nullptr) return;
    Impl& impl = *_impl;
    if (!impl._frameActive) return;

    wgpuRenderPassEncoderEnd(impl._pass);
    wgpuRenderPassEncoderRelease(impl._pass);
    impl._pass = nullptr;

    WGPUCommandBuffer commandBuffer = wgpuCommandEncoderFinish(impl._encoder, nullptr);
    wgpuCommandEncoderRelease(impl._encoder);
    impl._encoder = nullptr;

    if (commandBuffer != nullptr) {
        wgpuQueueSubmit(impl._queue, 1, &commandBuffer);
        wgpuCommandBufferRelease(commandBuffer);
    }
    (void)wgpuSurfacePresent(impl._surface);

    wgpuTextureViewRelease(impl._view);
    impl._view = nullptr;
    wgpuTextureRelease(impl._texture);
    impl._texture = nullptr;
    impl._frameActive = false;

    // 帧期间请求的 Resize: 呈现后按新尺寸重配
    if (impl._pendingWidth > 0 && impl._pendingHeight > 0) {
        if (!impl._configured || impl._width != impl._pendingWidth || impl._height != impl._pendingHeight) {
            impl.ConfigureSurface(impl._pendingWidth, impl._pendingHeight);
        }
        impl._pendingWidth = 0;
        impl._pendingHeight = 0;
    }
}

} // namespace Caeliverse::RHI
