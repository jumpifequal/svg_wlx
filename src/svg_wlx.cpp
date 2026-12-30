#include "pch.h"
#include "animation_view.h"
#include "native_animation.h"
#include "webp_image.h"
#include "bmp_from_svg.h"
#include "resource.h"

#include <commdlg.h>
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <new>
#include <string>
#include <wchar.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "comdlg32.lib")

////////////////////////////////////////////////////////////////////////////////

// Thumbnail flattening (Total Commander's file-list preview) always stays
// solid white regardless of svg_wlx.ini - a checkerboard would just look
// like noise at thumbnail size, and it's never been user-configurable.
static const COLORREF THUMBNAIL_BG_COLOR = RGB(0xff, 0xff, 0xff);
extern "C" int _fltused = 0;
static ATOM wnd_class = 0;

////////////////////////////////////////////////////////////////////////////////

extern "C" BYTE __ImageBase;

inline HINSTANCE hinst()
{
    return reinterpret_cast<HINSTANCE>(&__ImageBase);
}

static bool settings_path(WCHAR (&path)[MAX_PATH])
{
    auto len = GetModuleFileName(hinst(), path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH)
    {
        return false;
    }
    auto* dot = wcsrchr(path, L'.');
    return dot && wcscpy_s(dot, MAX_PATH - static_cast<size_t>(dot - path), L".ini") == 0;
}

enum class AnimationEngine { Auto, Native, WebView2 };

// A LoadLibrary plugin on XP cannot rely on compiler TLS, including
// the guards MSVC normally emits for dynamic function-local statics.
static CRITICAL_SECTION settings_lock;
struct SettingsGuard
{
    SettingsGuard() { EnterCriticalSection(&settings_lock); }
    ~SettingsGuard() { LeaveCriticalSection(&settings_lock); }
};

// Add the default only to existing, writable INIs. Never replace user values
// (including empty or unknown ones), and never write during thumbnail rendering.
static void ensure_animation_setting(PCWSTR path)
{
    DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)))
        return;

    WCHAR value[24];
    GetPrivateProfileStringW(L"Display", L"AnimationEngine", L"?", value, _countof(value), path);
    if (wcscmp(value, L"?") == 0)
    {
        // Distinguish an explicit "?" from a missing key.
        GetPrivateProfileStringW(L"Display", L"AnimationEngine", L"!", value, _countof(value), path);
        if (wcscmp(value, L"!") == 0)
            WritePrivateProfileStringW(L"Display", L"AnimationEngine", L"auto", path);
    }
}

// Read once per file. Keep the choice stable through asynchronous startup.
static AnimationEngine animation_engine(std::wstring& folder)
{
    WCHAR path[MAX_PATH] = {};
    WCHAR value[24] = {};
    if (settings_path(path))
    {
        SettingsGuard lock;
        ensure_animation_setting(path);
        GetPrivateProfileStringW(L"Display", L"AnimationEngine", L"auto", value, _countof(value), path);
        if (!_wcsicmp(value, L"native")) return AnimationEngine::Native;
        WCHAR configured[MAX_PATH + 1];
        auto count = GetPrivateProfileStringW(L"Display", L"WebView2Folder", L"",
            configured, _countof(configured), path);
        if (count)
        {
            std::wstring candidate(configured);
            for (auto& ch : candidate)
                if (ch == L'/') ch = L'\\';
            // Never resolve a runtime relative to Total Commander's current panel.
            if (candidate.front() != L'\\' && candidate.find(L':') == std::wstring::npos)
                candidate.insert(0, path, wcsrchr(path, L'\\') + 1 - path);
            WCHAR absolute[MAX_PATH];
            if (count < MAX_PATH && candidate.size() < MAX_PATH &&
                ((candidate.size() >= 3 && candidate[1] == L':' && candidate[2] == L'\\') ||
                 candidate.compare(0, 2, L"\\\\") == 0))
            {
                auto length = GetFullPathNameW(candidate.c_str(), MAX_PATH, absolute, nullptr);
                if (length && length < MAX_PATH)
                    folder = absolute;
            }
        }
        if (!_wcsicmp(value, L"webview2")) return AnimationEngine::WebView2;
    }
    return AnimationEngine::Auto;
}

enum class ColorTheme : UINT { Windows, Light, Dark, TotalCommander };

static constexpr WORD ZOOM_MIN_PERCENT = 10;
static constexpr WORD ZOOM_MAX_PERCENT = 800;
static constexpr WORD DEFAULT_STARTUP_ZOOM = 90;

struct DisplaySettings
{
    ColorTheme theme = ColorTheme::Windows;
    bool checkerboard = true;
    WORD startup_zoom = DEFAULT_STARTUP_ZOOM;
    bool follow_lister = true;
};

static constexpr PCWSTR THEME_LABELS[] = {
    L"Follow Windows", L"Always light", L"Always dark", L"Follow Total Commander"
};

static WORD parse_startup_zoom(PCWSTR text)
{
    unsigned value = 0;
    for (auto digit = text; *digit; ++digit)
    {
        if (*digit < L'0' || *digit > L'9')
            return 0;
        value = value * 10 + (*digit - L'0');
        if (value > ZOOM_MAX_PERCENT)
            return 0;
    }
    return value >= ZOOM_MIN_PERCENT ? static_cast<WORD>(value) : 0;
}

static DisplaySettings load_display_settings()
{
    DisplaySettings result;
    WCHAR path[MAX_PATH] = {};
    if (!settings_path(path))
    {
        return result;
    }

    result.follow_lister = GetPrivateProfileIntW(L"Display", L"FollowLister", 1, path) != 0;
    result.checkerboard = GetPrivateProfileIntW(L"Display", L"Checkerboard", 1, path) != 0;
    WCHAR value[16];
    if (GetPrivateProfileStringW(L"Display", L"colorTheme", L"0", value, _countof(value), path) == 1
        && value[0] >= L'0' && value[0] <= L'3')
    {
        result.theme = static_cast<ColorTheme>(value[0] - L'0');
    }
    auto length = GetPrivateProfileStringW(L"Display", L"StartupZoom", L"", value, _countof(value), path);
    if (length < _countof(value) - 1)
    {
        if (auto zoom = parse_startup_zoom(value))
            result.startup_zoom = zoom;
    }
    return result;
}

static DisplaySettings current_settings;
static bool settings_loaded = false;

static DisplaySettings display_settings()
{
    SettingsGuard lock;
    if (!settings_loaded)
    {
        current_settings = load_display_settings();
        settings_loaded = true;
    }
    return current_settings;
}

static bool save_display_settings(DisplaySettings settings)
{
    SettingsGuard lock;

    WCHAR path[MAX_PATH] = {};
    if (!settings_path(path))
    {
        return false;
    }
    WCHAR theme[] = { static_cast<WCHAR>(L'0' + static_cast<UINT>(settings.theme)), L'\0' };
    WCHAR zoom[4];
    swprintf_s(zoom, L"%u", static_cast<unsigned>(settings.startup_zoom));
    struct SettingEntry
    {
        PCWSTR key;
        PCWSTR value;
        WCHAR previous[32] = {};
        bool had_value = false;
    };
    SettingEntry entries[] = {
        { L"colorTheme", theme },
        { L"Checkerboard", settings.checkerboard ? L"1" : L"0" },
        { L"StartupZoom", zoom },
        { L"FollowLister", settings.follow_lister ? L"1" : L"0" }
    };
    for (auto& entry : entries)
    {
        entry.had_value = GetPrivateProfileStringW(L"Display", entry.key, nullptr,
            entry.previous, _countof(entry.previous), path) != 0;
        if (!WritePrivateProfileStringW(L"Display", entry.key, entry.value, path))
        {
            for (auto* saved = &entry; saved != entries;)
            {
                --saved;
                WritePrivateProfileStringW(L"Display", saved->key,
                    saved->had_value ? saved->previous : nullptr, path);
            }
            return false;
        }
    }
    ensure_animation_setting(path);
    current_settings = settings;
    settings_loaded = true;
    return true;
}

static bool use_dark_colors(ColorTheme theme, bool tc_dark)
{
    switch (theme)
    {
    case ColorTheme::Light: return false;
    case ColorTheme::Dark: return true;
    case ColorTheme::TotalCommander: return tc_dark;
    case ColorTheme::Windows:
        DWORD light = 1;
        DWORD size = sizeof(light);
        HKEY key;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
            return false;
        DWORD type = 0;
        const auto status = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr,
            &type, reinterpret_cast<BYTE*>(&light), &size);
        RegCloseKey(key);
        return status == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(light) && light == 0;
    }
    return false;
}

struct ViewerColors
{
    COLORREF background;
    COLORREF notice;
    COLORREF button;
    COLORREF border;
    COLORREF icon;
};

static const ViewerColors& viewer_colors(bool dark)
{
    static const ViewerColors light_colors = {
        RGB(0xff, 0xff, 0xff), RGB(0x60, 0x60, 0x60), RGB(0xf0, 0xf0, 0xf0),
        RGB(0xa0, 0xa0, 0xa0), RGB(0x40, 0x40, 0x40)
    };
    static const ViewerColors dark_colors = {
        RGB(0x24, 0x24, 0x24), RGB(0xd0, 0xd0, 0xd0), RGB(0x38, 0x38, 0x38),
        RGB(0x78, 0x78, 0x78), RGB(0xee, 0xee, 0xee)
    };
    return dark ? dark_colors : light_colors;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
        return InitializeCriticalSectionAndSpinCount(&settings_lock, 0);
    if (reason == DLL_PROCESS_DETACH)
    {
        DeleteCriticalSection(&settings_lock);
        if (wnd_class)
        {
            UnregisterClass(MAKEINTRESOURCE(wnd_class), hinst());
        }
    }
    return true;
}

////////////////////////////////////////////////////////////////////////////////

// Win32 has no public IDC_CLOSEDHAND constant, and there is no documented
// way to get one from the system - even wxWidgets, a mature cross-platform
// GUI library, only implements a distinct open/closed hand pair on macOS and
// falls back to the same open-hand cursor on Windows (see wxWidgets issue
// #10360, src/msw/cursor.cpp). So both hand cursors are bundled as real
// plugin resources (src/res/{open,closed}_hand.cur, declared in
// svg_wlx.rc) rather than relying on an undocumented system resource ID.
static HCURSOR closed_hand_cursor()
{
    return LoadCursor(hinst(), MAKEINTRESOURCE(IDC_CLOSED_HAND));
}

static HCURSOR open_hand_cursor()
{
    return LoadCursor(hinst(), MAKEINTRESOURCE(IDC_OPEN_HAND));
}

////////////////////////////////////////////////////////////////////////////////

static const float ZOOM_MIN  = ZOOM_MIN_PERCENT / 100.0f;
static const float ZOOM_MAX  = ZOOM_MAX_PERCENT / 100.0f;
static const float ZOOM_STEP = 1.1f;  // multiplier per wheel notch / +- press
static constexpr UINT_PTR SVG_TIMER = 3;
static constexpr UINT SVG_INTERVAL_MS = 33;
static constexpr UINT_PTR WEBP_TIMER = 2;
static const UINT_PTR COLOR_THEME_TIMER = 1;

class PaintBuffer
{
public:
    ~PaintBuffer()
    {
        if (dc_)
            DeleteDC(dc_);
        if (bitmap_)
            DeleteObject(bitmap_);
    }

    HDC get(HDC target, LONG width, LONG height)
    {
        if (width <= 0 || height <= 0)
            return nullptr;
        if (!dc_)
            dc_ = CreateCompatibleDC(target);
        if (!dc_)
            return nullptr;
        if (width_ == width && height_ == height)
            return dc_;

        auto bitmap = CreateCompatibleBitmap(target, width, height);
        if (!bitmap)
            return nullptr;
        if (!SelectObject(dc_, bitmap))
        {
            DeleteObject(bitmap);
            return nullptr;
        }
        if (bitmap_)
            DeleteObject(bitmap_);
        bitmap_ = bitmap;
        width_ = width;
        height_ = height;
        return dc_;
    }

private:
    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    LONG width_ = 0;
    LONG height_ = 0;
};

struct SvgCtxt
{
    PaintBuffer paint_buffer;
    HBITMAP bitmap;
    LONG    width;         // rendered bitmap size (at current zoom)
    LONG    height;
    LONG    client_cx;     // client size the bitmap was rendered for
    LONG    client_cy;
    LONG    target_w;      // requested box, which may differ from the bitmap's aspect ratio
    LONG    target_h;
    float   zoom;          // 1.0 = fit-to-window
    LONG    pan_x;         // top-left of the visible viewport into the
    LONG    pan_y;         // (possibly larger-than-window) zoomed bitmap
    int     wheel_accum;   // sub-notch WM_MOUSEWHEEL delta accumulator
    bool    panning;       // true while dragging with the left button held
    POINT   pan_anchor;    // client-space point where the current drag started
    LONG    pan_anchor_x;  // pan_x/pan_y at the start of the current drag
    LONG    pan_anchor_y;
    POINT   last_mouse;    // last known client-space mouse position, used as
                            // the zoom anchor for +/- keyboard zooming
    bool    is_animated;
    HHOOK   keyboard_hook;
    AnimationEngine engine = AnimationEngine::Auto;
    DWORD last_frame = 0;
    std::shared_ptr<NativeAnimation> native;
    std::shared_ptr<AnimationView> animation;
    std::shared_ptr<WebpImage> webp;
    BitmapScale scaling;
    BitmapScale lister_scaling;
    HWND tooltip;
    bool    tc_dark;       // lcp_darkmode from the host
    bool    dark;          // resolved palette for this window
    bool    checkerboard;
    WCHAR   fname[MAX_PATH];
};

inline SvgCtxt* get_ctxt(HWND hwnd)
{
    return reinterpret_cast<SvgCtxt*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
}

static AnimationStatus animation_status(const SvgCtxt* ctxt)
{
    if (ctxt->webp && ctxt->webp->animated)
        return ctxt->webp->paused ? AnimationStatus::Paused : AnimationStatus::Playing;
    if (ctxt->native)
        return ctxt->native->paused() ? AnimationStatus::Paused : AnimationStatus::Playing;
    return ctxt->animation ? ctxt->animation->status() : AnimationStatus::Unavailable;
}

static bool animation_visible(const SvgCtxt* ctxt)
{
    auto status = animation_status(ctxt);
    return status != AnimationStatus::Starting && status != AnimationStatus::Unavailable;
}

static constexpr UINT WM_SVG_TOGGLE_PLAYBACK = WM_APP + 33;
static constexpr UINT WM_SVG_FIT = WM_APP + 34;

static bool unmodified_key()
{
    return GetKeyState(VK_CONTROL) >= 0
        && GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_MENU) >= 0;
}

static HWND viewer_for_key(HWND target)
{
    auto root = GetAncestor(target, GA_ROOT);
    if (!root || root != GetForegroundWindow() || !IsWindowEnabled(root))
        return nullptr;

    GUITHREADINFO thread_info{sizeof(thread_info)};
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &thread_info)
        || (thread_info.flags & (GUI_INMENUMODE | GUI_SYSTEMMENUMODE | GUI_POPUPMENUMODE | GUI_INMOVESIZE)))
    {
        return nullptr;
    }

    for (auto window = target; window && window != root; window = GetAncestor(window, GA_PARENT))
    {
        if (GetClassLongPtrW(window, GCW_ATOM) == wnd_class)
            return window;
    }

    // Lister can focus its frame. Leave keys in sibling controls such as the file list.
    return target == root && thread_info.hwndFocus == root
        ? FindWindowExW(root, nullptr, MAKEINTATOM(wnd_class), nullptr)
        : nullptr;
}

static LRESULT CALLBACK viewer_key_proc(int code, WPARAM remove, LPARAM payload)
{
    if (code == HC_ACTION && remove == PM_REMOVE)
    {
        auto* msg = reinterpret_cast<MSG*>(payload);
        auto key = msg->wParam;
        if ((msg->message == WM_KEYDOWN || msg->message == WM_KEYUP)
            && (key == 'F' || key == VK_SPACE) && unmodified_key())
        {
            auto viewer = viewer_for_key(msg->hwnd);
            auto* ctxt = viewer ? get_ctxt(viewer) : nullptr;
            if (ctxt && ctxt->keyboard_hook && IsWindowVisible(viewer)
                && (key == 'F' || animation_visible(ctxt)))
            {
                if (msg->message == WM_KEYDOWN && !(msg->lParam & (1L << 30)))
                    PostMessageW(viewer, key == 'F' ? WM_SVG_FIT : WM_SVG_TOGGLE_PLAYBACK, 0, 0);
                msg->message = WM_NULL;
            }
        }
    }
    return CallNextHookEx(nullptr, code, remove, payload);
}

static void update_keyboard_shortcuts(SvgCtxt* ctxt, bool enabled)
{
    // Each viewer owns its hook. The first hook that handles a shortcut
    // consumes the message (WM_NULL), so other hooks cannot post it twice.
    if (enabled && !ctxt->keyboard_hook)
        ctxt->keyboard_hook = SetWindowsHookExW(WH_GETMESSAGE, viewer_key_proc, nullptr, GetCurrentThreadId());
    else if (!enabled && ctxt->keyboard_hook)
    {
        UnhookWindowsHookEx(ctxt->keyboard_hook);
        ctxt->keyboard_hook = nullptr;
    }
}

static void toggle_playback(SvgCtxt* ctxt, HWND hwnd)
{
    if (ctxt->webp && ctxt->webp->animated)
    {
        auto& image = *ctxt->webp;
        image.paused = !image.paused;
        if (image.paused)
            KillTimer(hwnd, WEBP_TIMER);
        else
            SetTimer(hwnd, WEBP_TIMER, image.delay, nullptr);
        InvalidateRect(hwnd, nullptr, false);
    }
    else if (ctxt->native)
    {
        ctxt->native->toggle();
        ctxt->last_frame = GetTickCount();
        if (ctxt->native->paused())
            KillTimer(hwnd, SVG_TIMER);
        else if (!SetTimer(hwnd, SVG_TIMER, SVG_INTERVAL_MS, nullptr))
            ctxt->native->toggle();
        InvalidateRect(hwnd, nullptr, false);
    }
    else if (ctxt->animation)
        ctxt->animation->toggle();
}

static bool can_export(const SvgCtxt* ctxt)
{
    return ctxt && ctxt->bitmap && (!ctxt->is_animated || (ctxt->webp && ctxt->webp->paused)
        || (ctxt->native && ctxt->native->paused())
        || (ctxt->animation && ctxt->animation->can_capture()));
}

static void clamp_pan(SvgCtxt* ctxt, LONG cx, LONG cy)
{
    auto max_x = (ctxt->width > cx) ? (ctxt->width - cx) : 0;
    auto max_y = (ctxt->height > cy) ? (ctxt->height - cy) : 0;
    if (ctxt->pan_x < 0) ctxt->pan_x = 0;
    if (ctxt->pan_y < 0) ctxt->pan_y = 0;
    if (ctxt->pan_x > max_x) ctxt->pan_x = max_x;
    if (ctxt->pan_y > max_y) ctxt->pan_y = max_y;
}

static const LONG ANIM_NOTICE_HEIGHT = 20;
static const LONG TOOLBAR_BTN_SIZE   = 28;
static const LONG TOOLBAR_BTN_GAP    = 4;
static const LONG TOOLBAR_BTN_MARGIN = 8;
static const LONG ANIM_TOOLBAR_HEIGHT = TOOLBAR_BTN_SIZE + 2 * TOOLBAR_BTN_MARGIN;

static void get_image_area(HWND hwnd, const SvgCtxt* ctxt, RECT& out)
{
    GetClientRect(hwnd, &out);
    if (ctxt && ctxt->is_animated)
    {
        if (animation_visible(ctxt))
        {
            out.top = (out.bottom < ANIM_TOOLBAR_HEIGHT) ? out.bottom : ANIM_TOOLBAR_HEIGHT;
        }
        else
        {
            out.bottom = (out.bottom < ANIM_NOTICE_HEIGHT) ? 0 : out.bottom - ANIM_NOTICE_HEIGHT;
        }
    }
}

static void layout_animation(SvgCtxt* ctxt, HWND hwnd)
{
    if (!ctxt->animation || animation_status(ctxt) == AnimationStatus::Unavailable)
        return;
    RECT area;
    GetClientRect(hwnd, &area);
    area.top = (area.bottom < ANIM_TOOLBAR_HEIGHT) ? area.bottom : ANIM_TOOLBAR_HEIGHT;
    ctxt->animation->layout(area, ctxt->width, ctxt->height, ctxt->pan_x, ctxt->pan_y,
        viewer_colors(ctxt->dark).background, ctxt->checkerboard, ctxt->dark);
}

static void start_native(SvgCtxt* ctxt, HWND hwnd)
{
    ctxt->animation.reset();
    ctxt->native = NativeAnimation::open(ctxt->fname);
    ctxt->last_frame = GetTickCount();
    if (ctxt->native && !SetTimer(hwnd, SVG_TIMER, SVG_INTERVAL_MS, nullptr))
        ctxt->native.reset();
}

static void open_animation(SvgCtxt* ctxt, HWND hwnd)
{
    KillTimer(hwnd, SVG_TIMER);
    ctxt->native.reset();
    KillTimer(hwnd, WEBP_TIMER);
    ctxt->animation.reset();
    ctxt->webp.reset();
    std::wstring folder;
    ctxt->engine = animation_engine(folder);
    if (WebpImage::matches(ctxt->fname))
    {
        ctxt->webp = WebpImage::open(ctxt->fname);
        ctxt->is_animated = ctxt->webp && ctxt->webp->animated;
        if (ctxt->is_animated)
            SetTimer(hwnd, WEBP_TIMER, ctxt->webp->delay, nullptr);
        return;
    }
    ctxt->is_animated = svg_file_has_animation(ctxt->fname);
    if (ctxt->is_animated)
    {
        if (ctxt->engine != AnimationEngine::Native)
            ctxt->animation = AnimationView::open(hwnd, hinst(), ctxt->fname,
                folder.empty() ? nullptr : folder.c_str());
        if (!ctxt->animation && ctxt->engine != AnimationEngine::WebView2)
            start_native(ctxt, hwnd);
    }
}

// Re-rasterizes at (client size * zoom) unless that exact size was already
// rendered. Vector re-render (rather than stretching the old bitmap) is what
// keeps the image crisp across resizes, DPI changes, and zoom changes alike -
// zooming in just asks the renderer for a bigger bitmap, and WM_PAINT blits
// only the currently-panned-to sub-rectangle of it.
static void render_for_client(SvgCtxt* ctxt, HWND hwnd, bool force = false)
{
    RECT rc;
    get_image_area(hwnd, ctxt, rc);
    auto cx = rc.right - rc.left;
    auto cy = rc.bottom - rc.top;
    if (cx <= 0 || cy <= 0)
    {
        layout_animation(ctxt, hwnd);
        return;
    }
    auto target_w = (std::max)(1L, LONG(cx * ctxt->zoom + 0.5f));
    auto target_h = (std::max)(1L, LONG(cy * ctxt->zoom + 0.5f));
    if (!force && ctxt->bitmap && (ctxt->scaling == BitmapScale::Original
        || (target_w == ctxt->target_w && target_h == ctxt->target_h)))
    {
        ctxt->client_cx = cx;
        ctxt->client_cy = cy;
        clamp_pan(ctxt, cx, cy);
        layout_animation(ctxt, hwnd);
        return;
    }
    if (ctxt->bitmap)
    {
        DeleteObject(ctxt->bitmap);
        ctxt->bitmap = nullptr;
    }
    ctxt->bitmap = bitmap_from_image(
        ctxt->fname,
        target_w,
        target_h,
        viewer_colors(ctxt->dark).background,
        ctxt->width,
        ctxt->height,
        ctxt->checkerboard,
        ctxt->scaling,
        ctxt->dark,
        ctxt->webp.get(), ctxt->native ? ctxt->native->document() : nullptr
        );
    ctxt->client_cx = cx;
    ctxt->client_cy = cy;
    ctxt->target_w = target_w;
    ctxt->target_h = target_h;
    clamp_pan(ctxt, cx, cy);
    layout_animation(ctxt, hwnd);
}

static void refresh_display_settings(SvgCtxt* ctxt, HWND hwnd)
{
    const auto settings = display_settings();
    auto dark = use_dark_colors(settings.theme, ctxt->tc_dark);
    if (ctxt->dark != dark || ctxt->checkerboard != settings.checkerboard)
    {
        ctxt->dark = dark;
        ctxt->checkerboard = settings.checkerboard;
        if (ctxt->bitmap)
        {
            render_for_client(ctxt, hwnd, true);
        }
        InvalidateRect(hwnd, nullptr, false);
    }
}

static BitmapScale lister_scale(int flags)
{
    if (flags & lcp_fitlargeronly)
        return BitmapScale::FitLargerOnly;
    return (flags & lcp_fittowindow) ? BitmapScale::Fit : BitmapScale::Original;
}

static void initial_view(SvgCtxt* ctxt, int flags, const DisplaySettings& settings)
{
    ctxt->lister_scaling = lister_scale(flags);
    ctxt->scaling = settings.follow_lister ? ctxt->lister_scaling : BitmapScale::Fit;
    ctxt->zoom = settings.follow_lister ? 1.0f : settings.startup_zoom / 100.0f;
    ctxt->pan_x = ctxt->pan_y = ctxt->wheel_accum = 0;
    ctxt->tc_dark = (flags & lcp_darkmode) != 0;
    ctxt->dark = use_dark_colors(settings.theme, ctxt->tc_dark);
    ctxt->checkerboard = settings.checkerboard;
}

static void reset_zoom(SvgCtxt* ctxt, HWND hwnd, BitmapScale scaling = BitmapScale::Fit)
{
    ctxt->zoom = 1.0f;
    ctxt->pan_x = 0;
    ctxt->pan_y = 0;
    ctxt->scaling = scaling;
    ctxt->wheel_accum = 0;
    render_for_client(ctxt, hwnd, true);
    InvalidateRect(hwnd, nullptr, false);
}

static constexpr UINT WM_SVG_EXPORT_FAILED = WM_APP + 32;

static bool copy_image(SvgCtxt* ctxt, HWND hwnd)
{
    if (!can_export(ctxt))
    {
        return false;
    }
    if (ctxt->animation)
    {
        auto animation = ctxt->animation;
        auto expected = animation.get();
        animation->capture([hwnd, expected](const std::vector<BYTE>& png)
        {
            auto* current = get_ctxt(hwnd);
            if (current && current->animation.get() == expected
                && !copy_animation_frame(hwnd, png.data(), png.size()))
            {
                PostMessageW(hwnd, WM_SVG_EXPORT_FAILED, 0, 0);
            }
        });
        return true;
    }
    if (copy_image_file(hwnd, ctxt->fname, ctxt->width, ctxt->height, ctxt->webp.get(),
        ctxt->native ? ctxt->native->document() : nullptr))
    {
        return true;
    }
    MessageBoxW(GetAncestor(hwnd, GA_ROOT), L"Could not copy the image to the clipboard.",
        L"Copy Image", MB_OK | MB_ICONERROR);
    return false;
}

static void save_image(const SvgCtxt* ctxt, HWND hwnd)
{
    if (!can_export(ctxt))
        return;
    const auto webp = ctxt->webp;
    const auto native = ctxt->native;
    const bool animated = ctxt->is_animated && !webp && !native;
    const std::weak_ptr<AnimationView> animation = ctxt->animation;
    auto owner = GetAncestor(hwnd, GA_ROOT);
    auto width = ctxt->width;
    auto height = ctxt->height;
    WCHAR source[MAX_PATH] = {};
    if (wcscpy_s(source, ctxt->fname) != 0)
    {
        return;
    }

    WCHAR folder[MAX_PATH] = {};
    auto* separator = wcsrchr(source, L'\\');
    auto* basename = separator ? separator + 1 : source;
    if (separator && wcsncpy_s(folder, source, basename - source) != 0)
    {
        return;
    }
    WCHAR path[MAX_PATH] = {};
    if (wcscpy_s(path, basename) != 0)
    {
        return;
    }
    auto* dot = wcsrchr(path, L'.');
    if (dot && dot != path)
    {
        *dot = L'\0';
    }

    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"PNG image (*.png)\0*.png\0JPEG image (*.jpg, *.jpeg)\0*.jpg;*.jpeg\0";
    dialog.nFilterIndex = 1;
    dialog.lpstrFile = path;
    dialog.nMaxFile = _countof(path);
    dialog.lpstrDefExt = L"png";
    dialog.lpstrInitialDir = folder[0] ? folder : nullptr;
    dialog.lpstrTitle = L"Save Image As";
    dialog.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST
        | OFN_NOCHANGEDIR | OFN_NOTESTFILECREATE;
    if (!GetSaveFileNameW(&dialog))
    {
        if (CommDlgExtendedError())
        {
            MessageBoxW(owner, L"Could not open the Save Image As dialog.", dialog.lpstrTitle, MB_OK | MB_ICONERROR);
        }
        return;
    }

    auto* extension = path + dialog.nFileExtension;
    auto jpeg = _wcsicmp(extension, L"jpg") == 0 || _wcsicmp(extension, L"jpeg") == 0;
    if (!jpeg && _wcsicmp(extension, L"png") != 0)
    {
        MessageBoxW(owner, L"Use a .png, .jpg, or .jpeg filename.", dialog.lpstrTitle, MB_OK | MB_ICONERROR);
        return;
    }
    if (animated)
    {
        auto player = animation.lock();
        auto* current = get_ctxt(hwnd);
        if (!player || !current || current->animation != player || !player->can_capture())
            return;
        auto expected = player.get();
        player->capture([hwnd, expected, jpeg, destination = std::wstring(path)](const std::vector<BYTE>& png)
        {
            auto* current = get_ctxt(hwnd);
            if (current && current->animation.get() == expected
                && !save_animation_frame(destination.c_str(), png.data(), png.size(), jpeg))
            {
                PostMessageW(hwnd, WM_SVG_EXPORT_FAILED, 1, 0);
            }
        });
        return;
    }
    if (!save_image_file(source, path, width, height, jpeg, webp.get(), native ? native->document() : nullptr))
    {
        MessageBoxW(owner, L"Could not save the image to the selected file.", dialog.lpstrTitle, MB_OK | MB_ICONERROR);
    }
}

static INT_PTR CALLBACK settings_dialog(HWND dialog, UINT msg, WPARAM wp, LPARAM)
{
    if (msg == WM_INITDIALOG)
    {
        const auto settings = display_settings();
        for (auto label : THEME_LABELS)
        {
            SendDlgItemMessageW(dialog, IDC_COLOR_THEME, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        }
        SendDlgItemMessageW(dialog, IDC_COLOR_THEME, CB_SETCURSEL, static_cast<WPARAM>(settings.theme), 0);
        CheckDlgButton(dialog, IDC_FOLLOW_LISTER, settings.follow_lister ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(dialog, IDC_STARTUP_ZOOM), !settings.follow_lister);
        SetDlgItemInt(dialog, IDC_STARTUP_ZOOM, settings.startup_zoom, FALSE);
        CheckDlgButton(dialog, IDC_CHECKERBOARD, settings.checkerboard ? BST_CHECKED : BST_UNCHECKED);
        return TRUE;
    }
    if (msg == WM_COMMAND)
    {
        switch (LOWORD(wp))
        {
        case IDC_FOLLOW_LISTER:
            EnableWindow(GetDlgItem(dialog, IDC_STARTUP_ZOOM),
                IsDlgButtonChecked(dialog, IDC_FOLLOW_LISTER) != BST_CHECKED);
            return TRUE;
        case IDOK:
        {
            auto selected = SendDlgItemMessageW(dialog, IDC_COLOR_THEME, CB_GETCURSEL, 0, 0);
            if (selected < 0 || selected >= static_cast<LRESULT>(_countof(THEME_LABELS)))
            {
                return TRUE;
            }
            WCHAR text[16];
            auto length = GetDlgItemTextW(dialog, IDC_STARTUP_ZOOM, text, _countof(text));
            auto zoom = length < _countof(text) - 1 ? parse_startup_zoom(text) : 0;
            bool follow = IsDlgButtonChecked(dialog, IDC_FOLLOW_LISTER) == BST_CHECKED;
            if (!zoom && follow)
                zoom = display_settings().startup_zoom;
            if (!zoom)
            {
                MessageBoxW(dialog, L"Enter an initial zoom from 10 to 800.",
                    L"SVG Viewer Settings", MB_OK | MB_ICONWARNING);
                auto edit = GetDlgItem(dialog, IDC_STARTUP_ZOOM);
                SetFocus(edit);
                SendMessageW(edit, EM_SETSEL, 0, -1);
                return TRUE;
            }
            DisplaySettings settings{ static_cast<ColorTheme>(selected),
                IsDlgButtonChecked(dialog, IDC_CHECKERBOARD) == BST_CHECKED, static_cast<WORD>(zoom), follow };
            if (!save_display_settings(settings))
            {
                MessageBoxW(dialog, L"Could not save your settings to svg_wlx.ini.",
                    L"SVG Viewer Settings", MB_OK | MB_ICONERROR);
                return TRUE;
            }
            EndDialog(dialog, IDOK);
            return TRUE;
        }
        case IDCANCEL:
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
    }
    return FALSE;
}

static void show_settings(HWND hwnd)
{
    auto owner = GetAncestor(hwnd, GA_ROOT);
    auto result = DialogBoxParamW(hinst(), MAKEINTRESOURCEW(IDD_VIEWER_SETTINGS), owner, settings_dialog, 0);
    if (result == IDOK)
    {
        if (auto* ctxt = get_ctxt(hwnd))
        {
            refresh_display_settings(ctxt, hwnd);
        }
    }
    else if (result == -1)
    {
        MessageBoxW(owner, L"Could not open the settings dialog.", L"SVG Viewer Settings", MB_OK | MB_ICONERROR);
    }
}

static void show_viewer_menu(SvgCtxt* ctxt, HWND hwnd, POINT pt)
{
    const UINT save_command = 1;
    const UINT settings_command = 2;
    const UINT copy_command = 3;
    const UINT original_command = 4;
    const UINT playback_command = 5;
    auto menu = CreatePopupMenu();
    if (!menu)
    {
        return;
    }

    auto image_flags = MF_STRING | (ctxt->bitmap ? MF_ENABLED : MF_GRAYED);
    auto export_flags = MF_STRING | (can_export(ctxt) ? MF_ENABLED : MF_GRAYED);
    auto status = animation_status(ctxt);
    if (animation_visible(ctxt))
    {
        auto playback_flags = MF_STRING | ((status == AnimationStatus::Playing || can_export(ctxt))
            ? MF_ENABLED : MF_GRAYED);
        AppendMenuW(menu, playback_flags, playback_command,
            status == AnimationStatus::Paused || status == AnimationStatus::Resuming
                ? L"&Play Animation\tSpace" : L"&Pause Animation\tSpace");
    }
    AppendMenuW(menu, image_flags, original_command, L"&Original Size (1:1)");
    AppendMenuW(menu, export_flags, copy_command, L"&Copy Image\tCtrl+C");
    AppendMenuW(menu, export_flags, save_command, L"Save &Image As...");
    AppendMenuW(menu, MF_STRING, settings_command, L"&Settings...");
    auto command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);

    // The popup runs a modal loop, so look up the window state again.
    ctxt = get_ctxt(hwnd);
    if (!ctxt)
    {
        return;
    }
    if (command == save_command && ctxt->bitmap)
    {
        save_image(ctxt, hwnd);
    }
    else if (command == copy_command)
    {
        copy_image(ctxt, hwnd);
    }
    else if (command == original_command && ctxt->bitmap)
    {
        reset_zoom(ctxt, hwnd, BitmapScale::Original);
    }
    else if (command == settings_command)
    {
        show_settings(hwnd);
    }
    else if (command == playback_command && animation_visible(ctxt))
    {
        toggle_playback(ctxt, hwnd);
    }
}

////////////////////////////////////////////////////////////////////////////////

// The toolbar is anchored at the top-right of the viewer.
enum ToolbarIcon { ICON_ZOOM_IN, ICON_ZOOM_OUT, ICON_FIT, ICON_ORIGINAL,
    ICON_COPY, ICON_SAVE, ICON_SETTINGS, ICON_PLAYBACK, ICON_COUNT };

static RECT toolbar_rect(LONG client_right, ToolbarIcon icon)
{
    auto right = client_right - TOOLBAR_BTN_MARGIN
        - (icon == ICON_PLAYBACK ? ICON_SETTINGS + 1 : ICON_SETTINGS - icon)
            * (TOOLBAR_BTN_SIZE + TOOLBAR_BTN_GAP);
    return { right - TOOLBAR_BTN_SIZE, TOOLBAR_BTN_MARGIN,
        right, TOOLBAR_BTN_MARGIN + TOOLBAR_BTN_SIZE };
}

static ToolbarIcon toolbar_hit_test(HWND hwnd, POINT pt, const SvgCtxt* ctxt)
{
    RECT client;
    GetClientRect(hwnd, &client);
    for (int i = ctxt->bitmap ? ICON_ZOOM_IN : ICON_SETTINGS;
        i <= (animation_visible(ctxt) ? ICON_PLAYBACK : ICON_SETTINGS); ++i)
    {
        auto icon = static_cast<ToolbarIcon>(i);
        auto rect = toolbar_rect(client.right, icon);
        if (PtInRect(&rect, pt))
        {
            return icon;
        }
    }
    return ICON_COUNT;
}

static void update_tooltips(SvgCtxt* ctxt, HWND hwnd, bool create = false)
{
    if (create)
    {
        INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_WIN95_CLASSES };
        InitCommonControlsEx(&controls);
        ctxt->tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
            CW_USEDEFAULT, CW_USEDEFAULT, hwnd, nullptr, hinst(), nullptr);
    }
    if (!ctxt->tooltip)
        return;

    static constexpr PCWSTR labels[] = {
        L"Zoom in (+)", L"Zoom out (-)", L"Fit to window (F)", L"Original size (1:1)",
        L"Copy image (Ctrl+C)", L"Save image as...", L"Settings", L"Play / pause animation (Space)"
    };
    static_assert(_countof(labels) == ICON_COUNT);
    RECT client;
    GetClientRect(hwnd, &client);
    // Hosts without a v6 common-controls manifest reject the larger v3 structure.
    TOOLINFOW tool{ TTTOOLINFOW_V2_SIZE };
    tool.hwnd = hwnd;
    tool.uFlags = TTF_SUBCLASS;
    for (int i = 0; i < ICON_COUNT; ++i)
    {
        tool.uId = i + 1;
        tool.lpszText = const_cast<PWSTR>(labels[i]);
        bool visible = i == ICON_PLAYBACK ? animation_visible(ctxt) : i == ICON_SETTINGS || ctxt->bitmap;
        tool.rect = visible ? toolbar_rect(client.right, static_cast<ToolbarIcon>(i)) : RECT{};
        SendMessageW(ctxt->tooltip, create ? TTM_ADDTOOLW : TTM_NEWTOOLRECTW,
            0, reinterpret_cast<LPARAM>(&tool));
    }
}

static void draw_toolbar_button(HDC hdc, const RECT& r, ToolbarIcon icon, const ViewerColors& colors,
    bool enabled = true, bool show_play = false)
{
    auto bg = CreateSolidBrush(colors.button);
    auto border = CreatePen(PS_SOLID, 1, colors.border);
    auto old_brush = SelectObject(hdc, bg);
    auto old_pen = SelectObject(hdc, border);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, 6, 6);

    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    auto ink = enabled ? colors.icon : colors.border;
    auto icon_pen = CreatePen(PS_SOLID, 1, ink);
    SelectObject(hdc, icon_pen);

    POINT origin;
    OffsetViewportOrgEx(hdc, r.left + TOOLBAR_BTN_SIZE / 2, r.top + TOOLBAR_BTN_SIZE / 2, &origin);
    auto stroke = [hdc](std::initializer_list<POINT> points)
    {
        Polyline(hdc, points.begin(), static_cast<int>(points.size()));
    };

    switch (icon)
    {
    case ICON_ZOOM_IN:
    case ICON_ZOOM_OUT:
        Ellipse(hdc, -9, -9, 6, 6);
        stroke({ {3, 5}, {8, 10}, {10, 8}, {5, 3} });
        stroke({ {-5, -2}, {2, -2} });
        if (icon == ICON_ZOOM_IN)
        {
            stroke({ {-2, -5}, {-2, 2} });
        }
        break;

    case ICON_FIT:
        stroke({ {-9, -3}, {-9, -8}, {-4, -8} });
        stroke({ {4, -8}, {9, -8}, {9, -3} });
        stroke({ {-9, 3}, {-9, 8}, {-4, 8} });
        stroke({ {4, 8}, {9, 8}, {9, 3} });
        Rectangle(hdc, -6, -5, 7, 6);
        stroke({ {-5, 4}, {-1, 0}, {1, 2}, {3, 0}, {6, 3} });
        break;

    case ICON_ORIGINAL:
        RoundRect(hdc, -11, -8, 12, 9, 4, 4);
        stroke({ {-8, -2}, {-5, -4}, {-5, 4} });
        stroke({ {-7, 4}, {-3, 4} });
        SetPixelV(hdc, 0, -2, colors.icon);
        SetPixelV(hdc, 0, 2, colors.icon);
        stroke({ {3, -2}, {6, -4}, {6, 4} });
        stroke({ {4, 4}, {8, 4} });
        break;

    case ICON_COPY:
        stroke({ {-5, 6}, {-9, 6}, {-9, -10}, {2, -10}, {2, -7} });
        stroke({ {-5, -6}, {4, -6}, {8, -2}, {8, 10}, {-5, 10}, {-5, -6} });
        stroke({ {4, -6}, {4, -2}, {8, -2} });
        stroke({ {-2, 2}, {5, 2} });
        stroke({ {-2, 5}, {5, 5} });
        break;

    case ICON_SAVE:
        stroke({ {-2, -10}, {2, -10}, {2, -1}, {6, -1},
            {0, 5}, {-6, -1}, {-2, -1}, {-2, -10} });
        stroke({ {-9, 3}, {-9, 9}, {9, 9}, {9, 3}, {6, 3} });
        stroke({ {-9, 3}, {-6, 3} });
        break;

    case ICON_PLAYBACK:
    {
        SetDCBrushColor(hdc, ink);
        SelectObject(hdc, GetStockObject(DC_BRUSH));
        if (show_play)
        {
            const POINT play[] = {{-5, -8}, {8, 0}, {-5, 8}};
            Polygon(hdc, play, _countof(play));
        }
        else
        {
            Rectangle(hdc, -6, -8, -1, 9);
            Rectangle(hdc, 2, -8, 7, 9);
        }
        break;
    }

    case ICON_SETTINGS:
    {
        const POINT outline[] = {
            {-2, -10}, {2, -10}, {3, -7}, {5, -6}, {8, -7}, {10, -3},
            {8, -1}, {8, 1}, {10, 3}, {8, 7}, {5, 6}, {3, 7}, {2, 10},
            {-2, 10}, {-3, 7}, {-5, 6}, {-8, 7}, {-10, 3}, {-8, 1},
            {-8, -1}, {-10, -3}, {-8, -7}, {-5, -6}, {-3, -7}
        };
        Polygon(hdc, outline, _countof(outline));
        Ellipse(hdc, -4, -4, 5, 5);
        break;
    }
    case ICON_COUNT:
        break;
    }

    SetViewportOrgEx(hdc, origin.x, origin.y, nullptr);
    SelectObject(hdc, old_brush);
    SelectObject(hdc, old_pen);
    DeleteObject(bg);
    DeleteObject(border);
    DeleteObject(icon_pen);
}

// Plain-text notice drawn into the bottom strip reserved by ANIM_NOTICE_
// HEIGHT/get_image_area, for SVGs that use an animation construct we can't
// play back (see svg_file_has_animation). The strip is never touched by the
// image blit, so this never overlaps any part of the picture - deliberately
// plain (no icon, no background) since that's all this needs to be.
static void draw_animated_notice(HDC hdc, HWND hwnd, COLORREF text_color, AnimationStatus status)
{
    auto label = status == AnimationStatus::Starting ? L"Starting SVG animation..."
        : L"Animation unavailable - showing a static preview";

    RECT rc;
    GetClientRect(hwnd, &rc);
    RECT strip = { rc.left, rc.bottom - ANIM_NOTICE_HEIGHT, rc.right, rc.bottom };

    auto old_font = SelectObject(hdc, GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, text_color);
    DrawText(hdc, label, -1, &strip, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, old_font);
}

// Single place zoom actually changes - the mouse wheel, +/- keys, and the
// on-screen toolbar buttons all route through this directly (no
// SendMessage-to-self indirection), so all three input paths behave
// identically. `anchor` is a point in this window's client space; the SVG
// content under it stays fixed on screen across the zoom change.
static void zoom_by(SvgCtxt* ctxt, HWND hwnd, int steps, POINT anchor)
{
    if (!ctxt || !ctxt->bitmap || steps == 0)
    {
        return;
    }

    auto old_zoom = ctxt->zoom;
    if (ctxt->scaling != BitmapScale::Fit)
    {
        // Was showing the image at native (unscaled) size rather than
        // ctxt->zoom's usual "fraction of window" meaning. Re-derive the
        // zoom level that reproduces what's actually on screen right now,
        // so the first zoom step continues smoothly instead of jumping the
        // image straight to a window-filling size.
        auto cx = (ctxt->client_cx > 0) ? ctxt->client_cx : 1;
        auto cy = (ctxt->client_cy > 0) ? ctxt->client_cy : 1;
        auto rx = float(ctxt->width) / float(cx);
        auto ry = float(ctxt->height) / float(cy);
        old_zoom = (rx > ry) ? rx : ry;
    }

    // At 1:1, very small or large SVGs can start outside the usual fit-relative range.
    auto min_zoom = (old_zoom < ZOOM_MIN) ? old_zoom : ZOOM_MIN;
    auto max_zoom = (old_zoom > ZOOM_MAX) ? old_zoom : ZOOM_MAX;
    auto new_zoom = old_zoom * powf(ZOOM_STEP, float(steps));
    if (new_zoom < min_zoom) new_zoom = min_zoom;
    if (new_zoom > max_zoom) new_zoom = max_zoom;
    if (new_zoom == old_zoom)
    {
        return;
    }

    RECT rc;
    get_image_area(hwnd, ctxt, rc);
    auto cw = rc.right - rc.left;
    auto ch = rc.bottom - rc.top;
    auto dest_x = (cw > ctxt->width) ? (cw - ctxt->width) / 2 : 0;
    auto dest_y = rc.top + ((ch > ctxt->height) ? (ch - ctxt->height) / 2 : 0);

    auto anchor_x = anchor.x - dest_x;
    auto anchor_y = anchor.y - dest_y;
    if (anchor_x < 0) anchor_x = 0;
    if (anchor_x > ctxt->width) anchor_x = ctxt->width;
    if (anchor_y < 0) anchor_y = 0;
    if (anchor_y > ctxt->height) anchor_y = ctxt->height;
    auto frac_x = float(ctxt->pan_x + anchor_x) / float(ctxt->width);
    auto frac_y = float(ctxt->pan_y + anchor_y) / float(ctxt->height);

    ctxt->zoom = new_zoom;
    ctxt->scaling = BitmapScale::Fit;
    render_for_client(ctxt, hwnd, true);

    // The letterbox offset can genuinely change between a "fit-to-window"
    // (centered) state and a "filled" (zoomed past window size) state, so it
    // must be recomputed against the post-render bitmap size, not reused
    // from before the zoom change.
    auto dest_x2 = (cw > ctxt->width) ? (cw - ctxt->width) / 2 : 0;
    auto dest_y2 = rc.top + ((ch > ctxt->height) ? (ch - ctxt->height) / 2 : 0);

    ctxt->pan_x = LONG(frac_x * ctxt->width) - (anchor.x - dest_x2);
    ctxt->pan_y = LONG(frac_y * ctxt->height) - (anchor.y - dest_y2);
    clamp_pan(ctxt, ctxt->client_cx, ctxt->client_cy);
    layout_animation(ctxt, hwnd);

    InvalidateRect(hwnd, nullptr, false);
}

// Shared by WM_LBUTTONDOWN and WM_LBUTTONDBLCLK: our window class has
// CS_DBLCLKS, so two quick clicks on the same toolbar button (e.g. mashing
// zoom+) arrive as WM_LBUTTONDOWN followed by WM_LBUTTONDBLCLK rather than
// two WM_LBUTTONDOWNs. Both must hit-test the toolbar the same way, or a
// double-click lands as a full reset-to-fit and zoom appears to "bounce"
// back to 1.0 instead of continuing to zoom in/out. Returns true if the
// point was over a toolbar button (and the corresponding action was taken).
static bool try_toolbar_click(SvgCtxt* ctxt, HWND hwnd, POINT pt)
{
    auto icon = toolbar_hit_test(hwnd, pt, ctxt);
    switch (icon)
    {
    case ICON_ZOOM_IN:
    case ICON_ZOOM_OUT:
    {
        RECT rc;
        get_image_area(hwnd, ctxt, rc);
        POINT center = { (rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2 };
        zoom_by(ctxt, hwnd, icon == ICON_ZOOM_IN ? 1 : -1, center);
        break;
    }
    case ICON_FIT:
        reset_zoom(ctxt, hwnd);
        break;
    case ICON_ORIGINAL:
        reset_zoom(ctxt, hwnd, BitmapScale::Original);
        break;
    case ICON_COPY:
        copy_image(ctxt, hwnd);
        break;
    case ICON_SAVE:
        save_image(ctxt, hwnd);
        break;
    case ICON_SETTINGS:
        show_settings(hwnd);
        break;
    case ICON_PLAYBACK:
        toggle_playback(ctxt, hwnd);
        break;
    case ICON_COUNT:
        return false;
    }
    return true;
}

////////////////////////////////////////////////////////////////////////////////

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    PAINTSTRUCT ps;
    HDC hdc;
    RECT rc;

    auto* ctxt = get_ctxt(hwnd);

    switch (msg)
    {
    case WM_PAINT:
    {
        const auto& colors = viewer_colors(ctxt && ctxt->dark);
        auto window_dc = BeginPaint(hwnd, &ps);
        GetClientRect(hwnd, &rc);
        hdc = ctxt ? ctxt->paint_buffer.get(window_dc, rc.right, rc.bottom) : nullptr;
        const auto saved_dc = hdc ? SaveDC(hdc) : 0;
        if (saved_dc)
            IntersectClipRect(hdc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right, ps.rcPaint.bottom);
        else
            hdc = window_dc;
        SetDCBrushColor(hdc, colors.background);
        FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        const bool showing_animation = ctxt && animation_visible(ctxt);
        if (ctxt && ctxt->bitmap && (!showing_animation || ctxt->webp || ctxt->native))
        {
            HDC memDC = CreateCompatibleDC(hdc);
            HGDIOBJ oldBmp = SelectObject(memDC, ctxt->bitmap);

            // Already rendered at the exact size we want to show (see
            // render_for_client) - just crop-blit the currently panned-to
            // sub-rectangle, 1:1, no GDI stretching needed. Uses the same
            // (possibly notice-strip-shortened) area render_for_client sized
            // the bitmap for, not the raw client rect.
            RECT image_rc;
            get_image_area(hwnd, ctxt, image_rc);
            auto cw = image_rc.right - image_rc.left;
            auto ch = image_rc.bottom - image_rc.top;
            auto visible_w = (ctxt->width < cw) ? ctxt->width : cw;
            auto visible_h = (ctxt->height < ch) ? ctxt->height : ch;
            auto dest_x = (cw > ctxt->width) ? (cw - ctxt->width) / 2 : 0;
            auto dest_y = (ch > ctxt->height) ? (ch - ctxt->height) / 2 : 0;

            BitBlt(
                hdc,
                dest_x,
                dest_y + image_rc.top,
                visible_w,
                visible_h,
                memDC,
                ctxt->pan_x,
                ctxt->pan_y,
                SRCCOPY
                );
            SelectObject(memDC, oldBmp);
            DeleteDC(memDC);
        }
        else if (!showing_animation)
        {
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, colors.notice);
            DrawText(
                hdc,
                L"Image unavailable",
                -1,
                &rc,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE
                );
        }
        if (ctxt)
        {
            const auto status = animation_status(ctxt);
            const bool exports_enabled = can_export(ctxt);
            for (int i = ctxt->bitmap ? ICON_ZOOM_IN : ICON_SETTINGS;
                i <= (showing_animation ? ICON_PLAYBACK : ICON_SETTINGS); ++i)
            {
                auto icon = static_cast<ToolbarIcon>(i);
                bool enabled = true;
                if (icon == ICON_COPY || icon == ICON_SAVE)
                    enabled = exports_enabled;
                else if (icon == ICON_PLAYBACK)
                    enabled = status == AnimationStatus::Playing || exports_enabled;
                draw_toolbar_button(hdc, toolbar_rect(rc.right, icon), icon, colors, enabled,
                    status == AnimationStatus::Paused || status == AnimationStatus::Resuming);
            }
            if (ctxt->is_animated && !showing_animation)
            {
                draw_animated_notice(hdc, hwnd, colors.notice, status);
            }
        }
        if (saved_dc)
        {
            // Present the background, image and controls together to avoid a visible erase.
            RestoreDC(hdc, saved_dc);
            const auto& dirty = ps.rcPaint;
            BitBlt(window_dc, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top,
                hdc, dirty.left, dirty.top, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;  // handled in WM_PAINT

    case WM_SVG_ANIMATION_CHANGED:
        if (ctxt)
        {
            // WebView2 can fail asynchronously during environment or controller creation.
            if (ctxt->animation && ctxt->animation->status() == AnimationStatus::Unavailable)
            {
                if (ctxt->engine == AnimationEngine::Auto)
                    start_native(ctxt, hwnd);
                else
                    ctxt->animation.reset();
                render_for_client(ctxt, hwnd, true);
            }
            get_image_area(hwnd, ctxt, rc);
            if (ctxt->client_cx != rc.right - rc.left || ctxt->client_cy != rc.bottom - rc.top)
                render_for_client(ctxt, hwnd);
            update_tooltips(ctxt, hwnd);
            InvalidateRect(hwnd, nullptr, false);
        }
        return 0;

    case WM_SVG_TOGGLE_PLAYBACK:
        if (ctxt && animation_visible(ctxt))
            toggle_playback(ctxt, hwnd);
        return 0;

    case WM_SVG_FIT:
        if (ctxt)
            reset_zoom(ctxt, hwnd);
        return 0;

    case WM_SVG_EXPORT_FAILED:
        if (ctxt)
        {
            auto owner = GetAncestor(hwnd, GA_ROOT);
            MessageBoxW(owner, wp ? L"Could not save the paused frame." : L"Could not copy the paused frame.",
                wp ? L"Save Image As" : L"Copy Image", MB_OK | MB_ICONERROR);
        }
        return 0;

    case WM_MOVE:
        if (ctxt)
            layout_animation(ctxt, hwnd);
        break;

    case WM_SETCURSOR:
        if (ctxt && LOWORD(lp) == HTCLIENT)
        {
            POINT pt;
            const bool over_button = GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)
                && toolbar_hit_test(hwnd, pt, ctxt) != ICON_COUNT;
            if (ctxt->panning)
            {
                SetCursor(closed_hand_cursor());
            }
            else if (!over_button && ctxt->bitmap
                && (ctxt->width > ctxt->client_cx || ctxt->height > ctxt->client_cy))
            {
                SetCursor(open_hand_cursor());
            }
            else
            {
                SetCursor(LoadCursor(nullptr, IDC_ARROW));
            }
            return TRUE;
        }
        break;

    case WM_SIZE:
        if (ctxt)
        {
            render_for_client(ctxt, hwnd);
            update_tooltips(ctxt, hwnd);
            InvalidateRect(hwnd, nullptr, false);
        }
        return 0;

    case WM_TIMER:
        if (ctxt && wp == SVG_TIMER && ctxt->native && !ctxt->native->paused())
        {
            // Avoid rasterizing hidden tabs and minimized windows. Elapsed time
            // still advances when the viewer becomes visible again.
            if (!IsWindowVisible(hwnd) || IsIconic(GetAncestor(hwnd, GA_ROOT)))
                return 0;
            DWORD now = GetTickCount();
            try
            {
                ctxt->native->advance(now - ctxt->last_frame);
                ctxt->last_frame = now;
                render_for_client(ctxt, hwnd, true);
            }
            catch (const std::bad_alloc&)
            {
                KillTimer(hwnd, SVG_TIMER);
                ctxt->native.reset();
                render_for_client(ctxt, hwnd, true);
                update_tooltips(ctxt, hwnd);
            }
            InvalidateRect(hwnd, nullptr, false);
            return 0;
        }
        if (ctxt && wp == WEBP_TIMER && ctxt->webp && ctxt->webp->animated && !ctxt->webp->paused)
        {
            KillTimer(hwnd, WEBP_TIMER);
            if (ctxt->webp->advance())
            {
                render_for_client(ctxt, hwnd, true);
                SetTimer(hwnd, WEBP_TIMER, ctxt->webp->delay, nullptr);
            }
            else
                ctxt->webp->paused = true;
            InvalidateRect(hwnd, nullptr, false);
            return 0;
        }
        if (ctxt && wp == COLOR_THEME_TIMER)
        {
            refresh_display_settings(ctxt, hwnd);
            return 0;
        }
        break;

    case WM_MOUSEWHEEL:
        if (ctxt && ctxt->bitmap)
        {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            ScreenToClient(hwnd, &pt);  // WM_MOUSEWHEEL coords are in screen space

            ctxt->wheel_accum += GET_WHEEL_DELTA_WPARAM(wp);
            if (abs(ctxt->wheel_accum) < WHEEL_DELTA)
            {
                return 0;
            }
            auto steps = ctxt->wheel_accum / WHEEL_DELTA;
            ctxt->wheel_accum %= WHEEL_DELTA;

            zoom_by(ctxt, hwnd, steps, pt);
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (ctxt)
        {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            if (try_toolbar_click(ctxt, hwnd, pt))
            {
                return 0;
            }
            if (!ctxt->bitmap)
            {
                return 0;
            }

            SetFocus(hwnd);
            ctxt->panning = true;
            ctxt->pan_anchor.x = GET_X_LPARAM(lp);
            ctxt->pan_anchor.y = GET_Y_LPARAM(lp);
            ctxt->pan_anchor_x = ctxt->pan_x;
            ctxt->pan_anchor_y = ctxt->pan_y;
            SetCapture(hwnd);
        }
        return 0;

    case WM_MOUSEMOVE:
        if (ctxt)
        {
            ctxt->last_mouse.x = GET_X_LPARAM(lp);
            ctxt->last_mouse.y = GET_Y_LPARAM(lp);
            if (ctxt->panning)
            {
                get_image_area(hwnd, ctxt, rc);
                auto dx = ctxt->last_mouse.x - ctxt->pan_anchor.x;
                auto dy = ctxt->last_mouse.y - ctxt->pan_anchor.y;
                auto previous_x = ctxt->pan_x;
                auto previous_y = ctxt->pan_y;
                ctxt->pan_x = ctxt->pan_anchor_x - dx;
                ctxt->pan_y = ctxt->pan_anchor_y - dy;
                clamp_pan(ctxt, rc.right - rc.left, rc.bottom - rc.top);
                if (ctxt->pan_x != previous_x || ctxt->pan_y != previous_y)
                {
                    if (ctxt->animation && animation_visible(ctxt))
                        layout_animation(ctxt, hwnd);
                    else
                        InvalidateRect(hwnd, &rc, false);
                }
            }
        }
        return 0;

    case WM_LBUTTONUP:
        if (ctxt && ctxt->panning)
        {
            ctxt->panning = false;
            ReleaseCapture();
        }
        return 0;

    case WM_LBUTTONDBLCLK:
        if (ctxt && ctxt->bitmap)
        {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            if (toolbar_hit_test(hwnd, pt, ctxt) != ICON_PLAYBACK && !try_toolbar_click(ctxt, hwnd, pt))
            {
                reset_zoom(ctxt, hwnd);
            }
        }
        return 0;

    case WM_CONTEXTMENU:
        if (ctxt)
        {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            if (pt.x == -1 && pt.y == -1)
            {
                pt = { TOOLBAR_BTN_MARGIN, TOOLBAR_BTN_MARGIN };
                ClientToScreen(hwnd, &pt);
            }
            show_viewer_menu(ctxt, hwnd, pt);
            return 0;
        }
        break;

    case WM_KEYDOWN:
        if (ctxt && wp == VK_SPACE && unmodified_key() && animation_visible(ctxt))
        {
            if (!(lp & (1L << 30)))
                toggle_playback(ctxt, hwnd);
            return 0;
        }
        if (ctxt && wp == 'C' && GetKeyState(VK_CONTROL) < 0)
        {
            copy_image(ctxt, hwnd);
            return 0;
        }
        if (ctxt && wp == 'F' && unmodified_key())
        {
            reset_zoom(ctxt, hwnd);
            return 0;
        }
        if (ctxt
            && (wp == VK_OEM_PLUS || wp == VK_ADD || wp == VK_OEM_MINUS || wp == VK_SUBTRACT))
        {
            auto steps = (wp == VK_OEM_PLUS || wp == VK_ADD) ? 1 : -1;
            zoom_by(ctxt, hwnd, steps, ctxt->last_mouse);
            return 0;
        }
        break;

    case WM_GETDLGCODE:
        // Total Commander's Lister frame runs its own dialog-style message
        // loop; without this, WM_KEYDOWN for F/+/-/arrows never reaches this
        // window at all - the frame consumes them as dialog navigation before
        // wnd_proc ever sees them. GPXLister.cpp (a sibling WLX plugin,
        // read-only reference) does the same.
        return DLGC_WANTALLKEYS | DLGC_WANTCHARS;

    case WM_DESTROY:
        if (ctxt)
        {
            if (ctxt->tooltip)
                DestroyWindow(ctxt->tooltip);
            update_keyboard_shortcuts(ctxt, false);
            KillTimer(hwnd, WEBP_TIMER);
            KillTimer(hwnd, SVG_TIMER);
            KillTimer(hwnd, COLOR_THEME_TIMER);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);
            if (ctxt->bitmap)
            {
                DeleteObject(ctxt->bitmap);
            }
            delete ctxt;
        }
        return 0;
    }

    return DefWindowProc(hwnd, msg, wp, lp);
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API void WINAPI ListGetDetectString(PSTR detect_str, int maxlen)
{
    if (maxlen <= 0)
    {
        return;
    }
    static const CHAR ds[] = "EXT=\"SVG\" | EXT=\"SVGZ\" | EXT=\"WEBP\"";
    strncpy(detect_str, ds, maxlen - 1);
    detect_str[maxlen - 1] = '\0';
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API HBITMAP WINAPI ListGetPreviewBitmapW(
    PCWSTR fname,
    int width,
    int height,
    BYTE*,
    int
    )
{
    LONG dummy_w, dummy_h;
    auto webp = WebpImage::matches(fname) ? WebpImage::open(fname) : nullptr;
    return bitmap_from_image(fname, width, height, THUMBNAIL_BG_COLOR, dummy_w, dummy_h,
        false, BitmapScale::Fit, false, webp.get());
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API HWND WINAPI ListLoadW(HWND parent, PCWSTR fname, int flags)
{
    auto* ctxt = new (std::nothrow) SvgCtxt{};
    if (!ctxt)
    {
        return nullptr;
    }

    if (wnd_class == 0)
    {
        WNDCLASS wc{};
        wc.lpfnWndProc    = wnd_proc;
        wc.hInstance      = hinst();
        wc.hCursor        = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName  = L"svg_wlx";
        wc.style          = CS_DBLCLKS;
        wnd_class = RegisterClass(&wc);
        if (wnd_class == 0)
        {
            delete ctxt;
            return nullptr;
        }
    }

    RECT rc;
    GetClientRect(parent, &rc);
    auto width = rc.right - rc.left;
    auto height = rc.bottom - rc.top;
    auto hwnd = CreateWindow(
        MAKEINTRESOURCE(wnd_class),
        L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        0,
        0,
        width,
        height,
        parent,
        nullptr,
        hinst(),
        nullptr
        );
    if (hwnd)
    {
        const auto settings = display_settings();
        ctxt->bitmap = nullptr;
        ctxt->client_cx = 0;
        ctxt->client_cy = 0;
        initial_view(ctxt, flags, settings);
        ctxt->panning = false;
        ctxt->last_mouse.x = width / 2;
        ctxt->last_mouse.y = height / 2;
        wcsncpy_s(ctxt->fname, MAX_PATH, fname, _TRUNCATE);
        SetWindowLongPtr(
            hwnd,
            GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(ctxt)
            );
        update_keyboard_shortcuts(ctxt, true);
        open_animation(ctxt, hwnd);
        render_for_client(ctxt, hwnd, true);
        update_tooltips(ctxt, hwnd, true);
        // A Lister child may not receive the Windows theme broadcast sent to
        // top-level windows. Also picks up settings changes from other views.
        SetTimer(hwnd, COLOR_THEME_TIMER, 1000, nullptr);
        // Without this, the window can sit unfocused until the user clicks
        // it, and WM_GETDLGCODE alone does not help until focus is actually
        // here - matches the pattern used by GPXLister.cpp (a sibling WLX
        // plugin, read-only reference), which sets focus right after create.
        SetFocus(hwnd);
    }
    else
    {
        delete ctxt;
    }
    return hwnd;
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API HWND WINAPI ListLoad(HWND parent, PSTR fname, int flags)
{
    int wchars = MultiByteToWideChar(CP_ACP, 0, fname, -1, nullptr, 0);
    if (wchars <= 0)
    {
        return nullptr;
    }
    auto* wfname = static_cast<PWSTR>(malloc(wchars * sizeof(WCHAR)));
    if (!wfname)
    {
        return nullptr;
    }
    MultiByteToWideChar(CP_ACP, 0, fname, -1, wfname, wchars);
    auto hwnd = ListLoadW(parent, wfname, flags);
    free(wfname);
    return hwnd;
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API void WINAPI ListCloseWindow(HWND list_wnd)
{
    DestroyWindow(list_wnd);
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API int WINAPI ListLoadNextW(HWND, HWND svg_wnd, PCWSTR fname, int flags)
{
    auto* ctxt = get_ctxt(svg_wnd);
    if (!ctxt)
    {
        return LISTPLUGIN_ERROR;
    }

    const auto settings = display_settings();
    wcsncpy_s(ctxt->fname, MAX_PATH, fname, _TRUNCATE);
    open_animation(ctxt, svg_wnd);
    initial_view(ctxt, flags, settings);
    render_for_client(ctxt, svg_wnd, true);
    update_tooltips(ctxt, svg_wnd);
    InvalidateRect(svg_wnd, nullptr, false);
    return ctxt->bitmap ? LISTPLUGIN_OK : LISTPLUGIN_ERROR;
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API int WINAPI ListLoadNext(HWND parent, HWND svg_wnd, PSTR fname, int flags)
{
    int wchars = MultiByteToWideChar(CP_ACP, 0, fname, -1, nullptr, 0);
    if (wchars <= 0)
    {
        return LISTPLUGIN_ERROR;
    }
    auto* wfname = static_cast<PWSTR>(malloc(wchars * sizeof(WCHAR)));
    if (!wfname)
    {
        return LISTPLUGIN_ERROR;
    }
    MultiByteToWideChar(CP_ACP, 0, fname, -1, wfname, wchars);
    auto result = ListLoadNextW(parent, svg_wnd, wfname, flags);
    free(wfname);
    return result;
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API int WINAPI ListSendCommand(HWND ListWin, int Command, int Parameter)
{
    if (Command == lc_copy)
    {
        return copy_image(get_ctxt(ListWin), ListWin) ? LISTPLUGIN_OK : LISTPLUGIN_ERROR;
    }

    // Apply Lister's fit command to the SVG. Keep viewer zoom local because
    // sending itm_fit back would change Lister's preference for other files.
    if (Command == lc_newparams)
    {
        auto* ctxt = get_ctxt(ListWin);
        if (ctxt)
        {
            auto tc_dark = (Parameter & lcp_darkmode) != 0;
            auto scaling = lister_scale(Parameter);
            if (scaling != ctxt->lister_scaling)
            {
                ctxt->lister_scaling = scaling;
                ctxt->tc_dark = tc_dark;
                ctxt->dark = use_dark_colors(display_settings().theme, tc_dark);
                reset_zoom(ctxt, ListWin, scaling);
            }
            else if (tc_dark != ctxt->tc_dark)
            {
                // A theme-only notification can also carry the current fit flag.
                ctxt->tc_dark = tc_dark;
                refresh_display_settings(ctxt, ListWin);
            }
        }
    }
    return LISTPLUGIN_OK;
}

////////////////////////////////////////////////////////////////////////////////

PLUGIN_API void WINAPI ListSetDefaultParams(ListDefaultParamStruct*)
{
}

////////////////////////////////////////////////////////////////////////////////
