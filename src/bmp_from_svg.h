#pragma once

////////////////////////////////////////////////////////////////////////////////

enum class BitmapScale { Fit, ShrinkOnly, Original };

HBITMAP bitmap_from_svg(
    PCWSTR fname,
    LONG max_width,
    LONG max_height,
    COLORREF back_color,
    LONG& width,
    LONG& height,
    bool checkerboard = false,
    BitmapScale scaling = BitmapScale::Fit,
    bool dark_checkerboard = false
    );

bool save_svg_image(PCWSTR source, PCWSTR destination, LONG width, LONG height, bool jpeg);
bool copy_svg_image(HWND owner, PCWSTR source, LONG width, LONG height);
bool copy_animation_frame(HWND owner, const BYTE* png, size_t size);
bool save_animation_frame(PCWSTR destination, const BYTE* png, size_t size, bool jpeg);

// True if the file's raw markup uses any SMIL or CSS animation construct
// (LunaSVG has no animation support and silently renders a static first
// frame regardless - this is only for deciding whether to say so).
bool svg_file_has_animation(PCWSTR fname);

////////////////////////////////////////////////////////////////////////////////
