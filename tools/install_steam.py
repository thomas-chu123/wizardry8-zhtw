"""Build the original Steam Mac version of Wizardry 8 in a new directory."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
STEAM_SHA256 = "18a74ff61c65b8a2d4cfa11ffce82ad7fef022a94eaf0c2f217e479e981420d2"


def install(source: Path, target: Path, font: Path, compiler: str,
            dll: Path | None = None, font_license: Path | None = None):
    source = source.resolve()
    target = target.resolve()
    if target.exists() or target.is_relative_to(source):
        raise SystemExit("Choose a new directory outside the game folder.")
    if hashlib.sha256((source / "Wiz8.exe").read_bytes()).hexdigest() != STEAM_SHA256:
        raise SystemExit("Unsupported Wiz8.exe. Only the verified Steam Mac build is supported.")
    for name in ("Wiz8.dll", "Wiz8_v128.exe", "cfagent1.28.dll", "Dll/srDD_ZHTW.dll"):
        if (source / name).exists():
            raise SystemExit("Use a clean Steam installation without patches.")
    cfg = (source / "3DVideo.CFG").read_bytes().splitlines()
    if len(cfg) < 5:
        raise SystemExit("Invalid 3DVideo.CFG. Launch the original Steam game once, then retry.")
    if not (source / "Dll/srDD_OpenGL.dll").is_file():
        raise SystemExit("The clean Steam game is missing Dll/srDD_OpenGL.dll.")
    if not font.is_file():
        raise SystemExit("Missing Cubic_11.ttf")
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as work:
        stage = Path(work) / "game"
        module = Path(work) / "srDD_ZHTW.dll"
        if dll is None:
            subprocess.run([compiler, "-std=c++17", "-DW8_STEAM", "-fasm-blocks",
                            "-fms-extensions", "-mstackrealign", "-O2", "-static", "-shared",
                            ROOT / "src/wiz8_zh_tw.cpp", ROOT / "src/steam.def",
                            "-lopengl32", "-lgdi32", "-luser32", "-o", module], check=True)
        else:
            if not dll.is_file():
                raise SystemExit(f"Missing prebuilt Steam DLL: {dll}")
            shutil.copyfile(dll, module)
        shutil.copytree(source, stage)
        shutil.copyfile(stage / "Dll/srDD_OpenGL.dll", stage / "W8GL.dll")
        shutil.copyfile(module, stage / "Dll" / module.name)
        # Configure only the new copy for the OpenGL-backed translated renderer.
        # Keep the user's Steam installation and its original video settings intact.
        cfg[0] = b"ZHTW"
        cfg[3] = b"32"
        (stage / "3DVideo.CFG").write_bytes(b"\r\n".join(cfg) + b"\r\n")
        fonts = stage / "Data/FONTS"
        fonts.mkdir(exist_ok=True)
        shutil.copyfile(font, fonts / "Cubic_11.ttf")
        if font_license is not None:
            if not font_license.is_file():
                raise SystemExit(f"Missing font license: {font_license}")
            shutil.copyfile(font_license, fonts / "OFL-Cubic-11.txt")
        ini = (ROOT / "config/wiz8_zh_tw.ini").read_text(encoding="utf-8")
        ini = ini.replace("FaceName=PMingLiU", "FaceName=Cubic 11").replace("; FontFile=", "FontFile=")
        (stage / "wiz8_zh_tw.ini").write_text(ini, encoding="utf-8")
        # The keyword generator writes a JSON file. Keep that output outside the checkout.
        env = dict(os.environ, WIZ8_GAME_DIR=str(stage), WIZ8_KEYWORDS_JSON=str(Path(work) / "keywords.json"))
        subprocess.run([sys.executable, ROOT / "tools/build_release.py", "pack",
                        "--game-dir", stage], env=env, check=True)
        if len(list((stage / "Data/NPC SCRIPTS").glob("*.NSF"))) != 165:
            raise SystemExit("Incomplete NPC translations")
        stage.rename(target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("target", type=Path)
    parser.add_argument("--font", required=True, type=Path)
    parser.add_argument("--compiler", default="i686-w64-mingw32-clang++")
    parser.add_argument("--dll", type=Path, help="Use a prebuilt Steam DLL instead of compiling")
    parser.add_argument("--font-license", type=Path, help="Copy the font license alongside the font")
    args = parser.parse_args()
    install(args.source, args.target, args.font, args.compiler, args.dll, args.font_license)
