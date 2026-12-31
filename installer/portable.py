"""Generate manual-install archives from the same binaries as the offline setup."""
import argparse
import struct
import tempfile
import zipfile
from pathlib import Path

PLUGINS = [
    ("wavetable", "VFX Wavetable", "Generators"),
    ("warp", "VFX Warp Distortion", "Effects"),
    ("unison", "VFX Unison", "Effects"),
    ("dynamics", "Multiband Dynamics", "Effects"),
    ("legacy", "Fruity Unison (Legacy)", "Effects"),
]


def preset(folder, name, category, platform):
    generator = category == "Generators"
    title = (name + "\0").encode("utf-16le")
    routing = bytearray(52)
    routing[8] = 2
    routing[16] = 16 if generator else 0
    data = b"\xc7\x0711.5.5\x00\x1c\x01\xc9" + bytes([len(title)]) + title + b"\xd4\x34" + routing
    (folder / "preset.fst").write_bytes(b"FLhd\x06\x00\x00\x00\x30\x00\x02\x00\x30\x00FLdt"
                                       + struct.pack("<I", len(data)) + data)
    windows = platform == "windows"
    extension = "dll" if windows else "dylib"
    path = f"Plugins/Fruity/{category}/{name}/{name}_x64.{extension}"
    metadata = [
        "fileversion=2", f"ps_name={name}",
        f"ps_presetfilename=%FLPluginDBPath%/Installed/{category}/Fruity/{name}.fst",
        "ps_files=1", f"ps_file_name_0={name}", f"ps_file_filename_0=%FLPath%/{path}",
        f"ps_file_plugclass_0={3 if generator else 2}", f"ps_file_type_0={2 if generator else 1}",
        "ps_file_bitsize_0=64", "ps_file_arch_0=Intel" if windows else "ps_file_arch_0=ARM64",
        "ps_file_scanflags_0=1", "ps_file_vendorname_0=Image-Line", "",
    ]
    content = "\n".join(metadata)
    (folder / "preset.nfo").write_bytes((content.replace("/", "\\").replace("\n", "\r\n")
                                         if windows else content).encode("ascii"))
    (folder / "name").write_text(name)
    (folder / "category").write_text(category)


def package(archive, output, platform):
    windows = platform == "windows"
    extension = "dll" if windows else "dylib"
    expected = {f"{name}_x64.{extension}" for _, name, _ in PLUGINS}
    with zipfile.ZipFile(archive) as source, tempfile.TemporaryDirectory() as temp:
        if set(source.namelist()) != expected or len(source.namelist()) != 5 or source.testzip():
            raise ValueError("Expected five native plugin binaries")
        with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED) as bundle:
            bundle.write(Path(__file__).with_name("PORTABLE.md"), "README.md")
            for key, name, category in PLUGINS:
                base = "Legacy" if key == "legacy" else "Plugins"
                binary = f"{name}_x64.{extension}"
                dest = f"{base}/Fruity/{category}/{name}"
                bundle.writestr(f"{dest}/{binary}", source.read(binary))
                bundle.writestr(f"{dest}/Plugin.nfo", "ps_vendorname=Image-Line" +
                                (f"\r\nps_name={name}\r\n" if windows else ""))
                folder = Path(temp)
                preset(folder, name, category, platform)
                favorite = f"{category}/Patcher" if name.startswith("VFX") else category
                db = "Legacy Database" if key == "legacy" else "Plugin database"
                for sub in (f"Installed/{category}/Fruity", favorite):
                    for ext in ("fst", "nfo"):
                        bundle.write(folder / f"preset.{ext}", f"{db}/{sub}/{name}.{ext}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("platform", choices=["windows", "macos"])
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    package(args.archive, args.output, args.platform)
