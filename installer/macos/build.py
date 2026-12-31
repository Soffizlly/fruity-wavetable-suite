"""Build a macOS product archive from the released Universal ZIP."""
import argparse
import re
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path
from resources import resources
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from portable import preset, PLUGINS
from xml.etree import ElementTree as ET

HERE = Path(__file__).resolve().parent
VERSION = re.search(r"project\(FruityWavetableSuite VERSION ([0-9.]+)",
                    (HERE.parents[1] / "CMakeLists.txt").read_text()).group(1)
TARGET = "/Applications/FL Studio 2026.app/Contents/Resources/FL/Plugins/Fruity"


def run(*args):
    subprocess.run(args, check=True)


def component(archive, work, key, name, category):
    root = work / key / "root"
    scripts = work / key / "scripts"
    root.mkdir(parents=True)
    scripts.mkdir()
    binary = root / (name + "_x64.dylib")
    binary.write_bytes(archive.read(binary.name))
    binary.chmod(0o755)
    architectures = subprocess.check_output(["lipo", "-archs", binary], text=True).split()
    if not {"arm64", "x86_64"}.issubset(architectures):
        raise ValueError(f"Expected Universal binary for {name}")
    run("codesign", "--verify", binary)
    (root / "Plugin.nfo").write_text("ps_vendorname=Image-Line")
    for script in ("preinstall", "postinstall"):
        shutil.copyfile(HERE / script, scripts / script)
        (scripts / script).chmod(0o755)
    preset(scripts, name, category, "macos")
    identifier = "com.soffizlly.fruitywavetable." + key
    run("pkgbuild", "--root", root, "--scripts", scripts, "--identifier", identifier,
        "--version", VERSION, "--install-location", f"{TARGET}/{category}/{name}",
        work / (key + ".pkg"))
    return identifier


def distribution(work, identifiers):
    product = ET.Element("installer-gui-script", minSpecVersion="2")
    ET.SubElement(product, "title").text = "Fruity Wavetable Bundle"
    ET.SubElement(product, "options", customize="always", hostArchitectures="arm64,x86_64",
                  require_scripts="false")
    ET.SubElement(product, "domains", enable_localSystem="true", enable_anywhere="false",
                  enable_currentUserHome="false")
    ET.SubElement(product, "welcome", file="Welcome.html")
    ET.SubElement(product, "conclusion", file="Conclusion.html")
    outline = ET.SubElement(product, "choices-outline")
    for key, name, category in PLUGINS:
        ET.SubElement(outline, "line", choice=key)
        choice = ET.SubElement(product, "choice", id=key, title=name, description=key,
                               start_selected="false" if key == "legacy" else "true")
        ET.SubElement(choice, "pkg-ref", id=identifiers[key])
        ref = ET.SubElement(product, "pkg-ref", id=identifiers[key], version=VERSION)
        ref.text = key + ".pkg"
    ET.ElementTree(product).write(work / "Distribution", encoding="utf-8", xml_declaration=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp, zipfile.ZipFile(args.archive) as archive:
        work = Path(temp)
        identifiers = {item[0]: component(archive, work, *item) for item in PLUGINS}
        distribution(work, identifiers)
        resources(work / "resources", VERSION)
        run("productbuild", "--distribution", work / "Distribution", "--package-path", work,
            "--resources", work / "resources", args.output)
if __name__ == "__main__":
    main()
