![svg_wlx](src/svg.svg "SVG")
# svg_wlx

[![License - MIT](https://img.shields.io/badge/license-MIT-green)](https://spdx.org/licenses/MIT.html)
[![Platform - Windows](https://img.shields.io/badge/platform-Windows-blue)](https://www.ghisler.com/index.htm)

-----

**svg_wlx** is a [Total Commander](https://www.ghisler.com/index.htm) Lister
(WLX) plugin that renders SVG files inline in the Lister/Quick View panel,
and as file-list thumbnail previews.

This is a fork of the original
[svg_wlx by Rocco Matano](https://github.com/RoccoMatano/svg_wlx), with the
rendering backend replaced by [LunaSVG](https://github.com/sammycage/lunasvg)
(and its bundled [PlutoVG](https://github.com/sammycage/plutovg) rasterizer)
for much broader SVG compatibility — see [DIST_README.md](DIST_README.md)
for the full write-up of what changed, and [CHANGELOG.md](CHANGELOG.md) for
the release history.

I wrote it because I wanted something similar to
[svgthumb](https://github.com/FrankEBailey/svgthumb), just a little
different.


Features
--------

- Renders SVGs with support for text, `<use>`/`<symbol>`, `<clipPath>`,
  `<mask>`, `<pattern>`, embedded `<image>`, and CSS/`<style>` styling —
  not just basic shapes.
- Interactive **zoom and pan**: mouse wheel or **+**/**-** to zoom
  (10%-800%, centered on the cursor), click-and-drag to pan, on-screen
  zoom/fit buttons, **F** or double-click to fit the image to the window.
  Use the **1:1** toolbar button or right-click and choose **Original Size**
  to return to the SVG's native pixel size. Drawings open at **90% of
  fit-to-window**, with room around the image.
- Transparent backgrounds render as a light/dark checkerboard (the usual
  image-editor convention), configurable via `svg_wlx.ini`.
- Click the **Settings** gear next to **Save**, or choose **Settings** from
  the right-click menu. The dialog lets you follow Windows (the default),
  follow Total Commander, or always use light or dark colors. You can also
  toggle the checkerboard. **OK** saves both settings to `svg_wlx.ini`.
- Use the **Save** toolbar button or right-click and choose **Save Image As**
  to export the full image at the current zoom. PNG is the default and
  preserves transparency. JPEG uses a white background.
- Use the **Copy** toolbar button, **Ctrl+C**, or **Copy Image** in the
  right-click menu to copy the full image at the current zoom. The clipboard
  bitmap carries transparency for apps that support it.
- Plays SMIL and CSS animations with the optional Microsoft Edge WebView2
  Runtime. Press **Space** with the viewer focused, use the **Pause/Play**
  toolbar button, or open the right-click menu.
  **Copy** and **Save** capture the full current frame while paused.
  The viewer shows a static preview when playback is unavailable.
  Try [SMIL](samples/bouncing-circles.svg), [CSS](samples/css-animation.svg),
  or [svgShadow animated](samples/svgShadow%20animated.svg).
- Stays sharp across window resizes and DPI changes — it re-rasterizes
  the vector source at the new size instead of stretching a fixed bitmap.
- Both binaries are statically linked with no runtime dependencies beyond
  standard Windows DLLs for static viewing. Animation playback uses an
  installed [WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/).

In each screenshot, the top row shows an animation playing and the bottom
row shows it paused, with Copy and Save enabled.

![Light toolbar during playback and pause](samples/screenshot-toolbar-light.png)

![Dark toolbar during playback and pause](samples/screenshot-toolbar-dark.png)

![Transparent SVG over a checkerboard in Total Commander's Lister](samples/screenshot-checkerboard-transparency.png)


Installation
------------

Download the install ZIP from the [latest GitHub release](https://github.com/jumpifequal/svg_wlx/releases/latest)
and drag it onto the Total Commander window. The ZIP includes both the
32-bit and 64-bit plugins. See
[DIST_README.md](DIST_README.md#installation) for details, and
[DIST_README.md](DIST_README.md#configuration) for the optional
`svg_wlx.ini` settings.


Building from source
---------------------

Open `svg_wlx.sln` in Visual Studio and build the `Release` configuration
for `Win32` and/or `x64` — no Python, SCons, or other tooling required
beyond a standard MSVC C++ toolchain for static viewing. LunaSVG and PlutoVG
are vendored under `third_party/` and build as part of the same project.
For animation support, extract the
[Microsoft.Web.WebView2 1.0.3537.50 NuGet package](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.3537.50)
into `build/deps/Microsoft.Web.WebView2.1.0.3537.50`. MSBuild detects the SDK
there. On the command line, `/p:WebView2SdkDir=<path>` points to another
extracted copy, and `/p:EnableWebView2=false` builds the static viewer.
The loader is statically linked into both plugin binaries.


Credits and license
--------------------

svg_wlx is MIT-licensed — see [LICENSE](LICENSE). It renders SVGs using
[LunaSVG](https://github.com/sammycage/lunasvg) (MIT license) and its
bundled [PlutoVG](https://github.com/sammycage/plutovg) rasterizer (MIT
license, includes FreeType-derived rasterizer/stroker code under the
FreeType License and vendored `stb_image`/`stb_truetype`), statically
linked in — see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for full
license texts.
