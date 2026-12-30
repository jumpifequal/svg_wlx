svg_wlx 2.8.1 - SVG and WebP Viewer for Total Commander
================================================

svg_wlx is a lister (WLX) plugin for [Total Commander](https://www.ghisler.com/index.htm)
that renders SVG, SVGZ and WebP files in Lister and Quick View and as thumbnail
previews.

This build is a **fork of the original svg_wlx plugin by Rocco Matano**
(https://github.com/RoccoMatano/svg_wlx), with the rendering backend
replaced to add much broader SVG compatibility. See "What's changed in
this fork" below for details.

What's new in 2.8.1
-----------------

- One [universal ZIP](https://github.com/jumpifequal/svg_wlx/releases/download/svg_wlx_281/svg_wlx-2.8.1-universal.zip) includes both 32-bit and 64-bit plugins.
- This build addresses a reported `ListLoadW` crash when opening SVGs on Windows XP. It removes static thread-local storage from both plugins and changes how viewer settings and keyboard shortcuts are initialized. XP support remains experimental.
- Enable [WebView2 startup diagnostics](#diagnosing-webview2-startup) to check which stage failed or confirm that playback started.
- Keep the `x86` and `x64` folders beside the plugin. They contain [Microsoft's WebView2 loaders](#what-does-webview2loaderdll-do). In `auto` mode, the native player takes over when WebView2 is unavailable.

Contents of this package
-------------------------

| File                          | Purpose                                          |
|--------------------------------|---------------------------------------------------|
| `svg_wlx.wlx`                     | 32-bit plugin binary (for 32-bit Total Commander) |
| `svg_wlx.wlx64`                   | 64-bit plugin binary (for 64-bit Total Commander) |
| `svg_wlx_sample.ini`           | Sample settings file for manual configuration     |
| `pluginst.inf`                | Install descriptor (enables drag-and-drop install)|
| `README.md`                   | Installation and usage guide                     |
| `CHANGELOG.md`                | Release history                                  |
| `LICENSE`                     | svg_wlx license (MIT)                             |
| `THIRD_PARTY_NOTICES.md`      | Third-party licenses and component origins |
| `x86/`, `x64/` | Microsoft WebView2 SDK loaders |
| `WebView2-LICENSE.txt`, `WebView2-NOTICE.txt` | Microsoft SDK license and notices |

If a diagram's text is too small to read at the current window size, use
the built-in zoom (mouse wheel or +/-, drag to pan) instead; see "Zoom and
pan" below.


Configuration
-------------

`svg_wlx.ini` is optional - if it's missing, or a setting in it is missing,
the plugin uses the defaults below. It must sit next to `svg_wlx.wlx` /
`svg_wlx.wlx64` and share their base name. Only the interactive Lister
preview is affected; Total Commander's file-list thumbnail preview always
flattens transparent images onto solid white.

For manual configuration, copy `svg_wlx_sample.ini` to `svg_wlx.ini` if
you do not already have a settings file. The installer ZIP ships only the
sample, so upgrades preserve your existing `svg_wlx.ini`.

| Key                          | Default   | Meaning                                                              |
|-------------------------------|-----------|------------------------------------------------------------------------|
| `AnimationEngine` | `auto` | [Select the SVG animation engine](#choosing-the-svg-animation-engine) in the INI file. |
| `colorTheme` | `0` | `0` follows the Windows app theme, `1` always uses light, `2` always uses dark, and `3` follows Total Commander. |
| `Checkerboard` | `1` | `1` shows a checkerboard behind transparent pixels. `0` uses the selected theme's solid background. |
| `FollowLister` | `1` | Use Lister image sizing on open. Set to 0 to use StartupZoom instead. |
| `StartupZoom` | `90` | Initial zoom for newly opened images, as a whole percentage of fit-to-window from 10 to 800. |

Click the **Settings** gear beside **Save**, or right-click the preview
and choose **Settings**. You can set the theme, initial zoom, and
checkerboard. **OK** saves the settings to `svg_wlx.ini`. Theme and
checkerboard changes apply immediately. **Initial zoom** applies when
you open or switch to another drawing. **Cancel** discards your changes.
Older configurations may still contain `TransparentBackgroundColor`.
The selected theme now provides the transparency background.


Installation
------------

**Automatic installation:** open `svg_wlx-2.8.1-universal.zip` inside Total Commander and
confirm the plugin install prompt. Total Commander will pick
`svg_wlx.wlx` or `svg_wlx.wlx64` automatically based on whether you're running the
32-bit or 64-bit build of Total Commander.

Select an SVG, SVGZ or WebP file and use **F3** for Lister or **Ctrl+Q** for Quick View.

**Manual:** extract the ZIP with its `x86` and `x64` subdirectories into a folder (e.g.
`%COMMANDER_PATH%\Plugins\wlx\svg_wlx\`), then in Total Commander go to
*Configuration -> Options -> Plugins -> Lister (WLX)* and add the plugin,
pointing at the appropriate binary for your Total Commander bitness.

Static viewing uses standard Windows DLLs. For the widest SVG animation support,
install the optional [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/).
The built-in player handles a subset automatically when WebView2 is unavailable.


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

Zoom and pan
------------

- **Mouse wheel** or **+ / -** zooms in/out, centered on the mouse
  cursor (or, for the keyboard shortcut, on the last known cursor
  position). Range is 10%-800% of fit-to-window.
- **Left-click and drag** pans around the image once it's zoomed in
  beyond the window size.
- **On-screen buttons** (top-right corner: zoom in, zoom out, fit) give
  the same controls without a keyboard or wheel.
- **F key** or **double-click** resets zoom/pan to fit-to-window.
- **1:1** in the toolbar or **Original Size** in the right-click menu resets
  zoom and pan to the image's native pixel size.
- The mouse cursor becomes an **open hand** while hovering over a
  zoomed-in image (signaling it can be dragged) and a **closed hand**
  while actively dragging it — the typical pan-cursor convention.
- By default, images follow Lister. **Fit image to window** scales up or
  down. **Fit only larger images to window** prevents enlargement. With
  both off, images open at their original size. To use **Initial zoom**
  instead, clear **Use Lister image sizing on open** in Settings.
- Hover over a toolbar button for its description and available shortcut.

Copy an image
-------------

Use **Ctrl+C**, the **Copy** toolbar button, or **Copy Image** in the
right-click menu. The clipboard receives the full rendered image at the
current zoom, including areas outside the viewport. Apps that support
transparent clipboard images can preserve its alpha channel.

Animated SVGs
-------------

The viewer prefers WebView2 for SMIL and CSS animations. Use
the **Pause/Play** toolbar button, the right-click menu, or **Space** with
the viewer focused. While paused, **Copy** and **Save** capture the full
current frame. File-list thumbnails remain static. The animation player
allows declarative animation and embedded assets, with scripts and external
resources blocked.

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

**Source and verification.** The Microsoft SDK supplies the compiled DLLs
without their C++ implementation. The plugin's own integration code is in
`src/animation_view.cpp` and `src/svg_wlx.cpp` in the source repository.
The packaging script compares each DLL byte for byte with the SDK copy.
See `WebView2-LICENSE.txt` and `WebView2-NOTICE.txt` in the ZIP.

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

Save an image
-------------

Click the **Save** button beside the **Settings** gear or right-click the preview and
choose **Save Image As**. Export uses the full image at the current zoom,
including any parts outside the visible area. PNG is the default and
preserves transparency. JPEG (`.jpg` or `.jpeg`) fills transparent areas
with white.

What's changed in this fork
----------------------------

The original plugin rendered SVGs using [NanoSVG](https://github.com/memononen/nanosvg),
a minimal single-header parser that only supports basic shapes, gradients,
strokes/dashes, and opacity. It had no support for text, clipping, masking,
patterns, `<use>`/`<symbol>` reuse, or CSS styling — meaning a large share
of real-world SVGs (icon sets with text labels, diagrams, illustrations
using clip/mask/pattern) rendered incorrectly or with content silently
missing.

This fork uses [LunaSVG](https://github.com/sammycage/lunasvg) and the bundled
[PlutoVG](https://github.com/sammycage/plutovg) rasterizer for static rendering.
Both are linked into the plugin. The static renderer supports:

- **Text** (`<text>`, `<tspan>`) — rendered with real system fonts
- **`<use>` / `<symbol>`** — element reuse/instancing
- **`<clipPath>`** — vector clipping regions
- **`<mask>`** — alpha/luminance masking
- **`<pattern>`** — tiled pattern fills
- **`<style>` / CSS classes** — stylesheet-driven presentation, not just
  inline `style=` attributes
- **Embedded `<image>`** — raster images referenced from SVG

The bundled LunaSVG version skips `<filter>` effects such as
`feGaussianBlur` and `feDropShadow`. The base shapes and colors still
render in the static viewer.

The installer and Lister detection register `.svg`, `.svgz` and `.webp` files.
The plugin expands gzip-compressed SVGZ markup in memory using statically linked
zlib. It accepts up to 64 MiB of compressed data and 32 MiB after decompression.
Static viewing, thumbnail rendering, copying, saving, and animation detection
use the decoded SVG markup.

**Animation playback** tries WebView2 first, then the native player described
above. File-list thumbnails always use LunaSVG.

**Fixed: a UTF-8 BOM at the start of an SVG file broke rendering
entirely.** Some SVG exporters emit one; LunaSVG's parser expects the
first byte to be `<`, so a leading BOM made it reject the whole document
("SVG unavailable") even though the rest of the file was perfectly valid
markup. The plugin now strips a leading BOM before handing the file to
the parser.

Two more fixes worth calling out from this fork's rewrite:

- **Fixed a "This is not a valid plugin!" install error.** Two related
  export-table issues:
  - The 32-bit build was exporting decorated stdcall names (e.g.
    `_ListLoadW@12`) instead of the plain `ListLoadW` Total Commander
    looks up, because MSVC's `__declspec(dllexport)` does not strip
    stdcall decoration on x86 by default. Fixed with a module-definition
    file (`src/svg_wlx.def`) that forces undecorated export names. (The
    64-bit build was unaffected by this specific issue - x64 has no name
    decoration.)
  - The plugin was only exporting the Unicode entry points (`ListLoadW`,
    `ListLoadNextW`), missing the ANSI `ListLoad`/`ListLoadNext` and the
    optional `ListSendCommand`/`ListSetDefaultParams` exports that Total
    Commander's plugin installer also expects to find - confirmed by
    diffing this plugin's export table against the known-working
    GPXLister plugin's. Added all four, delegating the ANSI entry points
    to their Unicode counterparts (same pattern GPXLister uses).
- **The rendered image now stays sharp when the Lister pane is resized**
  (including resizes triggered by moving the window to a differently
  DPI-scaled monitor). Previously the SVG was only rasterized once, on
  load, and any later resize just stretched that fixed bitmap with GDI's
  `StretchBlt`, blurring it. Since SVGs are vector data, the fix is to
  re-rasterize at the new size instead of stretching the old raster - the
  plugin now re-renders on `WM_SIZE`, so it is effectively resolution-
  independent at any DPI scale factor.

**New: interactive zoom and pan** (mouse wheel/+-/drag) — see "Zoom and
pan" above. Not present in the original upstream project. Renders always
stay crisp at any zoom level, since zooming re-rasterizes the vector SVG
at the new size rather than stretching a fixed bitmap.

**New: transparency rendered as a checkerboard, not flattened to white.**
Previously any transparent pixel in an SVG was always composited onto
solid white before display, so a logo meant for a transparent background
would just show white behind it. The interactive Lister view now shows
the usual image-editor checkerboard there instead (configurable via
`svg_wlx.ini` — see "Configuration" above); Total Commander's file-list
thumbnail preview is unchanged and still flattens to white.

**Hardening from an internal security review of the plugin's own code**
(the vendored LunaSVG/PlutoVG rendering library itself was explicitly out
of scope — its handling of malformed SVG content is its own responsibility):
a possible out-of-bounds write on a degenerate host-supplied buffer length
in `ListGetDetectString`; a file-size/actual-bytes-read mismatch in the
file-loading path that could let a file truncated mid-read be parsed with
uninitialized trailing bytes; a missing upper bound on rendered bitmap
dimensions that could let an extreme zoom level on a large SVG drive
memory allocation into the multi-gigabyte range; and a memory leak on two
rare window-creation failure paths. None of these had a demonstrated
real-world trigger during normal use — they were found and fixed
proactively.

Build-wise, the plugin also moved from a Python/SCons build script
(`bld.py`, which depended on a private build-helper module not published
alongside the project) to a plain MSVC solution/project
(`svg_wlx.sln`/`svg_wlx.vcxproj`), so it can be built with just Visual
Studio/MSBuild — no Python, no SCons, no Rust, nothing beyond a standard
C++ toolchain. The project file no longer pins a specific
`PlatformToolset` version (it previously hardcoded one, `v145`, that
doesn't exist on some Visual Studio installs and could hang the IDE on
project load); it now uses `$(DefaultPlatformToolset)`, which resolves to
whatever toolset the running Visual Studio install actually has.
