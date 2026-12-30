![svg_wlx](src/svg.svg "SVG")
# svg_wlx 2.8.1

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


## What's new in 2.8.1

- One [universal ZIP](https://github.com/jumpifequal/svg_wlx/releases/download/svg_wlx_281/svg_wlx-2.8.1-universal.zip) includes both 32-bit and 64-bit plugins.
- This build addresses a reported `ListLoadW` crash when opening SVGs on Windows XP. It removes static thread-local storage from both plugins and changes how viewer settings and keyboard shortcuts are initialized. XP support remains experimental.
- Enable [WebView2 startup diagnostics](#diagnosing-webview2-startup) to check which stage failed or confirm that playback started.
- Keep the `x86` and `x64` folders beside the plugin. They contain [Microsoft's WebView2 loaders](#what-does-webview2loaderdll-do). In `auto` mode, the native player takes over when WebView2 is unavailable.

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
- Prefers Microsoft Edge WebView2 for SMIL and CSS animations and tries a
  [native subset](#svg-playback-without-webview2) when unavailable.
  Press **Space** with the viewer focused, use the **Pause/Play**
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
- Animated SVG previews prefer the optional
  [WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)
  for declarative animation. Scripts in SVGs and external resources are
  blocked.
- The plugin opens `.svg` and `.svgz` directly. SVGZ markup can expand to
  32 MiB. Try the [compressed SMIL sample](samples/bouncing-circles.svgz).


### Choosing the SVG animation engine

Open a file in Lister (**F3**) or Quick View (**Ctrl+Q**). If an existing
writable `svg_wlx.ini` lacks the key, the viewer adds `AnimationEngine=auto`
under `[Display]`. Existing values are preserved. A missing INI is left
absent and a read-only INI is left unchanged. Thumbnails never update the INI.

To force native playback, edit `svg_wlx.ini` next to the plugin. If needed,
copy `svg_wlx_sample.ini` to `svg_wlx.ini` first. Change the key in the
existing section instead of adding a second section.

```ini
[Display]
AnimationEngine=native
```

| Value | Playback |
| --- | --- |
| `auto` (default) | Try WebView2 first. If unavailable, try the native player. |
| `native` | Always use the built-in player, even if WebView2 is installed. |
| `webview2` | Use WebView2 only. Show a static preview if it cannot start. |

This INI-only setting is read when you open or switch to an animated SVG or
SVGZ. Reopen the current file to apply a change. Values are case-insensitive.
Missing or invalid values select `auto`. WebP and thumbnails are unaffected.

### What does WebView2Loader.dll do?

**Microsoft supplies the loader and the WebView2 Runtime.** The universal
ZIP includes two unmodified copies of Microsoft's loader from the
[Microsoft.Web.WebView2 1.0.3537.50 SDK](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.3537.50).
The loader locates the runtime and starts a WebView2 environment. The
runtime contains the browser engine that renders animated SVGs. It is
available separately and is optional.

Keep both subfolders beside the plugin. The loader must match the running
copy of Total Commander, even when running 32-bit Total Commander on 64-bit Windows.

| Total Commander | Plugin | Microsoft loader |
| --- | --- | --- |
| 32-bit | `svg_wlx.wlx` | `x86\WebView2Loader.dll` |
| 64-bit | `svg_wlx.wlx64` | `x64\WebView2Loader.dll` |

The universal plugin loads the matching DLL on demand for animated SVGs.
Windows XP skips this step entirely. If a loader is missing, the plugin
can still open files and use native playback in `auto` mode. To restore
WebView2 support, extract both loader folders from the universal ZIP.
Static viewing, thumbnails and WebP playback work without either loader.

### Installed or portable WebView2

**Installed runtime (default).** Leave `WebView2Folder` empty or omit it
to let the Microsoft loader find the installed Evergreen Runtime.

**Portable runtime.** Unpack a trusted Microsoft WebView2 Fixed Version
Runtime. Set `WebView2Folder` in the existing `[Display]` section of
`svg_wlx.ini` to the directory containing `msedgewebview2.exe` and its
supporting files. The `x86` and `x64` loader folders do not contain the
runtime. Use an absolute path or a path relative to the plugin directory.

```ini
[Display]
AnimationEngine=auto
WebView2Folder=.\WebView2
```

This example expects `WebView2\msedgewebview2.exe` under the plugin
directory. Reopen the SVG to apply changes. If the selected runtime cannot start,
`auto` tries native playback and `webview2` shows a static preview.
Set `AnimationEngine=native` to skip WebView2 altogether.
See [Microsoft's WebView2 distribution guide](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution)
for details about Evergreen and Fixed Version runtimes.

### Diagnosing WebView2 startup

On Windows with WebView2 support, add `WebView2Diagnostics=1` under
`[Display]` in `svg_wlx.ini`. Set `AnimationEngine=webview2` and reopen
an animated sample such as `Koi_carp_2.svg`. The plugin folder must be
writable. Read `svg_wlx.webview2.log` beside the plugin. Each architecture
keeps only its latest stage and status code. No SVG contents or filenames
are logged.

- `LoadLibrary WebView2Loader` indicates a problem loading the matching SDK DLL.
- `Runtime discovery` indicates that the loader could not find or use the selected runtime.
- `Create environment` with code zero means the request was accepted. Wait for the callback.
- `Playing` confirms that the viewer initialized playback.

Static images, native mode and XP skip WebView2 and leave any previous entry
unchanged. After testing, restore `AnimationEngine=auto` and remove the
diagnostic key or set it to zero.

### SVG playback without WebView2

In `auto` mode, the viewer tries its built-in LunaSVG/PlutoVG player if
WebView2 is missing, disabled at build time or fails to start. Native playback
requires no separate runtime.

| Supported natively | Limits |
| --- | --- |
| SMIL `animate` | Numeric `values` or `from`/`to` for `x`, `y`, `cx`, `cy`, `r`, `opacity`, `fill-opacity`, and `d` paths with matching normalized segments. Equal time intervals with linear or `keySplines` interpolation. |
| SMIL transforms and motion | `animateTransform` with scale, translate or rotate. Paced `animateMotion` on a single inline path, optionally with `rotate="auto"`. The trajectory is approximated by line segments. |
| SMIL timing | Parent element targets, numeric `begin` offsets, `dur` in seconds or milliseconds and `repeatCount="indefinite"`. A simple `set` can hide a group with `display="none"` alongside these animations. |
| CSS | A single class selector with `animation: name duration [linear] infinite`. Explicit start and end keyframes, `translateX` or `translateY` in pixels, linear or cubic Bézier timing per segment. |

Finite repeats, event timing, color animation, `mpath`, complex CSS selectors,
alternate directions and general animation composition are outside this subset.
Unsupported tracks can leave a static preview with an **Animation unavailable**
notice. Mixed documents may render only partially. LunaSVG skips SVG filters,
so blurred shadows can look different. Native playback targets about 30 fps
and redraws on the CPU. High zoom and complex files can reduce the frame rate.
The player accepts up to 32 MiB of SVG markup and limits track and path complexity.
Thumbnails stay static. Pause playback to copy or save the current frame.

**Windows XP:** Use `svg_wlx-2.8.1-universal.zip` for XP SP3 (32-bit),
XP Professional x64 SP2 and newer Windows versions. On XP the plugin skips
WebView2. Leave `AnimationEngine=auto` for native playback. Please test opening a static SVG first, then an animated SVG in Lister and Quick View. This release has not been tested on XP.

### Checking playback and troubleshooting

With `AnimationEngine=native`, open one of the [sample files](https://github.com/jumpifequal/svg_wlx/tree/svg_wlx_281/samples)
in Lister. Use **Space** to pause and resume. While paused, **Ctrl+C** copies
the full frame and **Save** exports PNG or JPEG.

| Sample | Expected native playback |
| --- | --- |
| `Koi_carp_2.svg` | Two fish swim along curved paths, turn and change shape. The browser compatibility panel disappears. |
| `svgShadow animated.svg` | The colored layers of the letters move vertically with staggered CSS timing. |
| `bouncing-circles.svgz` | Three circles bounce with different start times. |
| `css-animation.svg` | Static preview. The alternating CSS direction requires WebView2. |

**Animation unavailable - showing a static preview** means the selected
engine could not play the file. Check the INI next to the loaded plugin,
switch to `auto` and reopen the file. For unsupported native effects, try
`webview2` with the runtime installed. If the Koi drawing mentions Internet
Explorer, that text belongs to the SVG itself. The plugin does not use
Internet Explorer.

Try [Koi carp](samples/Koi_carp_2.svg) for motion and shape changes,
[svgShadow](samples/svgShadow%20animated.svg) for CSS easing and
[bouncing circles](samples/bouncing-circles.svgz) for compressed SMIL.
[CSS slide](samples/css-animation.svg) requires WebView2 for alternate playback.

Installation
------------

Download the plugin ZIP from [Releases](https://github.com/jumpifequal/svg_wlx/releases),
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
For the optional browser backend, extract the
[Microsoft.Web.WebView2 1.0.3537.50 NuGet package](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.3537.50)
into `build/deps/Microsoft.Web.WebView2.1.0.3537.50`. MSBuild detects the SDK
there. On the command line, `/p:WebView2SdkDir=<path>` points to another
extracted copy, and `/p:EnableWebView2=false` selects native playback only.
Default builds link the SDK loader statically. Universal builds load the
matching SDK DLL on demand so the plugin can start on XP.

The SDK package supplies compiled loaders without their C++ implementation.
The plugin's integration code is in [src/svg_wlx.cpp](src/svg_wlx.cpp)
(INI settings and fallback) and [src/animation_view.cpp](src/animation_view.cpp)
(DLL loading, runtime detection and environment creation). The latter
passes the same folder to `GetAvailableCoreWebView2BrowserVersionString`
and `CreateCoreWebView2EnvironmentWithOptions`. An empty setting passes
`nullptr` to both calls.

[test_host/package_xp.py](test_host/package_xp.py) checks each loader
byte for byte against the corresponding `build/native/<arch>/WebView2Loader.dll`
in the extracted SDK before packaging. The universal ZIP includes Microsoft's
`WebView2-LICENSE.txt` and `WebView2-NOTICE.txt`.

For the universal package, extract the WebView2 SDK as above, install the v141 toolset and use a
Developer PowerShell. Extract `c/ucrt/x86/libucrt.lib` and
`c/ucrt/x64/libucrt.lib` under `build/xp/`, preserving the paths, from
NuGet packages `Microsoft.Windows.SDK.CPP.x86` and `Microsoft.Windows.SDK.CPP.x64`
version `10.0.17763.4`. Newer static CRTs can introduce incompatible imports.
Specify the exact installed SDK version for v141. Tests use Pillow and
the packaging check uses Python's pefile module.

```powershell
msbuild svg_wlx.vcxproj /p:TargetXP=true /p:Configuration=Release /p:Platform=Win32 /p:WindowsTargetPlatformVersion=10.0.26100.0
msbuild svg_wlx.vcxproj /p:TargetXP=true /p:Configuration=Release /p:Platform=x64 /p:WindowsTargetPlatformVersion=10.0.26100.0
python -B test_host/test_lister.py --xp
python -B test_host/package_xp.py
```

Add `--webview2` to the Lister test to require the installed runtime,
or `--webview2 "C:\WebView2"` to test an explicit runtime directory.
Use `--xp --without-loader` to exercise native playback without either loader.
The package check rejects static TLS in either plugin, including compiler-generated
local static guards. Use `package_xp.py --test-build` for a separate test ZIP.
The XP build flag selects the target binaries. It does not emulate XP.

### Regression tests

After building Release, run `python -B test_host/test_webp.py` from the
repository root with Pillow installed. A 64-bit Python interpreter tests
the x64 plugin and a 32-bit interpreter tests Win32. The test checks WebP
detection, colors, transparency, animation controls and truncated input,
then verifies that SVG and SVGZ previews still render.

Run `python -B test_host/test_lister.py` from the repository root with MSVC
and Pillow installed to test both Release builds with one Python
interpreter. The native hosts check WebP sizing, cursor changes, toolbar
tooltips, SVGZ previews and the preview and playback startup of
`samples/Koi_carp_2.svg`. They also force WebView2 startup to fail and check
native controls, navigation and fallback to a static preview. Isolated plugin
copies exercise the three engine modes, invalid values and INI upgrades
without changing the installed settings.

Run `python -B test_host/test_native.py` after both Release builds. It links
against the Release objects, compares pixels at fixed times, verifies pause and
loop boundaries, and writes preview frames under `build/native-tests/`.
The vendored LunaSVG parser has a small optional `AnimationSource` hook that
collects SMIL tags with their parent elements and the embedded stylesheet.
Preserve this hook when updating LunaSVG.


Credits and license
--------------------

svg_wlx is MIT-licensed — see [LICENSE](LICENSE). It renders SVGs using
[LunaSVG](https://github.com/sammycage/lunasvg) (MIT license) and its
bundled [PlutoVG](https://github.com/sammycage/plutovg) rasterizer (MIT
license, includes FreeType-derived rasterizer/stroker code under the
FreeType License and vendored `stb_image`/`stb_truetype`), statically
linked in. SVGZ decompression uses statically linked zlib. WebP uses libwebp 1.6.0. See
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the license texts.
