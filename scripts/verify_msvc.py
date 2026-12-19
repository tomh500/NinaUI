"""Exercise the locally built SDK as a standalone Visual Studio application."""
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZipFile

from package_msvc import BUILD, CONFIGURATIONS, ROOT, toolsets, verify_archive


def verify_config(app, sdk, msbuild, toolset, standard, config, mode):
    props = mode.startswith("sheet")
    modern = mode != "sheet-core"
    manual = mode == "manual"
    library = sdk / "lib/x64" / toolset / standard / config
    key = f"{toolset}-{standard}-{config}-{mode}"
    out = app / key
    subprocess.run([
        msbuild, app / "Directories.vcxproj", "/nologo", "/nr:false", "/v:quiet",
        "/p:Platform=x64", f"/p:Configuration={config}", f"/p:NinaLanguageStandard={standard}",
        f"/p:UseModern={modern}", f"/p:ManualLink={manual}", f"/p:UseSheet={props}",
        f"/p:SdkRoot={sdk}", f"/p:OutDir={out}\\", f"/p:IntDir={out}\\obj\\",
        *([] if props else [f"/p:LibraryFolder={library}"]),
    ], check=True)
    records = out / "obj"
    compile_cmd = next(records.rglob("CL.command.1.tlog")).read_text("utf-16").lower()
    link_cmd = next(records.rglob("link.command.1.tlog")).read_text("utf-16").lower()
    crt = {"Debug": "/mdd", "Release": "/md", "ReleaseMT": "/mt"}[config]
    for flag in ["/utf-8", f"/std:c++{standard[-2:]}", crt, "test_utf8"]:
        if flag not in compile_cmd.split():
            raise RuntimeError(f"{key} missing {flag}")
    if ("nina_no_autolink" in compile_cmd) != (manual or props):
        raise RuntimeError(f"{key} autolink mismatch")
    if (("ninaui.lib" in link_cmd) != (manual or props)
            or ("ninamodern.lib" in link_cmd) != (modern and (manual or props))):
        raise RuntimeError(f"{key} link dependencies mismatch")
    if props and str(library).lower() not in link_cmd:
        raise RuntimeError(f"{key} wrong SDK folder")
    subprocess.run([out / "Directories.exe"], cwd=out, check=True, timeout=20)
    print(f"PASS {key} /utf-8", flush=True)


def main():
    with tempfile.TemporaryDirectory(prefix="中文 SDK ", dir=BUILD) as folder:
        sdk = Path(folder) / "NinaUI"
        app = Path(folder) / "应用"
        app.mkdir()
        with ZipFile(BUILD / "NinaUI-1.0.3-msvc-x64.zip") as package:
            package.extractall(folder)
        for path in sdk.rglob("*.lib"):
            verify_archive(path)
        for filename in ("Directories.vcxproj", "main.cpp"):
            shutil.copyfile(ROOT / "tests/consumer" / filename, app / filename)
        for toolset, msbuild in toolsets().items():
            for standard in ("stdcpp17", "stdcpp20"):
                for config in CONFIGURATIONS:
                    for mode in ("auto", "manual", "sheet-core", "sheet-modern"):
                        verify_config(app, sdk, msbuild, toolset, standard, config, mode)


if __name__ == "__main__":
    main()
