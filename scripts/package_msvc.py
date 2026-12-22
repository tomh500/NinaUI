"""Build a local MSVC x64 SDK with Python 3.10+ and the installed VS toolsets."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
CONFIGURATIONS = ("Debug", "Release", "ReleaseMT")
PROJECTS = ("NinaUI", "NinaModern")


def toolsets():
    locator = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    locations = subprocess.check_output([
        locator, "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
        "-property", "installationPath", "-utf8"
    ], encoding="utf-8-sig")
    found = {}
    for location in locations.splitlines():
        msbuild = Path(location) / "MSBuild/Current/Bin/amd64/MSBuild.exe"
        if msbuild.is_file():
            name = subprocess.check_output([
                msbuild, ROOT / "vs/NinaUI.vcxproj", "/nologo", "/p:Platform=x64",
                "/p:Configuration=Release", "-getProperty:PlatformToolset"
            ]).decode().strip()
            if not re.fullmatch(r"v[0-9]+", name):
                raise RuntimeError("Unexpected PlatformToolset")
            found.setdefault(name, msbuild)
    if not found:
        raise RuntimeError("No x64 MSVC toolset found")
    return found


def verify_archive(path):
    data = path.read_bytes().lower()
    # 无论编译器使用哪种调试格式，已知路径单独检查，不受下方启发式检测影响。
    for encoding in ("utf-8", "utf-16le"):
        for value in (str(ROOT), os.environ["USERPROFILE"], os.environ["COMPUTERNAME"]):
            for part in {value, value.replace("\\", "/")}:
                if part.lower().encode(encoding) in data:
                    raise RuntimeError(f"Local machine or directory in {path.name}")
    # 二进制校验和也可能碰巧含盘符前缀。排除紧随短片段的 DEL、C1 和解码错误，保留 NUL 结尾的短路径。
    for prefix, encoding in ((rb"[a-z]:[\\/]", "utf-8"), (rb"[a-z]\0:\0[\\/]\0", "utf-16le")):
        for match in re.finditer(prefix, data):
            tail = data[match.end():match.end() + 64].decode(encoding, errors="replace")
            if re.match(r'[^<>:"|?*\x00-\x1f\x7f-\x9f\ufffd]{3}(?![\x7f-\x9f\ufffd])', tail):
                raise RuntimeError(f"Absolute drive path in {path.name} at byte {match.start()}")


def build_libraries(staging, sdk, toolset, msbuild, standard, config):
    library = sdk / "lib/x64" / toolset / standard / config
    for name in PROJECTS:
        objects = staging / "obj" / toolset / standard / config / name
        subprocess.run([
            msbuild, ROOT / f"vs/{name}.vcxproj", "/nologo", "/nr:false", "/v:minimal",
            "/p:Platform=x64", f"/p:Configuration={config}", f"/p:NinaLanguageStandard={standard}",
            f"/p:ForceImportBeforeCppTargets={ROOT / 'vs/Package.targets'}",
            f"/p:NinaBuildDir={sdk}\\", f"/p:OutDir={library}\\", f"/p:IntDir={objects}\\",
        ], check=True)
        verify_archive(library / f"{name}.lib")


def main():
    BUILD.mkdir(exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix="msvc-", dir=BUILD))
    sdk = staging / "NinaUI"
    for toolset, msbuild in toolsets().items():
        for standard in ("stdcpp17", "stdcpp20"):
            for config in CONFIGURATIONS:
                build_libraries(staging, sdk, toolset, msbuild, standard, config)

    # 只打包公开文件，不递归复制工作树、Git 历史、调试符号或构建日志。
    for name in ("LICENSE", "CHANGELOG.rst", "docs/coverage.zh-CN.rst",
                 "NinaUI.props", "NinaModern.props", "docs/guide.zh-CN.rst",
                 "output/pdf/NinaUI-Guide-zh-CN.pdf"):
        target = sdk / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, target)
    shutil.copyfile(ROOT / "docs/sdk.zh-CN.rst", sdk / "README.rst")
    for source in (ROOT / "examples").glob("*/*"):
        if source.suffix in (".cpp", ".h") and source.is_file() and not source.is_symlink():
            target = sdk / source.relative_to(ROOT)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
    package = BUILD / "NinaUI-1.1.0-msvc-x64.zip"
    with ZipFile(staging / package.name, "w", compression=ZIP_DEFLATED) as archive:
        for source in sorted(sdk.rglob("*")):
            if source.is_file():
                member = source.relative_to(staging)
                if (source.suffix not in (".cpp", ".h", ".lib", ".rst", ".props", ".pdf")
                        and source.name not in ("NinaUI", "NinaModern", "LICENSE")):
                    raise RuntimeError(f"Unexpected SDK file: {member}")
                if re.search(r"prompt|提示词|(^|/)\.", member.as_posix(), re.I):
                    raise RuntimeError(f"Private SDK file: {member}")
                archive.write(source, member)
    (staging / package.name).replace(package)
    if staging.resolve().parent == BUILD.resolve() and staging.name.startswith("msvc-"):
        shutil.rmtree(staging)
    print(package)


if __name__ == "__main__":
    main()
