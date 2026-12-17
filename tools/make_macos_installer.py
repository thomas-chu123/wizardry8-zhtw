"""Create a macOS ZIP installer for the Steam/Wine Traditional Chinese build."""
import argparse
import shutil
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = (
    "install_steam.py",
    "build_release.py",
    "stringdata_tool.py",
    "dbs_tool.py",
    "msg_tool.py",
    "nsf_tool.py",
    "keywords_tool.py",
)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default="1.0.2")
    parser.add_argument("--dll", type=Path, default=ROOT / "build" / "srDD_ZHTW.dll")
    parser.add_argument("--output-dir", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    dll = args.dll.resolve()
    if not dll.is_file():
        raise SystemExit(f"Missing prebuilt Steam DLL: {dll}")

    package_name = f"Wizardry8-zhtw-macOS-v{args.version}"
    args.output_dir.mkdir(parents=True, exist_ok=True)
    output = args.output_dir / f"{package_name}.zip"
    with tempfile.TemporaryDirectory(prefix="wizardry8-macos-installer-") as temp:
        stage = Path(temp) / package_name
        (stage / "files").mkdir(parents=True)
        payload = stage / "payload"
        (payload / "tools").mkdir(parents=True)
        for name in TOOLS:
            shutil.copy2(ROOT / "tools" / name, payload / "tools" / name)
        shutil.copytree(ROOT / "translations", payload / "translations")
        shutil.copytree(ROOT / "config", payload / "config")
        shutil.copy2(dll, stage / "files" / "srDD_ZHTW.dll")
        shutil.copy2(ROOT / "installer" / "fonts" / "Cubic_11.ttf", stage / "files" / "Cubic_11.ttf")
        (stage / "licenses").mkdir()
        shutil.copy2(ROOT / "installer" / "fonts" / "OFL.txt", stage / "licenses" / "Cubic-11-OFL.txt")
        shutil.copy2(ROOT / "installer" / "install_steam.command", stage)
        shutil.copy2(ROOT / "installer" / "launch_steam.command", stage)
        shutil.copy2(ROOT / "installer" / "README-macOS.txt", stage)
        for command in (stage / "install_steam.command", stage / "launch_steam.command"):
            command.chmod(0o755)
        with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
            for path in sorted(stage.rglob("*")):
                if path.is_file():
                    relative = path.relative_to(stage.parent)
                    info = zipfile.ZipInfo(relative.as_posix())
                    info.compress_type = zipfile.ZIP_DEFLATED
                    info.external_attr = (path.stat().st_mode & 0xFFFF) << 16
                    archive.writestr(info, path.read_bytes())
    print(f"Created {output} ({output.stat().st_size / (1024 * 1024):.1f} MB)")


if __name__ == "__main__":
    main()
