# Changelog

New entries follow [Keep a Changelog 1.1.0](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html). Earlier entries retain their original format.

## [Unreleased]

## [2.8.1] - 2026-12-30

### Fixed

* Address a reported access violation in `ListLoadW` on Windows XP SP3. Both builds now avoid static thread-local storage, use a Windows critical section for viewer settings and manage keyboard hooks per viewer. Verification on XP is still pending.
* Retry loading the WebView2 loader on the next animated SVG if the first attempt failed.

### Added

* Set [`WebView2Diagnostics=1`](README.md#diagnosing-webview2-startup) under `[Display]` to record the latest WebView2 startup stage and result per architecture in `svg_wlx.webview2.log`. Diagnostics are off by default.
* Check both packaged binaries for static TLS and test opening SVGs before thumbnails, overlapping viewers and playback without the loader.

## [2.8.0] - 2026-12-29

### Added

* Set [`WebView2Folder`](README.md#installed-or-portable-webview2) under `[Display]` in `svg_wlx.ini` to use an unpacked WebView2 Fixed Version Runtime. Use an absolute path or a path relative to the plugin. Leave it empty to detect the installed runtime.

### Changed

* One universal ZIP contains both Total Commander architectures. Keep the `x86` and `x64` folders beside the plugin. They contain Microsoft's original WebView2 loaders. The browser runtime remains optional and is distributed separately.

### Fixed

* Removed startup dependencies on Windows functions missing from XP that prevented both 2.7 binaries from loading. The plugin skips WebView2 on XP and uses native playback in `auto` mode. XP SP3 (32-bit) and XP Professional x64 SP2 are experimental targets pending testing on XP.

## [2.7.0] - 2026-12-28

### Added

* Play a [subset of SMIL and CSS animations](README.md#svg-playback-without-webview2) in SVG and SVGZ files when WebView2 is unavailable. Pause playback to copy or save the current frame.
* Set `AnimationEngine` under `[Display]` in `svg_wlx.ini` to `auto` (default), `native` or `webview2`. Lister adds the missing key to existing writable INI files. Reopen the image to apply edits.

## v2.6 - Lister image sizing and toolbar improvements

* SVG, SVGZ and WebP files now follow Lister's **Fit image to window** and **Fit only larger images to window** settings by default. With both options off, images open at their original size.
* To use your saved **Initial zoom** percentage, clear **Use Lister image sizing on open** in Settings.
* Hover over a toolbar button to see its action and keyboard shortcut, where available.
* The pointer stays an arrow over toolbar buttons even when the image is large enough to pan.

## v2.5 - WebP support and SVGZ improvements

* Open static and animated WebP images in Lister and Quick View. The bundled libwebp 1.6.0 decoder supports lossy, lossless and transparent images without extra codecs.
* Press **Space** to pause or resume WebP playback. Copy a paused frame or save it as PNG or JPEG. Thumbnails show the first frame.
* Added `.webp` to the installer and Lister detection filter. If an upgrade still shows hexadecimal data, check the plugin filter and the `*.webp` view mode as described in the README.
* Reduced the SVGZ decompression buffer from 32 KiB to 8 KiB, saving 24 KiB of stack space on the viewer thread. The 32 MiB limit on decompressed SVG data is unchanged.
* Initialized the path buffers used for settings and image export. **Save Image As** now stops if it cannot copy a file or folder name.

## v2.4.1.1 - Preserve custom settings during upgrades

* The installer ZIP ships `svg_wlx_sample.ini` so upgrades preserve an existing `svg_wlx.ini`.
* The installer and both plugin binaries report `2.4.1.1`, the numeric Windows file version of the superseded 2.4.1a package.

## v2.4.1 - Preserve Lister's image-fit preference

* Opening an SVG or using the plugin's zoom controls preserves Lister's **Fit image to window** and **Fit only larger images to window** settings for other viewers.
* Press **F** while viewing an SVG to fit the drawing without changing Lister's preference.

## v2.4.0 - Clipboard, original size, and animated SVG playback

### Viewer controls

* Drawings open at **90% of fit-to-window** by default, including small SVGs. **Initial zoom** in Settings accepts 10% to 800% and applies to newly opened drawings.
* Reduced flicker during panning and resizing by drawing the image and toolbar together. Animated previews skip redundant updates during dragging.
* **Copy Image** copies the full rendered SVG at the current zoom, including areas outside the viewport. Use **Ctrl+C**, the toolbar button, or the right-click menu. The clipboard bitmap preserves transparency in compatible apps.
* **Original Size (1:1)** resets zoom and pan to the SVG's native pixel size. Use the toolbar or the right-click menu. **F** and double-click fit the image to the window.
* Toolbar icons have clearer outlines and more detail in both light and dark themes.
* Open `.svgz` files directly for static viewing, thumbnails, copying, and saving. The installer and plugin detector register both `.svg` and `.svgz`.

### Animated SVGs

* Play declarative **SMIL and CSS animations** in Lister and Quick View with the optional Microsoft Edge WebView2 Runtime. The viewer shows a static preview if playback is unavailable.
* **Pause and resume** with **Space** while the viewer has focus, the toolbar button, or the right-click menu.
* **Copy and Save** are available while the animation is paused. They capture the full current frame, including areas outside the viewport. Clipboard and PNG output retain transparency.
* Added [CSS animation](https://github.com/jumpifequal/svg_wlx/blob/svg_wlx_240/samples/css-animation.svg) and [svgShadow animated](https://github.com/jumpifequal/svg_wlx/blob/svg_wlx_240/samples/svgShadow%20animated.svg) samples.
* Animated SVGZ files use the same SMIL and CSS playback controls as SVG files. Try [bouncing-circles.svgz](https://github.com/jumpifequal/svg_wlx/blob/svg_wlx_240/samples/bouncing-circles.svgz).

## v2.3.0 - Copy images and reset zoom to original size

* Copy the full rendered SVG at its current zoom with **Ctrl+C**, **Copy Image** in the right-click menu, or the toolbar button. The bitmap includes areas outside the viewport and preserves transparency in apps that support it.
* Use **1:1** in the toolbar or **Original Size** in the right-click menu to reset zoom and pan to the SVG's native pixel size. **F** and double-click still fit the image to the window.
* Redesigned the toolbar icons with clearer outlines and more detail in light and dark themes.

## v2.2.0 - Save images and choose a viewer theme

* Added a **Save** toolbar button and a **Save Image As** right-click action. Both export the full SVG at the current zoom. PNG is the default and preserves transparency. JPEG uses a white background.
* Added a **Settings** gear beside **Save** and a **Settings** item in the right-click menu. The dialog saves the theme and checkerboard preference to `svg_wlx.ini`. The viewer can follow Windows or Total Commander, or always use light or dark colors.
* The active theme now supplies the checkerboard and solid transparency backgrounds. This replaces `TransparentBackgroundColor`.

## v2.1.3 - Don't stretch small images on open

* Changed: an SVG smaller than the Lister window now opens at its native pixel size (centered), instead of being stretched to fill the window. Press **F** (or double-click) to fit it to the window as before; resizing the window keeps native size until you do.

## v2.1.2 - Transparency, animated-SVG handling, and a build-tooling fix

* Added: transparent SVG backgrounds now render as a light/dark checkerboard in the interactive Lister view, the usual image-editor convention for showing transparency (matches other viewers instead of always flattening to solid white).
* Added: `svg_wlx.ini` (optional, same folder/base name as the plugin binary) with `Checkerboard=1|0` and `TransparentBackgroundColor=RRGGBB` (used only when `Checkerboard=0`) - see `DIST_README.md` for details. Total Commander's file-list thumbnail preview is unaffected either way; it always flattens to solid white.
* Added: SVGs using SMIL (`<animate>`, `<set>`, etc.) or CSS (`@keyframes`, `animation:`) animation now show a small "Animated SVG - showing first frame only" notice in a strip reserved at the bottom of the Lister view, so it's clear the static image isn't the whole story. The notice never overlaps the picture - the image itself renders, zooms, and pans inside a correspondingly shorter area rather than being overlaid.
* Fixed: an SVG file starting with a UTF-8 BOM failed to render at all ("SVG unavailable") - the BOM made the underlying LunaSVG parser reject the entire document, not just the offending bytes, even though the rest of the file was well-formed.
* Fixed: `svg_wlx.sln`/`svg_wlx.vcxproj` hardcoded a `v145` platform toolset that doesn't exist on newer Visual Studio installs (only `v150`/`v160`/`v170`/`v180` do), which could hang Visual Studio 2026 preview while it tried to resolve/retarget the project on open. Now uses `$(DefaultPlatformToolset)`, which resolves to whatever toolset the running VS install actually has.

## v2.1.1 - Lister integration fixes

* Fixed: pressing **F** to fit the image to the window sometimes required two presses. Total Commander's own "Fit image to window" Lister menu checkbox is now kept in sync with the plugin's actual zoom state, so a single press always works.
* Fixed: rapidly clicking the on-screen zoom in/out buttons could snap thezoom back to 100% instead of continuing to zoom in the same direction.
* Changed: the pan cursor (shown while dragging a zoomed-in image) now uses real open-hand/closed-fist cursor artwork bundled with the plugin.

## v2.1.0 - Zoom, pan, and hardening

* Added: interactive zoom via mouse wheel or **+**/**-** (10%-800% of fit-to-window), centered on the mouse cursor.
* Added: click-and-drag panning once the image is zoomed in beyond the window size.
* Added: on-screen zoom in / zoom out / fit toolbar buttons.
* Added: **F** key or double-click resets zoom/pan to fit-to-window.
* Changed: replaced NanoSVG with LunaSVG as the rendering backend, adding support for text, `<use>`/`<symbol>`, `<clipPath>`, `<mask>`, `<pattern>`, and CSS styling (see `DIST_README.md` for details).
* Fixed: the rendered image blurring on Lister pane resize or DPI change; it now re-rasterizes at the new size instead of stretching the old bitmap.
* Fixed: several issues found in an internal security review (a buffer bound in `ListGetDetectString`, a file-read size mismatch, unbounded render dimensions on extreme zoom, and a leak on two rare window-creation failure paths).

[Unreleased]: https://github.com/jumpifequal/svg_wlx/compare/svg_wlx_281...HEAD
[2.8.1]: https://github.com/jumpifequal/svg_wlx/compare/svg_wlx_280...svg_wlx_281
[2.8.0]: https://github.com/jumpifequal/svg_wlx/compare/svg_wlx_270...svg_wlx_280
[2.7.0]: https://github.com/jumpifequal/svg_wlx/compare/svg_wlx_260...svg_wlx_270
