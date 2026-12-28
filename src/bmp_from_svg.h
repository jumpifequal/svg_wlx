#pragma once

class WebpImage;
namespace lunasvg { class Document; }

////////////////////////////////////////////////////////////////////////////////

enum class BitmapScale { Fit, FitLargerOnly, Original };

HBITMAP bitmap_from_image(
    PCWSTR fname,
    LONG max_width,
    LONG max_height,
    COLORREF back_color,
    LONG& width,
    LONG& height,
    bool checkerboard = false,
    BitmapScale scaling = BitmapScale::Fit,
    bool dark_checkerboard = false,
    const WebpImage* webp = nullptr, lunasvg::Document* frame = nullptr
    );

bool save_image_file(PCWSTR source, PCWSTR destination, LONG width, LONG height, bool jpeg, const WebpImage* webp, lunasvg::Document* frame = nullptr);
bool copy_image_file(HWND owner, PCWSTR source, LONG width, LONG height, const WebpImage* webp, lunasvg::Document* frame = nullptr);
bool copy_animation_frame(HWND owner, const BYTE* png, size_t size);
bool save_animation_frame(PCWSTR destination, const BYTE* png, size_t size, bool jpeg);

// True if SVG or SVGZ markup uses a declarative SMIL or CSS animation construct.
bool svg_file_has_animation(PCWSTR fname);

////////////////////////////////////////////////////////////////////////////////
