"""Build and run frame tests after building both Release targets."""
import os
from pathlib import Path
import subprocess


def main():
    root = Path(__file__).resolve().parents[1]
    work = root / "build/native-tests"
    work.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, TEMP=str(work), TMP=str(work), LOCALAPPDATA=str(work),
               VSCMD_SKIP_SENDTELEMETRY="1")
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vcvars = subprocess.check_output(
        [vswhere, "-latest", "-find", r"VC\Auxiliary\Build\vcvarsall.bat"], text=True
    ).strip()
    for arch, out in (("x64", "x64"), ("x86", "x32")):
        objects = root / out / "obj/Release"
        files = [p for p in objects.glob("*.obj")
                 if p.stem not in {"svg_wlx", "animation_view", "pch"}]
        args = " ".join(f'"{os.path.relpath(p, work)}"' for p in files)
        exe = f"frames-{arch}.exe"
        subprocess.run(
            f'call "{vcvars}" {arch} >nul && cl /nologo /EHsc /std:c++17 /MT /GL /DLUNASVG_BUILD_STATIC '
            f'/I../../third_party/lunasvg/include ../../test_host/test_native.cpp {args} user32.lib gdi32.lib '
            f'/Fo:frames-{arch}.obj /Fe:{exe}', cwd=work, env=env, shell=True, check=True)
        subprocess.run([work / exe], cwd=root, env=env, check=True)


if __name__ == "__main__":
    main()
