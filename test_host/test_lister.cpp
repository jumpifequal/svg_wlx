// Build with MSVC for the same architecture as the plugin. Run from repo root.
#define IMPORT_PLUGIN
#include "../src/pch.h"
#include <commctrl.h>
#include <cstdio>
#include <cassert>
#include <initializer_list>
#include <string>

static BOOL CALLBACK find_tooltip(HWND window, LPARAM data)
{
    auto viewer = reinterpret_cast<HWND>(data);
    WCHAR name[64];
    if (GetWindow(window, GW_OWNER) == GetAncestor(viewer, GA_ROOT)
        && GetClassNameW(window, name, 64) && !wcscmp(name, TOOLTIPS_CLASSW))
    {
        SetPropW(viewer, L"test_tooltip", window);
        return FALSE;
    }
    return TRUE;
}

int wmain(int argc, wchar_t** argv)
{
    _set_error_mode(_OUT_TO_STDERR);
    assert(argc == 5 || argc == 6); // plugin, WebP fixtures, INI, optional runtime folder
    auto dll = LoadLibraryW(argv[1]);
    assert(dll);
    auto load = reinterpret_cast<decltype(&ListLoadW)>(GetProcAddress(dll, "ListLoadW"));
    auto next = reinterpret_cast<decltype(&ListLoadNextW)>(GetProcAddress(dll, "ListLoadNextW"));
    auto command = reinterpret_cast<decltype(&ListSendCommand)>(GetProcAddress(dll, "ListSendCommand"));
    auto close = reinterpret_cast<decltype(&ListCloseWindow)>(GetProcAddress(dll, "ListCloseWindow"));
    auto preview = reinterpret_cast<decltype(&ListGetPreviewBitmapW)>(GetProcAddress(dll, "ListGetPreviewBitmapW"));
    assert(load && next && command && close && preview);
    constexpr auto koi = L"samples\\Koi_carp_2.svg";
    // Reproduce a cold ListLoadW before any thumbnail initializes the parser.
    auto cold_parent = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 640, 480,
        nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
    assert(cold_parent);
    auto cold = load(cold_parent, L"samples\\1801287.svg", lcp_fittowindow);
    assert(cold);
    auto second = load(cold_parent, L"samples\\1801287.svg", 0);
    assert(second);
    close(cold);
    assert(IsWindow(second));
    close(second);
    DestroyWindow(cold_parent);
    puts("Cold ListLoadW and overlapping SVG viewers passed");
    PCWSTR paths[] = { argv[2], koi, L"samples\\bouncing-circles.svgz" };
    for (auto path : paths)
    {
        auto bitmap = preview(path, 400, 400, nullptr, 0);
        BITMAP info{};
        assert(bitmap && GetObject(bitmap, sizeof(info), &info));
        if (path == koi)
            assert(info.bmWidth == 400 && info.bmHeight == 300);
        DeleteObject(bitmap);
    }
    auto parent = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 640, 480,
        nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
    assert(parent);
    auto ini = argv[4];
    auto check_engine = [&](PCWSTR expected) {
        WCHAR value[32];
        GetPrivateProfileStringW(L"Display", L"AnimationEngine", L"missing", value, _countof(value), ini);
        assert(wcscmp(value, expected) == 0);
    };
    auto no_ini = load(parent, argv[2], lcp_fittowindow);
    assert(no_ini && GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES);
    close(no_ini);
    assert(WritePrivateProfileStringW(L"Display", L"StartupZoom", L"83", ini));
    assert(SetFileAttributesW(ini, FILE_ATTRIBUTE_READONLY));
    auto read_only = load(parent, argv[2], lcp_fittowindow);
    assert(read_only);
    check_engine(L"missing");
    close(read_only);
    assert(SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL));
    auto viewer = load(parent, argv[2], lcp_fittowindow);
    check_engine(L"auto");
    assert(GetPrivateProfileIntW(L"Display", L"StartupZoom", 0, ini) == 83);
    puts("Missing, read-only and existing INI migration passed");
    assert(viewer);
    EnumThreadWindows(GetCurrentThreadId(), find_tooltip, reinterpret_cast<LPARAM>(viewer));
    auto tip = static_cast<HWND>(RemovePropW(viewer, L"test_tooltip"));
    assert(tip);
    assert(SendMessage(tip, TTM_GETTOOLCOUNT, 0, 0) == 8);
    auto tool = [&](int id) {
        TOOLINFOW t{ TTTOOLINFOW_V2_SIZE };
        t.hwnd = viewer;
        t.uId = id;
        WCHAR label[256]{};
        t.lpszText = label;
        assert(SendMessageW(tip, TTM_GETTOOLINFOW, 0, reinterpret_cast<LPARAM>(&t)));
        assert(label[0]);
        return t.rect;
    };
    // Position the hidden host relative to the pointer without moving the user's mouse.
    auto arrow = [&](int x = 10, int y = 60) {
        POINT p;
        assert(GetCursorPos(&p));
        SetWindowPos(parent, nullptr, p.x - x, p.y - y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER);
        auto previous = GetCursor();
        SendMessage(viewer, WM_SETCURSOR, reinterpret_cast<WPARAM>(viewer), HTCLIENT);
        return SetCursor(previous) == LoadCursor(nullptr, IDC_ARROW);
    };
    auto zoom = [&] { SendMessage(viewer, WM_KEYDOWN, VK_ADD, 0); };
    assert(arrow());
    zoom();
    assert(!arrow());
    for (int i = 1; i <= 7; ++i)
    {
        auto r = tool(i);
        assert(r.left == 640 - 36 - (7 - i) * 32 && arrow(r.left + 14, r.top + 14));
    }
    auto playback = tool(8);
    assert(IsRectEmpty(&playback));
    command(viewer, lc_newparams, lcp_fittowindow | lcp_darkmode);
    assert(!arrow()); // theme change keeps manual zoom
    command(viewer, lc_newparams, lcp_fitlargeronly | lcp_fittowindow);
    zoom();
    assert(arrow()); // small image stayed at native size
    MoveWindow(viewer, 0, 0, 120, 100, FALSE);
    assert(tool(7).left == 84);
    assert(next(parent, viewer, argv[2], lcp_fitlargeronly) == LISTPLUGIN_OK);
    assert(arrow()); // 160px wide image shrank to 120px
    command(viewer, lc_newparams, 0);
    assert(!arrow()); // native size now exceeds window
    command(viewer, lc_newparams, lcp_fitlargeronly);
    assert(arrow());
    MoveWindow(viewer, 0, 0, 640, 480, FALSE);
    zoom();
    assert(arrow());
    puts("Previews, WebP sizing, zoom, toolbar tooltips and cursors passed");
    assert(next(parent, viewer, argv[3], lcp_fitlargeronly) == LISTPLUGIN_OK);
    zoom();
    assert(arrow());
    playback = tool(8);
    assert(!IsRectEmpty(&playback));
    auto click_playback = [&] {
        SendMessage(viewer, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(playback.left + 14, 22));
        SendMessage(viewer, WM_LBUTTONUP, 0, MAKELPARAM(playback.left + 14, 22));
    };
    click_playback();
    assert(!KillTimer(viewer, 2)); // paused
    click_playback();
    assert(KillTimer(viewer, 2)); // resumed
    assert(next(parent, viewer, argv[2], 0) == LISTPLUGIN_OK);
    playback = tool(8);
    assert(IsRectEmpty(&playback));
    puts("Animated WebP sizing, pause and resume passed");
    std::wstring log = ini;
    log.replace(log.size() - 4, 4, L".webview2.log");
    auto check_report = [&](PCWSTR expected) {
        WCHAR value[128]{};
        GetPrivateProfileStringW(L"WebView2", sizeof(void*) == 8 ? L"x64" : L"x86",
            L"", value, _countof(value), log.c_str());
        fprintf(stderr, "WebView2: %ls\n", value);
        assert(wcsncmp(value, expected, wcslen(expected)) == 0);
    };
    assert(GetFileAttributesW(log.c_str()) == INVALID_FILE_ATTRIBUTES);
    if (argc == 6)
    {
        assert(WritePrivateProfileStringW(L"Display", L"WebView2Diagnostics", L"1", ini));
        assert(WritePrivateProfileStringW(L"Display", L"WebView2Folder", L".\\missing-runtime", ini));
        assert(next(parent, viewer, koi, lcp_fittowindow) == LISTPLUGIN_OK);
        assert(KillTimer(viewer, 3)); // auto fell back to native
        check_report(L"Runtime discovery");
        assert(WritePrivateProfileStringW(L"Display", L"WebView2Folder", argv[5], ini));
        assert(WritePrivateProfileStringW(L"Display", L"AnimationEngine", L"webview2", ini));
    }
    assert(next(parent, viewer, koi, lcp_fittowindow) == LISTPLUGIN_OK);
    // The playback button appears once either animation backend is ready.
    auto deadline = GetTickCount64() + 20000;
    do
    {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        playback = tool(8);
        if (!IsRectEmpty(&playback))
            break;
        MsgWaitForMultipleObjectsEx(0, nullptr, 20, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    } while (GetTickCount64() < deadline);
    if (argc == 6)
        check_report(L"Playing");
    assert(!IsRectEmpty(&playback));
    if (argc == 6)
    {
        assert(!KillTimer(viewer, 3));
        puts("WebView2 playback and missing runtime folder fallback passed");
    }
    zoom();
    assert(arrow(playback.left + 14, playback.top + 14));
    assert(next(parent, viewer, argv[2], 0) == LISTPLUGIN_OK);
    playback = tool(8);
    assert(IsRectEmpty(&playback));
    auto engine = [&](PCWSTR name) {
        assert(WritePrivateProfileStringW(L"Display", L"AnimationEngine", name, ini));
        assert(next(parent, viewer, koi, lcp_fittowindow) == LISTPLUGIN_OK);
        check_engine(name);
        playback = tool(8);
    };
    engine(L"Native");
    assert(!IsRectEmpty(&playback) && KillTimer(viewer, 3));
    // Make WebView2 startup fail in this test process even on machines with the runtime.
    assert(SetEnvironmentVariableW(L"LOCALAPPDATA", L""));
    engine(L"WebView2");
    assert(IsRectEmpty(&playback) && !KillTimer(viewer, 3));
    engine(L"invalid");
    assert(!IsRectEmpty(&playback) && KillTimer(viewer, 3));
    engine(L"auto");
    assert(!IsRectEmpty(&playback));
    puts("AnimationEngine overrides and invalid-value default passed");
    for (auto file : {koi, L"samples\\svgShadow animated.svg", L"samples\\bouncing-circles.svgz"})
    {
        assert(next(parent, viewer, file, lcp_fittowindow) == LISTPLUGIN_OK);
        playback = tool(8);
        assert(!IsRectEmpty(&playback));
        click_playback();
        assert(!KillTimer(viewer, 3));
        click_playback();
        assert(KillTimer(viewer, 3));
        SendMessage(viewer, WM_TIMER, 3, 0);
        zoom();
    }
    assert(next(parent, viewer, L"samples\\css-animation.svg", 0) == LISTPLUGIN_OK);
    playback = tool(8);
    assert(IsRectEmpty(&playback));
    assert(!KillTimer(viewer, 3));
    puts("Native SVG playback, pause, resume and static fallback passed");
    close(viewer);
    DestroyWindow(parent);
    assert(!IsWindow(tip));
    puts("Koi animation startup and navigation passed");
}
