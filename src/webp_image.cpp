#include "pch.h"
#include <algorithm>
#include "webp_image.h"
#include "svg_source.h"
#include "lunasvg.h"
#include "src/webp/demux.h"
#include "src/utils/rescaler_utils.h"

bool WebpImage::matches(PCWSTR path)
{
    auto ext = path ? wcsrchr(path, L'.') : nullptr;
    return ext && !_wcsicmp(ext, L".webp");
}

WebpImage::~WebpImage()
{
    WebPAnimDecoderDelete(decoder);
}

std::shared_ptr<WebpImage> WebpImage::open(PCWSTR path)
{
    auto image = std::shared_ptr<WebpImage>(new WebpImage);
    image->bytes = read_svg_source(path, 128 * 1024 * 1024);
    WebPData data{ image->bytes.data(), image->bytes.size() };
    WebPBitstreamFeatures features{};
    if (WebPGetFeatures(data.bytes, data.size, &features) != VP8_STATUS_OK
        || features.width <= 0 || features.height <= 0
        || uint64_t(features.width) * features.height > 64ull * 1024 * 1024)
        return {};

    WebPAnimDecoderOptions options;
    if (!WebPAnimDecoderOptionsInit(&options))
        return {};
    options.color_mode = MODE_bgrA; // Premultiplied BGRA, as used by LunaSVG.
    image->decoder = WebPAnimDecoderNew(&data, &options);
    WebPAnimInfo info{};
    if (!image->decoder || !WebPAnimDecoderGetInfo(image->decoder, &info))
        return {};
    image->width = info.canvas_width;
    image->height = info.canvas_height;
    image->animated = info.frame_count > 1;
    image->loops = info.loop_count;
    return image->advance() ? image : nullptr;
}

bool WebpImage::advance()
{
    if (!WebPAnimDecoderHasMoreFrames(decoder))
    {
        if (loops && ++completed >= loops)
        {
            completed = 0;
            return false;
        }
        WebPAnimDecoderReset(decoder);
        timestamp = 0;
    }
    int next;
    if (!WebPAnimDecoderGetNext(decoder, &frame, &next))
        return false;
    delay = (std::max)(10u, UINT(next) - UINT(timestamp));
    timestamp = next;
    return true;
}

lunasvg::Bitmap WebpImage::render(int w, int h, bool white) const
{
    if (!frame || w <= 0 || h <= 0 || w > 8192 || h > 8192)
        return {};
    lunasvg::Bitmap bitmap(w, h);
    if (bitmap.isNull())
        return {};
    // Scale all four premultiplied channels before compositing transparency.
    WebPRescaler scaler{};
    std::unique_ptr<rescaler_t[]> work(new (std::nothrow) rescaler_t[2 * 4 * w]);
    if (!work || !WebPRescalerInit(&scaler, width, height, bitmap.data(),
        w, h, bitmap.stride(), 4, work.get()))
        return {};
    while (!WebPRescalerInputDone(&scaler))
    {
        WebPRescalerImport(&scaler, height - scaler.src_y,
            frame + scaler.src_y * width * 4, width * 4);
        WebPRescalerExport(&scaler);
    }
    if (white)
    {
        for (int y = 0; y < h; ++y)
        {
            auto pixel = bitmap.data() + y * bitmap.stride();
            for (int x = 0; x < w; ++x, pixel += 4)
            {
                for (int c = 0; c < 3; ++c)
                    pixel[c] += 255 - pixel[3];
                pixel[3] = 255;
            }
        }
    }
    return bitmap;
}
