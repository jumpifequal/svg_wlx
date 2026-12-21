"""Run with Python and Pillow matching the plugin architecture on Windows."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import tempfile
from PIL import Image

root = Path(__file__).resolve().parents[1]
dll = "x64/Release/svg_wlx.wlx64" if c.sizeof(c.c_void_p) == 8 else "x32/Release/svg_wlx.wlx"
plugin = c.WinDLL(str(root / dll))
gdi = c.windll.gdi32
preview = plugin.ListGetPreviewBitmapW
preview.restype = w.HBITMAP
gdi.GetObjectW.argtypes = [w.HBITMAP, c.c_int, c.c_void_p]
gdi.DeleteObject.argtypes = [w.HBITMAP]


class Bitmap(c.Structure):
    _fields_ = [("type", w.LONG), ("width", w.LONG), ("height", w.LONG),
                ("stride", w.LONG), ("planes", w.WORD), ("depth", w.WORD),
                ("bits", c.c_void_p)]


def check(path, expected=None, size=32, tolerance=0):
    handle = preview(str(path), size, size, None, 0)
    assert handle, path
    try:
        bm = Bitmap()
        assert gdi.GetObjectW(handle, c.sizeof(bm), c.byref(bm))
        if expected:
            assert (bm.width, bm.height, bm.depth) == (size, size // 2, 24)
            pixel = c.string_at(bm.bits, 3)[::-1]
            assert max(abs(a - b) for a, b in zip(pixel, expected)) <= tolerance, pixel
    finally:
        gdi.DeleteObject(handle)


detect = c.create_string_buffer(256)
plugin.ListGetDetectString(detect, len(detect))
assert b'EXT="WEBP"' in detect.value
with tempfile.TemporaryDirectory(dir=root / "test_host") as folder:
    path = Path(folder) / "prova-è.WeBp"
    red = Image.new("RGB", (16, 8), "red")
    red.save(path, quality=90)
    check(path, (255, 0, 0), 8, 3)
    Image.new("RGBA", red.size, (0, 0, 255, 128)).save(path, lossless=True)
    check(path, (127, 127, 255), tolerance=1)
    red.save(path, save_all=True, append_images=[Image.new("RGB", red.size, "blue")],
             duration=100, loop=0, lossless=True)
    check(path, (255, 0, 0))
    # Exercise Lister playback in a hidden parent, including pause and navigation.
    user = c.windll.user32
    user.CreateWindowExW.restype = w.HWND
    plugin.ListLoadW.restype = w.HWND
    parent = w.HWND(user.CreateWindowExW(0, "STATIC", "", 0, 0, 0, 640, 480,
                                         None, None, None, None))
    assert parent.value
    try:
        viewer = w.HWND(plugin.ListLoadW(parent, str(path), 0))
        assert viewer.value
        user.SendMessageW(viewer, 0x113, 2, 0)  # WM_TIMER, WEBP_TIMER
        user.SendMessageW(viewer, 0x100, 32, 0)  # WM_KEYDOWN, VK_SPACE
        assert not user.KillTimer(viewer, 2)
        user.SendMessageW(viewer, 0x100, 32, 0)
        assert user.KillTimer(viewer, 2)
        assert plugin.ListLoadNextW(parent, viewer, str(path), 0) == 0
        assert plugin.ListLoadNextW(parent, viewer, str(root / "src/svg.svg"), 0) == 0
        assert not user.KillTimer(viewer, 2)
        plugin.ListCloseWindow(viewer)
    finally:
        user.DestroyWindow(parent)
    path.write_bytes(path.read_bytes()[:20])
    assert not preview(str(path), 32, 32, None, 0)
check(root / "src/svg.svg")
check(root / "samples/Koi_carp_2.svg")
check(root / "samples/bouncing-circles.svgz")
print("WebP, SVG and SVGZ previews passed")
