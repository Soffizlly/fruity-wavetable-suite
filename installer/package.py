"""Build the distributable assets for one platform from its native ZIP."""
import argparse
import os
import plistlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from portable import package

HERE = Path(__file__).resolve().parent


def run(*args):
    subprocess.run(args, check=True)


def windows(archive, output):
    offline = output / "FruityWavetableBundle-Windows-x64.exe"
    shell = shutil.which("pwsh") or "powershell.exe"
    run(shell, "-NoProfile", "-File", HERE / "build.ps1", "-Package", archive,
        "-Output", offline, "-Makensis", os.environ.get("MAKENSIS", "makensis.exe"))
    compiler = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
    run(compiler, "/nologo", "/target:winexe", "/platform:x64", "/optimize+",
        "/reference:System.Web.Extensions.dll", "/reference:System.Windows.Forms.dll",
        "/out:" + str(output / "FruityWavetableBundle-Online-Windows-x64.exe"), HERE / "Online.cs")


def macos(archive, output):
    offline = output / "FruityWavetableBundle-macOS-Universal.pkg"
    run(sys.executable, HERE / "macos/build.py", archive, offline)
    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp) / "Fruity Wavetable Bundle Online.app"
        contents = app / "Contents"
        executable = contents / "MacOS/Online"
        executable.parent.mkdir(parents=True)
        resources = contents / "Resources"
        resources.mkdir()
        shutil.copyfile(HERE.parent / "scripts/install_mac.sh", resources / "install_mac.sh")
        (contents / "Info.plist").write_bytes(plistlib.dumps({
            "CFBundleIdentifier": "com.soffizlly.fruitywavetable.online",
            "CFBundleExecutable": "Online", "CFBundleName": "Fruity Wavetable Bundle Online",
            "CFBundlePackageType": "APPL", "CFBundleVersion": "1", "LSMinimumSystemVersion": "13.0",
        }))
        binaries = []
        for arch in ("arm64", "x86_64"):
            binary = Path(tmp) / arch
            run("swiftc", "-target", arch + "-apple-macos13.0", HERE / "macos/Online.swift", "-o", binary)
            binaries.append(binary)
        run("lipo", "-create", *binaries, "-output", executable)
        run("codesign", "--force", "--sign", "-", app)
        run("codesign", "--verify", app)
        run("ditto", "-c", "-k", "--keepParent", app, output / "FruityWavetableBundle-Online-macOS-Universal.zip")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    platform = "windows" if sys.platform == "win32" else "macos"
    suffix = "Windows-x64" if platform == "windows" else "macOS-Universal"
    package(args.archive, args.output / f"FruityWavetableBundle-Portable-{suffix}.zip", platform)
    (windows if platform == "windows" else macos)(args.archive, args.output)
