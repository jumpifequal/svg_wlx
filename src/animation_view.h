#pragma once

#include <functional>
#include <memory>
#include <vector>

enum class AnimationStatus { Starting, Playing, Pausing, Paused, Resuming, Unavailable };
inline constexpr UINT WM_SVG_ANIMATION_CHANGED = WM_APP + 31;

class AnimationView
{
public:
    using CaptureCallback = std::function<void(const std::vector<BYTE>&)>;

    virtual ~AnimationView() = default;
    static std::shared_ptr<AnimationView> open(HWND parent, HINSTANCE module, PCWSTR path,
        PCWSTR folder = nullptr);

    virtual AnimationStatus status() const = 0;
    virtual bool can_capture() const = 0;
    virtual void layout(RECT area, LONG width, LONG height, LONG pan_x, LONG pan_y,
        COLORREF background, bool checkerboard, bool dark) = 0;
    virtual void toggle() = 0;
    virtual void capture(CaptureCallback callback) = 0;
};
