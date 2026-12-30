"""Build matching native Lister hosts and exercise both Release plugins."""
import argparse
import os
from pathlib import Path
import subprocess
import shutil
import tempfile

from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xp", action="store_true", help="exercise the TargetXP binaries")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--webview2", nargs="?", const="", help="require WebView2, optionally from a runtime folder")
    modes.add_argument("--without-loader", action="store_true", help="omit the universal build's loader DLL")
    args = parser.parse_args()
    if args.without_loader and not args.xp:
        parser.error("--without-loader requires --xp")
    root = Path(__file__).resolve().parents[1]
    work = root / "build/lister-tests"
    work.mkdir(parents=True, exist_ok=True)
    fixture = work / "small.webp"
    animated = work / "animated.webp"
    red = Image.new("RGB", (160, 80), "red")
    red.save(fixture, lossless=True)
    red.save(animated, save_all=True, append_images=[Image.new("RGB", red.size, "blue")],
             duration=100, loop=0, lossless=True)
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vcvars = subprocess.check_output(
        [vswhere, "-latest", "-find", r"VC\Auxiliary\Build\vcvarsall.bat"], text=True
    ).strip()
    for arch, dll in (("x86", "x32/Release/svg_wlx.wlx"), ("x64", "x64/Release/svg_wlx.wlx64")):
        if args.xp:
            platform = "Win32" if arch == "x86" else "x64"
            dll = f"build/xp/{platform}/Release/{Path(dll).name}"
        print(f"Testing {dll}", flush=True)
        profile = work / arch
        profile.mkdir(exist_ok=True)
        env = dict(os.environ, TEMP=str(work), TMP=str(work), LOCALAPPDATA=str(profile),
                   WEBVIEW2_USER_DATA_FOLDER=str(profile / "WebView2"), VSCMD_SKIP_SENDTELEMETRY="1")
        exe = f"test{arch}.exe"
        subprocess.run(
            f'call "{vcvars}" {arch} >nul && cl /nologo /EHsc /std:c++17 /DUNICODE /D_UNICODE '
            f'../../test_host/test_lister.cpp user32.lib gdi32.lib /Fo:test{arch}.obj /Fe:{exe}',
            cwd=work, env=env, shell=True, check=True)
        # Test INI overrides beside an isolated plugin copy, never the user's settings.
        with tempfile.TemporaryDirectory(dir=profile) as folder:
            plugin = Path(folder) / Path(dll).name
            shutil.copyfile(root / dll, plugin)
            loader = (root / dll).parent / arch / "WebView2Loader.dll"
            if args.xp and not args.without_loader and loader.exists():
                (plugin.parent / arch).mkdir()
                shutil.copyfile(loader, plugin.parent / arch / loader.name)
            cmd = [work / exe, plugin, fixture, animated, plugin.with_suffix(".ini")]
            if args.webview2 is not None:
                cmd.append(os.path.relpath(args.webview2, folder) if args.webview2 else "")
            subprocess.run(cmd, cwd=root, env=env, check=True)


if __name__ == "__main__":
    main()
