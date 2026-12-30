"""Check known XP loader regressions and package both Release builds."""
from pathlib import Path
import argparse
from zipfile import ZipFile, ZIP_DEFLATED

import pefile


ROOT = Path(__file__).resolve().parents[1]


def checked_plugin(platform, name, machine, minor):
    data = (ROOT / "build/xp" / platform / "Release" / name).read_bytes()
    pe = pefile.PE(data=data)
    header = pe.OPTIONAL_HEADER
    # XP does not provision static TLS for a DLL loaded with LoadLibrary.
    # Check the final image, including compiler guards and third-party code.
    tls = header.DATA_DIRECTORY[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_TLS"]]
    if tls.VirtualAddress or tls.Size:
        raise ValueError(f"{name} contains static TLS, unsafe for dynamic loading on XP")
    if pe.FILE_HEADER.Machine != machine or (
        header.MajorSubsystemVersion, header.MinorSubsystemVersion
    ) != (5, minor):
        raise ValueError(f"{name} has the wrong machine or subsystem version")
    for dll in pe.DIRECTORY_ENTRY_IMPORT:
        if dll.dll.lower() not in (b"kernel32.dll", b"user32.dll", b"advapi32.dll",
                                   b"gdi32.dll", b"comctl32.dll", b"comdlg32.dll",
                                   b"ole32.dll", b"crypt32.dll", b"shlwapi.dll"):
            raise ValueError(f"{name} has an unexpected dependency on {dll.dll}")
        for entry in dll.imports:
            if dll.dll.lower() == b"shlwapi.dll" and entry.ordinal == 12:
                continue  # SHCreateMemStream on XP
            if not entry.name or any(token in entry.name for token in (
                b"EventRegister", b"EventUnregister", b"EventSetInformation", b"EventWrite",
                b"SRWLock", b"ConditionVariable", b"Fls", b"InitializeCriticalSectionEx",
                b"GetSystemTimePreciseAsFileTime", b"RegGetValue", b"GetTickCount64"
            )):
                raise ValueError(f"{name} needs import review for {dll.dll} {entry.name}")
    required = set((ROOT / "src/svg_wlx.def").read_bytes().split()[1:])
    missing = required - {symbol.name for symbol in pe.DIRECTORY_ENTRY_EXPORT.symbols}
    if missing:
        raise ValueError(f"{name} lacks exports {missing}")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test-build", action="store_true", help="keep the published ZIP intact")
    args = parser.parse_args()
    sdk = ROOT / "build/deps/Microsoft.Web.WebView2.1.0.3537.50"
    descriptor = (ROOT / "pluginst.inf").read_text().splitlines()
    version = next(line.split("=")[1] for line in descriptor if line.startswith("version="))
    files = {
        "pluginst.inf": (ROOT / "pluginst.inf").read_bytes(),
        "svg_wlx.wlx": checked_plugin("Win32", "svg_wlx.wlx", 0x14C, 1),
        "svg_wlx.wlx64": checked_plugin("x64", "svg_wlx.wlx64", 0x8664, 2),
        "svg_wlx_sample.ini": (ROOT / "svg_wlx.ini").read_bytes(),
        "README.md": (ROOT / "DIST_README.md").read_bytes(),
    }
    for name in ("CHANGELOG.md", "LICENSE", "THIRD_PARTY_NOTICES.md"):
        files[name] = (ROOT / name).read_bytes()
    for platform, arch in (("Win32", "x86"), ("x64", "x64")):
        loader = f"{arch}/WebView2Loader.dll"
        files[loader] = (ROOT / "build/xp" / platform / "Release" / loader).read_bytes()
        if files[loader] != (sdk / "build/native" / loader).read_bytes():
            raise ValueError(f"Unexpected loader: {loader}")
        plugin = "svg_wlx.wlx" if arch == "x86" else "svg_wlx.wlx64"
        if b"CreateCoreWebView2EnvironmentWithOptions" not in files[plugin]:
            raise ValueError(f"WebView2 support missing for {arch}")
    for name in ("LICENSE.txt", "NOTICE.txt"):
        files["WebView2-" + name] = (sdk / name).read_bytes()
    suffix = "-xp-test" if args.test_build else ""
    path = ROOT / "dist" / f"svg_wlx-{version}-universal{suffix}.zip"
    path.parent.mkdir(exist_ok=True)
    with ZipFile(path, "w", ZIP_DEFLATED) as archive:
        for name, data in files.items():
            archive.writestr(name, data)
    print(path)


if __name__ == "__main__":
    main()
