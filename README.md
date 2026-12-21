![svg_wlx](src/svg.svg "SVG")
# svg_wlx 2.6

[![License - MIT](https://img.shields.io/badge/license-MIT-green)](https://spdx.org/licenses/MIT.html)
[![Platform - Windows](https://img.shields.io/badge/platform-Windows-blue)](https://www.ghisler.com/index.htm)

-----

**svg_wlx** is a [Total Commander](https://www.ghisler.com/index.htm) Lister
(WLX) plugin that renders SVG, gzip-compressed SVGZ and WebP files in Lister and Quick View,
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


## What's new in 2.6

- SVG, SVGZ and WebP files now follow Lister's image sizing by default.
  **Fit only larger images to window** keeps small images at their original size.
  To keep using your custom zoom, clear **Use Lister image sizing on open** in Settings.
- Hover over a toolbar button to see its action and any keyboard shortcut.
- The pointer stays an arrow over toolbar buttons even when you zoom in far enough to pan.

Features
--------

- Renders SVGs with support for text, `<use>`/`<symbol>`, `<clipPath>`,
  `<mask>`, `<pattern>`, embedded `<image>`, and CSS/`<style>` styling —
  not just basic shapes.
- Interactive **zoom and pan**: mouse wheel or **+**/**-** to zoom
  (10%-800%, centered on the cursor), click-and-drag to pan, on-screen
  zoom/fit buttons, **F** or double-click to fit the image to the window.
  Use the **1:1** toolbar button or right-click and choose **Original Size**
  to return to the image's native pixel size. Hover over a toolbar button
  for its description and keyboard shortcut where available.
- By default SVG, SVGZ and WebP files follow Lister's image sizing.
  **Fit image to window** scales in either direction. **Fit only larger
  images to window** prevents enlargement. With both off, images open
  at their original size.
- Transparent backgrounds render as a light/dark checkerboard (the usual
  image-editor convention), configurable via `svg_wlx.ini`.
- Click the **Settings** gear next to **Save**, or choose **Settings** from
  the right-click menu. The dialog lets you follow Windows (the default),
  follow Total Commander, or always use light or dark colors. You can also
  toggle the checkerboard. Clear **Use Lister image sizing on open** to
  set **Initial zoom** from 10% to 800% of fit-to-window (preset **90%**).
  **OK** saves the settings to
  `svg_wlx.ini`, and the zoom applies to the next drawing you open.
- Use the **Save** toolbar button or right-click and choose **Save Image As**
  to export the full image at the current zoom. PNG is the default and
  preserves transparency. JPEG uses a white background.
- Use the **Copy** toolbar button, **Ctrl+C**, or **Copy Image** in the
  right-click menu to copy the full image at the current zoom. The clipboard
  bitmap carries transparency for apps that support it.
- Plays SMIL and CSS animations with the optional Microsoft Edge WebView2
  Runtime. Press **Space** with the viewer focused, use the **Pause/Play**
  toolbar button, or open the right-click menu.
  Pause playback to enable **Copy** and **Save** for the full current frame.
  The viewer shows a static preview when playback is unavailable.
  Try [SMIL](samples/bouncing-circles.svg), [CSS](samples/css-animation.svg),
  or [svgShadow animated](samples/svgShadow%20animated.svg).
- Stays sharp across window resizes and DPI changes — it re-rasterizes
  the vector source at the new size instead of stretching a fixed bitmap.

In each screenshot, the top row shows an animation playing and the bottom
row shows it paused, with Copy and Save enabled.

![Light toolbar during playback and pause](samples/screenshot-toolbar-light.png)

![Dark toolbar during playback and pause](samples/screenshot-toolbar-dark.png)

![Transparent SVG over a checkerboard in Total Commander's Lister](samples/screenshot-checkerboard-transparency.png)

### Rendering limits

- The bundled static renderer skips SVG filter effects such as Gaussian
  blur and drop shadows. File-list thumbnails use the static renderer and
  flatten transparency onto white.
- Animated SVG previews use the optional
  [WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)
  for declarative animation. Scripts in SVGs and external resources are
  blocked.
- The plugin opens `.svg` and `.svgz` directly. SVGZ markup can expand to
  32 MiB. Try the [compressed SMIL sample](samples/bouncing-circles.svgz).


Installation
------------

Download [svg_wlx-2.6.zip](https://github.com/jumpifequal/svg_wlx/releases/download/svg_wlx_260/svg_wlx-2.6.zip),
open it inside Total Commander and confirm installation. The ZIP includes
both the 32-bit and 64-bit plugins. Upgrades preserve your existing
`svg_wlx.ini` because the installer ships only `svg_wlx_sample.ini`.

Select an SVG, SVGZ or WebP file and press **F3** to open Lister or **Ctrl+Q** for Quick View.
See the [installation guide](DIST_README.md#installation) for manual setup
and [configuration](DIST_README.md#configuration) for the INI keys.


## WebP playback

Open a WebP file with **F3** or **Ctrl+Q**. The bundled libwebp decoder
handles lossy, lossless and transparent images, including animations.
WebP playback works without WebView2 or a separate Windows codec.

Press **Space** to pause or resume playback. Pause before copying a frame
or saving it as PNG or JPEG. PNG preserves transparency. JPEG uses a white
background. File-list thumbnails show the first frame.

WebP files can be up to 128 MiB with up to 67,108,864 pixels per canvas.
The viewer renders up to 8192 pixels per side.

### If Lister shows hexadecimal data after an upgrade

1. In **Configuration > Options > Plugins > Lister (WLX)**, check the
   detection string for `svg_wlx.wlx`. Set it to
   `EXT="SVG" | EXT="SVGZ" | EXT="WEBP"`.
2. Check Lister's view mode for `*.webp`. If it forces Explorer preview
   (mode 8), select `svg_wlx.wlx` for that file type instead.
3. Restart Total Commander and reopen a WebP file with **F3**.

Building from source
---------------------

Open `svg_wlx.sln` in Visual Studio and build the `Release` configuration
for `Win32` and/or `x64` — no Python, SCons, or other tooling required
beyond a standard MSVC C++ toolchain for static viewing. LunaSVG, PlutoVG, libwebp and zlib
are vendored under `third_party/` and build as part of the same project.
For SVG animation support, extract the
[Microsoft.Web.WebView2 1.0.3537.50 NuGet package](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.3537.50)
into `build/deps/Microsoft.Web.WebView2.1.0.3537.50`. MSBuild detects the SDK
there. On the command line, `/p:WebView2SdkDir=<path>` points to another
extracted copy, and `/p:EnableWebView2=false` disables SVG animation playback.
Builds with SVG animation support statically link the WebView2 loader into both
plugin binaries. Static viewing uses standard Windows DLLs.

### Regression tests

After building Release, run `python -B test_host/test_webp.py` from the
repository root with Pillow installed. A 64-bit Python interpreter tests
the x64 plugin and a 32-bit interpreter tests Win32. The test checks WebP
detection, colors, transparency, animation controls and truncated input,
then verifies that SVG and SVGZ previews still render.

Run `python -B test_host/test_lister.py` from the repository root with MSVC,
Pillow and WebView2 installed to test both Release builds with one Python
interpreter. The native hosts check WebP sizing, cursor changes, toolbar
tooltips, SVGZ previews and the preview and playback startup of
`samples/Koi_carp_2.svg`.


Credits and license
--------------------

svg_wlx is MIT-licensed — see [LICENSE](LICENSE). It renders SVGs using
[LunaSVG](https://github.com/sammycage/lunasvg) (MIT license) and its
bundled [PlutoVG](https://github.com/sammycage/plutovg) rasterizer (MIT
license, includes FreeType-derived rasterizer/stroker code under the
FreeType License and vendored `stb_image`/`stb_truetype`), statically
linked in. SVGZ decompression uses statically linked zlib. WebP uses libwebp 1.6.0. See
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the license texts.
