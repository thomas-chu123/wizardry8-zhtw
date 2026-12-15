import struct
import tempfile
import unittest
from pathlib import Path

import install_steam
import nsf_tool


class SteamTests(unittest.TestCase):
    def test_slf_windows_path(self):
        with tempfile.TemporaryDirectory() as root:
            archive = Path(root) / "DATA.SLF"
            header = bytearray(532)
            struct.pack_into("<i", header, 512, 1)
            entry = struct.pack("<256sIIB15x", b"NPC SCRIPTS\\npc_test.nsf", 532, 3, 0)
            archive.write_bytes(header + b"abc" + entry)
            self.assertEqual(nsf_tool.load_nsfs_from_slf(archive), {"NPC_TEST.NSF": b"abc"})

    def test_unsupported_game(self):
        with tempfile.TemporaryDirectory() as root:
            folder = Path(root)
            src = folder / "source"
            src.mkdir()
            (src / "Wiz8.exe").write_bytes(b"unsupported")
            with self.assertRaisesRegex(SystemExit, "Unsupported"):
                install_steam.install(src, folder / "new", folder / "font", "unused")
            self.assertFalse((folder / "new").exists())

    def test_protect_source_and_existing_games(self):
        with tempfile.TemporaryDirectory() as root:
            folder = Path(root)
            for dest in (folder, folder / "child", folder.parent):
                with self.assertRaisesRegex(SystemExit, "new directory"):
                    install_steam.install(folder, dest, folder / "font", "unused")


if __name__ == "__main__":
    unittest.main()
