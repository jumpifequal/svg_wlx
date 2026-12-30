// WRL needs newer SDK declarations in this translation unit only.
#if defined(SVG_WLX_WEBVIEW2) && defined(_WIN32_WINNT) && _WIN32_WINNT < 0x0601
#undef _WIN32_WINNT
#undef WINVER
#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#endif
#include "pch.h"
#include "animation_view.h"
#include "svg_source.h"

#ifdef SVG_WLX_WEBVIEW2

#include <ole2.h>
#include <WebView2.h>
#include <shlwapi.h>
#include <wincrypt.h>
#include <wrl.h>
#include <string>

#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "version.lib")

namespace {

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

#ifdef SVG_WLX_DYNAMIC_LOADER
// The static SDK loader imports tracing APIs absent on XP. Only load the
// matching SDK DLL beside the plugin, never from the viewed file's folder.
HMODULE load_webview_loader(HINSTANCE module)
{
    WCHAR path[MAX_PATH];
    auto length = GetModuleFileNameW(module, path, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return nullptr;
    auto slash = wcsrchr(path, L'\\');
    if (!slash)
        return nullptr;
#ifdef _WIN64
    constexpr auto suffix = L"x64\\WebView2Loader.dll";
#else
    constexpr auto suffix = L"x86\\WebView2Loader.dll";
#endif
    if (wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - path), suffix))
        return nullptr;
    return LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}
#endif

constexpr PCWSTR VIEWER_URL = L"https://svg-wlx.invalid/viewer";
constexpr PCWSTR IMAGE_URL = L"https://svg-wlx.invalid/image.svg";

constexpr char VIEWER_PAGE[] = R"HTML(<!doctype html>
<meta charset="utf-8">
<style>
html,body { margin:0; width:100%; height:100%; overflow:hidden }
iframe { position:absolute; border:0; display:block; pointer-events:none; }
</style>
<iframe id="image" src="https://svg-wlx.invalid/image.svg" title="Animated SVG"></iframe>
)HTML";

constexpr PCWSTR VIEWER_SCRIPT = LR"JS((() => {
    const frame = document.getElementById('image');
    const svg = frame.contentDocument?.documentElement;
    if (svg?.namespaceURI !== 'http://www.w3.org/2000/svg' || svg.localName !== 'svg')
        return false;

    if (!svg.hasAttribute('viewBox')) {
        const width = svg.width.baseVal.value;
        const height = svg.height.baseVal.value;
        if (width > 0 && height > 0)
            svg.setAttribute('viewBox', '0 0 ' + width + ' ' + height);
    }
    svg.style.setProperty('width', '100%', 'important');
    svg.style.setProperty('height', '100%', 'important');
    svg.style.setProperty('display', 'block', 'important');

    let activeCssAnimations = [];
    window.svgWlxPause = (paused) => {
        if (paused) {
            svg.pauseAnimations();
            activeCssAnimations = svg.getAnimations({subtree:true})
                .filter(animation => animation.playState === 'running');
            activeCssAnimations.forEach(animation => animation.pause());
        } else {
            svg.unpauseAnimations();
            activeCssAnimations.forEach(animation => animation.play());
            activeCssAnimations = [];
        }
        return true;
    };
    window.svgWlxLayout = (width, height, left, top, background, checker) => {
        frame.style.width = width + 'px';
        frame.style.height = height + 'px';
        frame.style.left = left + 'px';
        frame.style.top = top + 'px';
        document.body.style.background = background;
        frame.style.background = checker;
        return true;
    };
    return true;
})())JS";

std::vector<BYTE> decode_screenshot(PCWSTR json)
{
    auto key = json ? wcsstr(json, L"\"data\"") : nullptr;
    auto colon = key ? wcschr(key + 6, L':') : nullptr;
    auto start = colon ? wcschr(colon, L'"') : nullptr;
    auto end = start ? wcschr(++start, L'"') : nullptr;
    if (!end || end <= start)
        return {};
    auto length = static_cast<DWORD>(end - start);
    DWORD size = 0;
    if (!CryptStringToBinaryW(start, length, CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr))
        return {};
    std::vector<BYTE> bytes(size);
    if (!CryptStringToBinaryW(start, length, CRYPT_STRING_BASE64, bytes.data(), &size, nullptr, nullptr))
        return {};
    bytes.resize(size);
    return bytes;
}

// Opt-in, bounded diagnostics. Never record the viewed filename or SVG data.
struct WebViewReport
{
    WCHAR path[MAX_PATH]{};

    void init(HINSTANCE module)
    {
        WCHAR ini[MAX_PATH];
        auto size = GetModuleFileNameW(module, ini, MAX_PATH);
        if (!size || size >= MAX_PATH)
            return;
        auto dot = wcsrchr(ini, L'.');
        if (!dot || dot - ini + _countof(L".webview2.log") > MAX_PATH)
            return;
        wcscpy_s(dot, MAX_PATH - (dot - ini), L".ini");
        if (GetPrivateProfileIntW(L"Display", L"WebView2Diagnostics", 0, ini) == 1)
        {
            wcscpy_s(dot, MAX_PATH - (dot - ini), L".webview2.log");
            wcscpy_s(path, ini);
        }
    }

    void record(PCWSTR stage, HRESULT result = S_OK) const
    {
        if (!path[0]) return;
        WCHAR value[128];
        swprintf_s(value, L"%s (0x%08lX)", stage, static_cast<unsigned long>(result));
        WritePrivateProfileStringW(L"WebView2", sizeof(void*) == 8 ? L"x64" : L"x86", value, path);
    }
};

class WebAnimation final : public AnimationView, public std::enable_shared_from_this<WebAnimation>
{
public:
    WebAnimation(HWND parent, std::vector<BYTE> source)
        : parent_(parent), source_(std::move(source))
    {
        // Shell extensions may run in a thread whose apartment is already initialized.
        com_ = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    }

    ~WebAnimation() override
    {
        if (controller_)
            controller_->Close();
        webview_.Reset();
        controller_.Reset();
        if (host_)
            DestroyWindow(host_);
        if (SUCCEEDED(com_))
            CoUninitialize();
    }

    bool start(HINSTANCE module, PCWSTR folder)
    {
        report_.init(module);
        if (FAILED(com_) || source_.empty())
        {
            report_.record(FAILED(com_) ? L"COM apartment" : L"SVG source", FAILED(com_) ? com_ : E_FAIL);
            return false;
        }
#ifdef SVG_WLX_DYNAMIC_LOADER
        // Keep the module alive across asynchronous WebView2 callbacks.
        static PVOID volatile cached_loader = nullptr;
        auto loader = static_cast<HMODULE>(InterlockedCompareExchangePointer(&cached_loader, nullptr, nullptr));
        if (!loader)
        {
            loader = load_webview_loader(module);
            if (loader && InterlockedCompareExchangePointer(&cached_loader, loader, nullptr))
                FreeLibrary(loader); // A concurrent viewer already holds the same DLL.
        }
        if (!loader)
        {
            report_.record(L"LoadLibrary WebView2Loader", HRESULT_FROM_WIN32(GetLastError()));
            return false;
        }
        auto get_version = reinterpret_cast<decltype(&GetAvailableCoreWebView2BrowserVersionString)>(
            GetProcAddress(loader, "GetAvailableCoreWebView2BrowserVersionString"));
        auto create_environment = reinterpret_cast<decltype(&CreateCoreWebView2EnvironmentWithOptions)>(
            GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions"));
        if (!get_version || !create_environment)
        {
            report_.record(L"Loader exports", E_NOINTERFACE);
            return false;
        }
#else
        auto get_version = GetAvailableCoreWebView2BrowserVersionString;
        auto create_environment = CreateCoreWebView2EnvironmentWithOptions;
#endif
        PWSTR version = nullptr;
        auto available = get_version(folder, &version);
        CoTaskMemFree(version);
        if (FAILED(available))
        {
            report_.record(L"Runtime discovery", available);
            return false;
        }

        report_.record(folder ? L"Selected runtime found" : L"Default runtime found");
        WCHAR data_dir[MAX_PATH];
        auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", data_dir, _countof(data_dir));
        if (!length || length >= _countof(data_dir)
            || wcscat_s(data_dir, L"\\svg_wlx\\WebView2") != 0)
        {
            report_.record(L"LOCALAPPDATA", E_FAIL);
            return false;
        }

        // WebView2 can complete native callbacks after the Lister window is closed.
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<PCWSTR>(module), &pinned))
        {
            report_.record(L"Pin module", HRESULT_FROM_WIN32(GetLastError()));
            return false;
        }

        // Native viewer input passes through this disabled child to its parent.
        host_ = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD | WS_DISABLED | WS_CLIPSIBLINGS,
            0, 0, 0, 0, parent_, nullptr, module, nullptr);
        if (!host_)
        {
            report_.record(L"Host window", HRESULT_FROM_WIN32(GetLastError()));
            return false;
        }

        auto started = create_environment(folder, data_dir, nullptr,
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [weak = weak_from_this()](HRESULT result, ICoreWebView2Environment* environment)
                {
                    if (auto self = weak.lock())
                    {
                        if (FAILED(result) || !environment)
                            self->unavailable(L"Environment callback", result);
                        else if (!self->create_controller(environment))
                            self->unavailable(L"Create controller");
                    }
                    return S_OK;
                }).Get());
        report_.record(L"Create environment", started);
        return SUCCEEDED(started);
    }

    AnimationStatus status() const override { return status_; }
    bool can_capture() const override { return status_ == AnimationStatus::Paused && !capturing_; }

    void layout(RECT area, LONG width, LONG height, LONG pan_x, LONG pan_y,
        COLORREF background, bool checkerboard, bool dark) override
    {
        auto cx = area.right - area.left;
        auto cy = area.bottom - area.top;
        if (bounds_.left != area.left || bounds_.top != area.top
            || bounds_.right != area.right || bounds_.bottom != area.bottom)
        {
            bounds_ = area;
            SetWindowPos(host_, nullptr, area.left, area.top, cx, cy, SWP_NOZORDER | SWP_NOACTIVATE);
            if (controller_)
                controller_->put_Bounds(RECT{0, 0, cx, cy});
        }
        width_ = width;
        height_ = height;
        const auto x = cx > width ? (cx - width) / 2 : -pan_x;
        const auto y = cy > height ? (cy - height) / 2 : -pan_y;
        auto checker = dark ? L"repeating-conic-gradient(#414141 0% 25%,#535353 0% 50%) 0 0/16px 16px"
                            : L"repeating-conic-gradient(#d0d0d0 0% 25%,#ededed 0% 50%) 0 0/16px 16px";
        WCHAR script[320];
        swprintf_s(script, L"svgWlxLayout(%ld,%ld,%ld,%ld,'#%02x%02x%02x','%ls')",
            width, height, x, y, GetRValue(background), GetGValue(background), GetBValue(background),
            checkerboard ? checker : L"transparent");
        if (layout_script_ != script)
        {
            layout_script_ = script;
            layout_dirty_ = true;
            apply_layout();
        }
    }

    void toggle() override
    {
        if (capturing_ || (status_ != AnimationStatus::Playing && status_ != AnimationStatus::Paused))
            return;
        const bool pause = status_ == AnimationStatus::Playing;
        set_status(pause ? AnimationStatus::Pausing : AnimationStatus::Resuming);
        auto result = webview_->ExecuteScript(pause ? L"svgWlxPause(true)" : L"svgWlxPause(false)",
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                [weak = weak_from_this(), pause](HRESULT error, PCWSTR json)
                {
                    if (auto self = weak.lock(); self && self->ready_)
                    {
                        const bool success = SUCCEEDED(error) && json && wcscmp(json, L"true") == 0;
                        self->set_status(pause == success ? AnimationStatus::Paused : AnimationStatus::Playing);
                    }
                    return S_OK;
                }).Get());
        if (FAILED(result))
            set_status(pause ? AnimationStatus::Playing : AnimationStatus::Paused);
    }

    void capture(CaptureCallback callback) override
    {
        if (!can_capture() || width_ <= 0 || height_ <= 0)
        {
            callback({});
            return;
        }
        capturing_ = true;
        capture_callback_ = std::move(callback);
        notify();
        const auto width = width_;
        const auto height = height_;
        WCHAR script[120];
        swprintf_s(script, L"svgWlxLayout(%ld,%ld,0,0,'transparent','transparent')", width, height);
        auto result = webview_->ExecuteScript(script,
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                [weak = weak_from_this(), width, height](HRESULT error, PCWSTR json)
                {
                    if (auto self = weak.lock(); self && self->capturing_)
                    {
                        if (SUCCEEDED(error) && json && wcscmp(json, L"true") == 0)
                            self->take_screenshot(width, height);
                        else
                            self->finish_capture({});
                    }
                    return S_OK;
                }).Get());
        if (FAILED(result))
            finish_capture({});
    }

private:
    void apply_layout()
    {
        if (!ready_ || capturing_ || layout_pending_ || !layout_dirty_)
            return;

        // Keep only the latest viewport when mouse events arrive faster than WebView2 can draw.
        layout_dirty_ = false;
        layout_pending_ = true;
        auto result = webview_->ExecuteScript(layout_script_.c_str(),
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                [weak = weak_from_this()](HRESULT, PCWSTR)
                {
                    if (auto self = weak.lock())
                    {
                        self->layout_pending_ = false;
                        self->apply_layout();
                    }
                    return S_OK;
                }).Get());
        if (FAILED(result))
            layout_pending_ = false;
    }

    void notify() const { PostMessageW(parent_, WM_SVG_ANIMATION_CHANGED, 0, 0); }

    void set_status(AnimationStatus status)
    {
        status_ = status;
        notify();
    }

    void unavailable(PCWSTR stage = L"Navigation or playback", HRESULT error = E_FAIL)
    {
        report_.record(stage, FAILED(error) ? error : E_FAIL);
        ready_ = false;
        if (controller_)
            controller_->put_IsVisible(FALSE);
        ShowWindow(host_, SW_HIDE);
        set_status(AnimationStatus::Unavailable);
        if (capturing_)
            finish_capture({});
    }

    bool create_controller(ICoreWebView2Environment* environment)
    {
        return SUCCEEDED(environment->CreateCoreWebView2Controller(host_,
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [weak = weak_from_this(), env = ComPtr<ICoreWebView2Environment>(environment)](
                    HRESULT error, ICoreWebView2Controller* controller)
                {
                    if (auto self = weak.lock())
                    {
                        if (FAILED(error) || !controller)
                            self->unavailable(L"Controller callback", error);
                        else if (!self->prepare_controller(controller, env.Get()))
                            self->unavailable(L"Controller setup");
                    }
                    else if (controller)
                    {
                        controller->Close();
                    }
                    return S_OK;
                }).Get()));
    }

    bool prepare_controller(ICoreWebView2Controller* controller, ICoreWebView2Environment* environment)
    {
        controller_ = controller;
        ComPtr<ICoreWebView2Controller3> pixels;
        if (FAILED(controller_.As(&pixels)) || FAILED(pixels->put_ShouldDetectMonitorScaleChanges(FALSE))
            || FAILED(pixels->put_RasterizationScale(1.0))
            || FAILED(controller_->get_CoreWebView2(&webview_)))
        {
            return false;
        }
        controller_->put_Bounds(RECT{0, 0, bounds_.right - bounds_.left, bounds_.bottom - bounds_.top});
        controller_->put_IsVisible(FALSE);

        ComPtr<ICoreWebView2Settings> settings;
        if (FAILED(webview_->get_Settings(&settings))
            || FAILED(settings->put_IsScriptEnabled(FALSE))
            || FAILED(settings->put_AreHostObjectsAllowed(FALSE))
            || FAILED(settings->put_IsWebMessageEnabled(FALSE)))
        {
            return false;
        }
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);
        settings->put_AreDefaultScriptDialogsEnabled(FALSE);

        EventRegistrationToken token;
        const auto navigation = [weak = weak_from_this()](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args)
        {
            PWSTR uri = nullptr;
            args->get_Uri(&uri);
            auto self = weak.lock();
            auto allowed = self && !self->shell_started_ && uri && wcscmp(uri, VIEWER_URL) == 0;
            if (allowed)
                self->shell_started_ = true;
            CoTaskMemFree(uri);
            return args->put_Cancel(!allowed);
        };
        const auto frame_navigation = [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args)
        {
            PWSTR uri = nullptr;
            args->get_Uri(&uri);
            auto allowed = uri && wcscmp(uri, IMAGE_URL) == 0;
            CoTaskMemFree(uri);
            return args->put_Cancel(!allowed);
        };

        if (FAILED(webview_->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL))
            || FAILED(webview_->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                [weak = weak_from_this(), env = ComPtr<ICoreWebView2Environment>(environment)](
                    ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args)
                {
                    if (auto self = weak.lock())
                        return self->respond(env.Get(), args);
                    return E_ABORT;
                }).Get(), &token))
            || FAILED(webview_->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                navigation).Get(), &token))
            || FAILED(webview_->add_FrameNavigationStarting(
                Callback<ICoreWebView2NavigationStartingEventHandler>(frame_navigation).Get(), &token))
            || FAILED(webview_->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) { return args->put_Handled(TRUE); }
                ).Get(), &token))
            || FAILED(webview_->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
                [weak = weak_from_this()](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs*)
                {
                    if (auto self = weak.lock())
                        self->unavailable();
                    return S_OK;
                }).Get(), &token))
            || FAILED(webview_->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
                [weak = weak_from_this()](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args)
                {
                    if (auto self = weak.lock())
                    {
                        BOOL success = FALSE;
                        if (SUCCEEDED(args->get_IsSuccess(&success)) && success)
                            self->load_controls();
                        else if (self->status_ == AnimationStatus::Starting)
                            self->unavailable();
                    }
                    return S_OK;
                }).Get(), &token)))
        {
            return false;
        }
        return SUCCEEDED(webview_->Navigate(VIEWER_URL));
    }

    HRESULT respond(ICoreWebView2Environment* env, ICoreWebView2WebResourceRequestedEventArgs* args)
    {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        PWSTR uri = nullptr;
        if (FAILED(args->get_Request(&request)) || FAILED(request->get_Uri(&uri)))
            return E_FAIL;
        const bool viewer = wcscmp(uri, VIEWER_URL) == 0;
        const bool image = wcscmp(uri, IMAGE_URL) == 0;
        CoTaskMemFree(uri);
        ComPtr<IStream> stream;
        PCWSTR headers = L"Cache-Control: no-store";
        if (viewer)
        {
            stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(VIEWER_PAGE), sizeof(VIEWER_PAGE) - 1));
            headers = L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
                L"Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; "
                L"frame-src https://svg-wlx.invalid/image.svg; base-uri 'none'; form-action 'none'";
        }
        else if (image)
        {
            stream.Attach(SHCreateMemStream(source_.data(), static_cast<UINT>(source_.size())));
            headers = L"Content-Type: image/svg+xml\r\nCache-Control: no-store\r\n"
                L"Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; "
                L"img-src data:; font-src data:; base-uri 'none'; form-action 'none'";
        }
        ComPtr<ICoreWebView2WebResourceResponse> response;
        const bool served = stream != nullptr;
        auto result = env->CreateWebResourceResponse(stream.Get(), served ? 200 : 403,
            served ? L"OK" : L"Forbidden", headers, &response);
        return FAILED(result) ? result : args->put_Response(response.Get());
    }

    void load_controls()
    {
        if (status_ != AnimationStatus::Starting)
            return;
        auto result = webview_->ExecuteScript(VIEWER_SCRIPT,
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                [weak = weak_from_this()](HRESULT error, PCWSTR json)
                {
                    if (auto self = weak.lock(); self && self->status_ == AnimationStatus::Starting)
                    {
                        if (SUCCEEDED(error) && json && wcscmp(json, L"true") == 0)
                            self->initialize_background();
                        else
                            self->unavailable();
                    }
                    return S_OK;
                }).Get());
        if (FAILED(result))
            unavailable();
    }

    void initialize_background()
    {
        auto result = webview_->CallDevToolsProtocolMethod(L"Emulation.setDefaultBackgroundColorOverride",
            LR"({"color":{"r":0,"g":0,"b":0,"a":0}})",
            Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
                [weak = weak_from_this()](HRESULT error, PCWSTR)
                {
                    if (auto self = weak.lock(); self && self->status_ == AnimationStatus::Starting)
                    {
                        if (FAILED(error))
                        {
                            self->unavailable();
                        }
                        else
                        {
                            self->report_.record(L"Playing");
                            self->ready_ = true;
                            self->apply_layout();
                            ShowWindow(self->host_, SW_SHOWNA);
                            self->controller_->put_IsVisible(TRUE);
                            self->set_status(AnimationStatus::Playing);
                        }
                    }
                    return S_OK;
                }).Get());
        if (FAILED(result))
            unavailable();
    }

    void take_screenshot(LONG width, LONG height)
    {
        WCHAR options[220];
        swprintf_s(options,
            LR"({"format":"png","fromSurface":true,"captureBeyondViewport":true,"clip":{"x":0,"y":0,"width":%ld,"height":%ld,"scale":1}})",
            width, height);
        auto result = webview_->CallDevToolsProtocolMethod(L"Page.captureScreenshot", options,
            Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
                [weak = weak_from_this()](HRESULT error, PCWSTR json)
                {
                    if (auto self = weak.lock(); self && self->capturing_)
                        self->finish_capture(SUCCEEDED(error) ? decode_screenshot(json) : std::vector<BYTE>{});
                    return S_OK;
                }).Get());
        if (FAILED(result))
            finish_capture({});
    }

    void finish_capture(const std::vector<BYTE>& png)
    {
        capturing_ = false;
        layout_dirty_ = true;
        apply_layout();
        auto callback = std::move(capture_callback_);
        notify();
        callback(png);
    }

    HWND parent_;
    HWND host_ = nullptr;
    HRESULT com_;
    WebViewReport report_;
    bool shell_started_ = false;
    bool ready_ = false;
    bool capturing_ = false;
    bool layout_dirty_ = false;
    bool layout_pending_ = false;
    AnimationStatus status_ = AnimationStatus::Starting;
    RECT bounds_{};
    LONG width_ = 0;
    LONG height_ = 0;
    std::vector<BYTE> source_;
    std::wstring layout_script_;
    CaptureCallback capture_callback_;
    ComPtr<ICoreWebView2Controller> controller_;
    ComPtr<ICoreWebView2> webview_;
};

} // namespace

std::shared_ptr<AnimationView> AnimationView::open(HWND parent, HINSTANCE module, PCWSTR path, PCWSTR folder)
{
#ifdef SVG_WLX_DYNAMIC_LOADER
    // XP does not support secure DLL search flags or WebView2.
    if (!GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetDefaultDllDirectories"))
        return nullptr;
#endif
    auto animation = std::make_shared<WebAnimation>(parent, read_svg_source(path, 32 * 1024 * 1024));
    return animation->start(module, folder) ? animation : nullptr;
}

#else

std::shared_ptr<AnimationView> AnimationView::open(HWND, HINSTANCE, PCWSTR, PCWSTR)
{
    return nullptr;
}

#endif
