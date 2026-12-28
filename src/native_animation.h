#pragma once
#include <memory>

namespace lunasvg { class Document; }

class NativeAnimation
{
public:
    static std::shared_ptr<NativeAnimation> open(PCWSTR path);
    virtual ~NativeAnimation() = default;
    virtual lunasvg::Document* document() const = 0;
    virtual bool paused() const = 0;
    virtual void toggle() = 0;
    virtual void advance(DWORD milliseconds) = 0;
};
