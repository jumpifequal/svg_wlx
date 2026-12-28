// Deterministic frame tests, linked against the same Release objects as the WLX.
#include "../src/pch.h"
#include "../src/native_animation.h"
#include "../src/bmp_from_svg.h"
#include "lunasvg.h"
#include <cassert>
#include <cstdio>
#include <fstream>

int main()
{
    _set_error_mode(_OUT_TO_STDERR);
    for (auto path : {L"samples/Koi_carp_2.svg", L"samples/svgShadow animated.svg",
                      L"samples/bouncing-circles.svgz"})
    {
        auto player = NativeAnimation::open(path);
        assert(player && !player->paused());
        auto doc = player->document();
        auto pixels = [&] {
            auto image = doc->renderToBitmap(400, 300);
            assert(!image.isNull());
            return std::vector<unsigned char>(image.data(), image.data() + image.stride() * image.height());
        };
        auto first = pixels();
        auto koi = wcsstr(path, L"Koi") != nullptr;
        auto shadow = wcsstr(path, L"Shadow") != nullptr;
        auto groups = doc->querySelectorAll("g");
        auto state = [&] {
            std::vector<std::string> attributes;
            for (auto element : doc->querySelectorAll("path"))
            {
                attributes.push_back(element.getAttribute("d"));
                attributes.push_back(element.getAttribute("transform"));
            }
            return attributes;
        };
        auto initial = state();
        if (koi)
        {
            assert(groups.back().getAttribute("display") == "none");
            assert(doc->renderToBitmap(400, 300).writeToPng("build/native-tests/koi.png"));
        }
        player->advance(750);
        auto second = pixels();
        auto current = state();
        size_t shapes = 0, transforms = 0;
        for (size_t i = 0; i < current.size(); i += 2)
        {
            shapes += current[i] != initial[i];
            transforms += current[i + 1] != initial[i + 1];
        }
        if (koi) assert(shapes == 6 && transforms == 2);
        if (shadow) assert(transforms == 18);
        size_t changed = 0;
        for (size_t i = 0; i < first.size(); ++i)
            changed += first[i] != second[i];
        printf("%ls: %zu changed bytes\n", path, changed);
        assert(changed > 1000);
        if (shadow)
            assert(doc->renderToBitmap(400, 300).writeToPng("build/native-tests/shadow.png"));
        player->toggle();
        player->advance(500);
        assert(player->paused() && pixels() == second);
        // A paused export must use the live document, even if the source cannot be reopened.
        assert(save_image_file(L"missing.svg", L"build\\native-tests\\paused.png",
            400, 300, false, nullptr, doc));
        assert(save_image_file(L"missing.svg", L"build\\native-tests\\paused.jpg",
            400, 300, true, nullptr, doc));
        player->toggle();
        player->advance((koi ? 120000 : shadow ? 2250 : 2000) - 750);
        assert(pixels() == first);
    }
    auto example = [](const char* body) {
        std::ofstream file("build/native-tests/timing.svg");
        file << "<svg width='100' height='100'><circle r='5'>" << body << "</circle></svg>";
        file.close();
        return NativeAnimation::open(L"build/native-tests/timing.svg");
    };
    auto p = example("<animate attributeName='cx' begin='100ms' dur='1s' from='10' to='90' repeatCount='indefinite'/>");
    assert(p);
    auto circle = p->document()->querySelectorAll("circle").front();
    assert(circle.getAttribute("cx").empty());
    p->advance(600);
    assert(circle.getAttribute("cx") == "50.0000");
    assert(!example("<animate attributeName='cx' values='1;2' dur='0' repeatCount='indefinite'/>"));
    assert(!example("<animate attributeName='d' values='M0 0;M1 1L2 2' dur='1' repeatCount='indefinite'/>"));
    assert(!example("<animateMotion path='M0 0 L0 0' dur='1s' repeatCount='indefinite'/>"));
    assert(!example("<animateMotion path='M0 0 C0 2000000 1 5 2 0' dur='1s' repeatCount='indefinite'/>"));
    assert(!example("<animate attributeName='cx' values='1;2' dur='1s' repeatCount='indefinite'/>"
                    "<animate attributeName='cx' values='1;2' dur='2s' repeatCount='indefinite'/>"));
    assert(!NativeAnimation::open(L"samples/css-animation.svg")); // alternate direction
}
