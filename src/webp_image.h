#pragma once
#include <memory>
#include <vector>

struct WebPAnimDecoder;
namespace lunasvg { class Bitmap; }

class WebpImage
{
public:
    static bool matches(PCWSTR path);
    static std::shared_ptr<WebpImage> open(PCWSTR path);
    ~WebpImage();
    bool advance();
    lunasvg::Bitmap render(int w, int h, bool white = false) const;

    int width = 0, height = 0;
    bool animated = false, paused = false;
    UINT delay = 0;

private:
    WebpImage() = default;
    std::vector<BYTE> bytes;
    WebPAnimDecoder* decoder = nullptr;
    BYTE* frame = nullptr;
    unsigned loops = 0, completed = 0;
    int timestamp = 0;
};
