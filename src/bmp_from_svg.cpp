#include "pch.h"
#include "bmp_from_svg.h"
#include "svg_source.h"
#include "svg_guard.h"
#include "webp_image.h"

#include "lunasvg.h"
#include "plutovg.h"

#include <cstdio>
#include <wchar.h>

////////////////////////////////////////////////////////////////////////////////

// Absolute ceiling on the requested render box, independent of zoom level or
// the SVG's own declared size. Without this, a large/adversarial SVG combined
// with the zoom feature's up-to-8x multiplier on a maximized window could
// drive renderToBitmap()/CreateDIBSection() toward multi-gigabyte allocations.
static const LONG MAX_RENDER_DIMENSION = 8192;

////////////////////////////////////////////////////////////////////////////////

// Classic image-editor checkerboard: two neutral grays, 8x8 screen-pixel
// cells anchored at the bitmap's own (0,0) so it re-tiles cleanly at any
// render size (zoom re-renders the whole bitmap rather than stretching it).
static const int CHECKER_CELL = 8;
inline BYTE checker_shade(LONG x, LONG y, bool dark)
{
    auto alternate = ((x / CHECKER_CELL) + (y / CHECKER_CELL)) & 1;
    return alternate ? (dark ? 0x48 : 0xC0) : (dark ? 0x70 : 0xFF);
}

////////////////////////////////////////////////////////////////////////////////

// Case-insensitive substring search over a length-bounded, non-null-
// terminated buffer (the file content as read - not safe to hand to strstr).
static bool contains_ci(const char* data, DWORD len, const char* needle)
{
    auto nlen = strlen(needle);
    if (nlen == 0 || len < nlen)
    {
        return false;
    }
    for (DWORD i = 0; i + nlen <= len; i++)
    {
        size_t j = 0;
        for (; j < nlen; j++)
        {
            auto a = data[i + j];
            if (a >= 'A' && a <= 'Z') a = char(a + 32);
            if (a != needle[j])
            {
                break;
            }
        }
        if (j == nlen)
        {
            return true;
        }
    }
    return false;
}

// Detect declarative SMIL and CSS constructs to select the animation viewer.
static bool svg_source_has_animation(const char* data, DWORD len)
{
    if (contains_ci(data, len, "<animate"))  // covers the whole animate* family
    {
        return true;
    }
    if (contains_ci(data, len, "@keyframes")
        || contains_ci(data, len, "animation:")
        || contains_ci(data, len, "animation-name"))
    {
        return true;
    }
    // "<set" alone would also match a hypothetical "<settings" tag, so
    // require a real tag boundary after it.
    static const char* SET = "<set";
    auto slen = strlen(SET);
    for (DWORD i = 0; i + slen <= len; i++)
    {
        size_t j = 0;
        for (; j < slen; j++)
        {
            auto a = data[i + j];
            if (a >= 'A' && a <= 'Z') a = char(a + 32);
            if (a != SET[j])
            {
                break;
            }
        }
        if (j == slen && i + slen < len)
        {
            auto next = data[i + slen];
            if (next == ' ' || next == '\t' || next == '\r' || next == '\n'
                || next == '>' || next == '/')
            {
                return true;
            }
        }
    }
    return false;
}

bool svg_file_has_animation(PCWSTR fname)
{
    const auto bytes = read_svg_source(fname);
    return !bytes.empty()
        && svg_source_has_animation(reinterpret_cast<const char*>(bytes.data()), static_cast<DWORD>(bytes.size()));
}

////////////////////////////////////////////////////////////////////////////////

static std::unique_ptr<lunasvg::Document> load_svg(PCWSTR fname)
{
    const auto bytes = read_svg_source(fname);
    if (bytes.empty())
        return nullptr;

    // LunaSVG expects markup rather than a UTF-8 byte order mark.
    auto* content = reinterpret_cast<const char*>(bytes.data());
    auto size = bytes.size();
    if (size >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
    {
        content += 3;
        size -= 3;
    }
    return lunasvg::Document::loadFromData(content, size);
}

template<typename Encode>
static bool write_image_file(PCWSTR destination, Encode encode)
{
    // Encode beside the destination so a failed export leaves any existing file intact.
    WCHAR folder[MAX_PATH] = {};
    if (wcscpy_s(folder, destination) != 0)
    {
        return false;
    }
    auto* filename = wcsrchr(folder, L'\\');
    if (!filename)
    {
        return false;
    }
    filename[1] = L'\0';
    WCHAR temp[MAX_PATH];
    if (!GetTempFileNameW(folder, L"svg", 0, temp))
    {
        return false;
    }

    bool saved = false;
    if (auto* file = _wfopen(temp, L"wb"))
    {
        auto encoded = encode(file);
        auto write_failed = std::ferror(file);
        auto close_failed = std::fclose(file);
        saved = encoded && !write_failed && !close_failed
            && MoveFileExW(temp, destination, MOVEFILE_REPLACE_EXISTING);
    }
    if (!saved)
    {
        DeleteFileW(temp);
    }
    return saved;
}

static bool save_bitmap(const lunasvg::Bitmap& bitmap, PCWSTR destination, bool jpeg)
{
    if (bitmap.isNull())
    {
        return false;
    }
    return write_image_file(destination, [&](std::FILE* file)
    {
        auto write_chunk = [](void* closure, void* data, int size)
        {
            std::fwrite(data, 1, size, static_cast<std::FILE*>(closure));
        };
        return jpeg ? plutovg_surface_write_to_jpg_stream(bitmap.surface(), write_chunk, file, 90)
            : bitmap.writeToPng(write_chunk, file);
    });
}

static lunasvg::Bitmap render_svg(PCWSTR source, LONG width, LONG height, lunasvg::Document* frame, bool jpeg)
{
    SvgGuard guard;
    auto loaded = frame ? nullptr : load_svg(source);
    auto doc = frame ? frame : loaded.get();
    return doc ? doc->renderToBitmap(width, height, jpeg ? 0xFFFFFFFFu : 0u) : lunasvg::Bitmap();
}

bool save_image_file(PCWSTR source, PCWSTR destination, LONG width, LONG height, bool jpeg, const WebpImage* webp, lunasvg::Document* frame)
{
    if (webp)
        return save_bitmap(webp->render(width, height, jpeg), destination, jpeg);
    return save_bitmap(render_svg(source, width, height, frame, jpeg), destination, jpeg);
}

static bool copy_bitmap(HWND owner, lunasvg::Bitmap bitmap)
{
    if (bitmap.isNull())
    {
        return false;
    }
    bitmap.convertToRGBA();

    BITMAPV5HEADER header = {};
    header.bV5Size = sizeof(header);
    header.bV5Width = bitmap.width();
    header.bV5Height = -bitmap.height();
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5SizeImage = bitmap.width() * bitmap.height() * 4;
    header.bV5RedMask = 0x00FF0000;
    header.bV5GreenMask = 0x0000FF00;
    header.bV5BlueMask = 0x000000FF;
    header.bV5AlphaMask = 0xFF000000;
    header.bV5CSType = LCS_sRGB;
    header.bV5Intent = LCS_GM_IMAGES;
    auto data = GlobalAlloc(GMEM_MOVEABLE, sizeof(header) + header.bV5SizeImage);
    if (!data)
    {
        return false;
    }
    auto* dib = static_cast<BITMAPV5HEADER*>(GlobalLock(data));
    if (!dib)
    {
        GlobalFree(data);
        return false;
    }
    *dib = header;
    auto* bgra = reinterpret_cast<BYTE*>(dib + 1);
    for (int y = 0; y < bitmap.height(); ++y)
    {
        auto* rgba = bitmap.data() + y * bitmap.stride();
        for (int x = 0; x < bitmap.width(); ++x, rgba += 4, bgra += 4)
        {
            bgra[0] = rgba[2];
            bgra[1] = rgba[1];
            bgra[2] = rgba[0];
            bgra[3] = rgba[3];
        }
    }
    GlobalUnlock(data);

    bool copied = false;
    if (OpenClipboard(owner))
    {
        copied = EmptyClipboard() && SetClipboardData(CF_DIBV5, data);
        CloseClipboard();
    }
    if (!copied)
    {
        GlobalFree(data);
    }
    return copied;
}

bool copy_image_file(HWND owner, PCWSTR source, LONG width, LONG height, const WebpImage* webp, lunasvg::Document* frame)
{
    if (webp)
        return copy_bitmap(owner, webp->render(width, height));
    return copy_bitmap(owner, render_svg(source, width, height, frame, false));
}

bool copy_animation_frame(HWND owner, const BYTE* png, size_t size)
{
    return size && size <= INT_MAX && copy_bitmap(owner,
        lunasvg::Bitmap(plutovg_surface_load_from_image_data(png, static_cast<int>(size))));
}

bool save_animation_frame(PCWSTR destination, const BYTE* png, size_t size, bool jpeg)
{
    if (!size || size > INT_MAX)
        return false;
    if (!jpeg)
        return write_image_file(destination, [&](std::FILE* file) { return std::fwrite(png, 1, size, file) == size; });

    lunasvg::Bitmap bitmap(plutovg_surface_load_from_image_data(png, static_cast<int>(size)));
    if (bitmap.isNull())
        return false;
    // PlutoVG stores premultiplied BGRA. Blend each pixel over white for JPEG.
    for (int y = 0; y < bitmap.height(); ++y)
    {
        auto* pixel = bitmap.data() + y * bitmap.stride();
        for (int x = 0; x < bitmap.width(); ++x, pixel += 4)
        {
            auto white = 255 - pixel[3];
            pixel[0] += white;
            pixel[1] += white;
            pixel[2] += white;
            pixel[3] = 255;
        }
    }
    return save_bitmap(bitmap, destination, true);
}

HBITMAP bitmap_from_image(
    PCWSTR fname,
    LONG max_width,
    LONG max_height,
    COLORREF back_color,
    LONG& width,
    LONG& height,
    bool checkerboard,
    BitmapScale scaling,
    bool dark_checkerboard,
    const WebpImage* webp, lunasvg::Document* frame
    )
{
    SvgGuard guard;
    auto loaded = frame || webp || WebpImage::matches(fname) ? nullptr : load_svg(fname);
    auto doc = frame ? frame : loaded.get();
    if (!doc && !webp)
    {
        return nullptr;
    }

    auto doc_width = webp ? float(webp->width) : doc->width();
    auto doc_height = webp ? float(webp->height) : doc->height();
    if (doc_width <= 0.0f || doc_height <= 0.0f)
    {
        return nullptr;
    }

    if (scaling == BitmapScale::Original || max_width > MAX_RENDER_DIMENSION) max_width = MAX_RENDER_DIMENSION;
    if (scaling == BitmapScale::Original || max_height > MAX_RENDER_DIMENSION) max_height = MAX_RENDER_DIMENSION;

    auto scaleX = float(max_width) / doc_width;
    auto scaleY = float(max_height) / doc_height;
    auto scale = (scaleX < scaleY) ? scaleX : scaleY;
    if (scaling != BitmapScale::Fit && scale > 1.0f)
    {
        scale = 1.0f;
    }
    auto w = LONG(doc_width * scale);
    auto h = LONG(doc_height * scale);
    if (w <= 0 || h <= 0)
        return nullptr;
    width = w;
    height = h;

    auto bitmap = webp ? webp->render(w, h) : doc->renderToBitmap(w, h);
    if (bitmap.isNull())
    {
        return nullptr;
    }
    bitmap.convertToRGBA();  // un-premultiply, straight RGBA byte order

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = w;
    bmi.bmiHeader.biHeight      = -h;   // top-down
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    auto hdc = GetDC(nullptr);
    BYTE* bgr = nullptr;
    auto bmp = CreateDIBSection(
        hdc,
        &bmi,
        DIB_RGB_COLORS,
        reinterpret_cast<void**>(&bgr),
        nullptr,
        0);
    ReleaseDC(nullptr, hdc);

    const auto BG_R = GetRValue(back_color);
    const auto BG_G = GetGValue(back_color);
    const auto BG_B = GetBValue(back_color);
    const auto row_bytes = ((w * 3 + 3) & ~3);
    const auto src_stride = bitmap.stride();
    const auto* rgba = bitmap.data();
    if (bmp && bgr)
    {
        for (auto y = 0; y < h; y++)
        {
            auto rss = y * src_stride;
            auto rsd = y * row_bytes;
            for (auto x = 0; x < w; x++)
            {
                auto sidx = rss + x * 4;
                auto sr = rgba[sidx + 0];
                auto sg = rgba[sidx + 1];
                auto sb = rgba[sidx + 2];
                auto sa = rgba[sidx + 3];

                auto bg_r = BG_R;
                auto bg_g = BG_G;
                auto bg_b = BG_B;
                if (checkerboard && sa < 255)
                {
                    auto shade = checker_shade(x, y, dark_checkerboard);
                    bg_r = bg_g = bg_b = shade;
                }

                auto didx = rsd + x * 3;
                bgr[didx + 0] = (sb * sa + bg_b * (255 - sa)) / 255;
                bgr[didx + 1] = (sg * sa + bg_g * (255 - sa)) / 255;
                bgr[didx + 2] = (sr * sa + bg_r * (255 - sa)) / 255;
            }
        }
    }
    return bmp;
}

////////////////////////////////////////////////////////////////////////////////
