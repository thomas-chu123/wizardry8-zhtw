"""Extract and repack all 165 Wizardry 8 NPC script files (NPC SCRIPTS\\*.NSF).

Sources:
  - Reads base .NSF files from Data\\DATA.SLF
  - Applies Fan-Patch 1.28 overrides from Data\\ENG.SLF (e.g. NPC_ZANT.NSF)
  - Never modifies DATA.SLF or ENG.SLF; packs loose files into Data\\NPC SCRIPTS\\

Binary safety:
  - Strictly preserves all opcodes, operands, internal ASCII script names,
    and internal ASCII keywords (W8NpcQuoteSubEntry::text) untouched.
  - Strictly skips sentinel strings (EMPTY, BLANK, UNKNOWN, CLASSIFIED) that
    NPC Scripting.cpp checks literally.
  - Only replaces UTF-16LE subquotes (W8NpcScriptQuote::subquotes).

Usage:
  python tools/nsf_tool.py extract
  python tools/nsf_tool.py pack
"""
import argparse
import json
import os
import re
import struct
from pathlib import Path, PureWindowsPath

ROOT = Path(__file__).resolve().parent.parent
GAME_DIR = Path(os.environ.get("WIZ8_GAME_DIR", str(ROOT / "game" / "Wizardry8")))
DATA_SLF = GAME_DIR / "Data" / "DATA.SLF"
ENG_SLF = GAME_DIR / "Data" / "ENG.SLF"
OUT_NSF_DIR = GAME_DIR / "Data" / "NPC SCRIPTS"
JSON_PATH = ROOT / "translations" / "npc_scripts.json"

SENTINELS = {"EMPTY", "BLANK", "UNKNOWN", "CLASSIFIED"}
FMT_RE = re.compile(r"%(?:[-+0#]?\d*(?:\.\d+)?(?:[hlL]?[diuoxXeEfFgGcCsSp%]))")


def load_nsfs_from_slf(slf_path: Path) -> dict[str, bytes]:
    if not slf_path.exists():
        return {}
    res = {}
    with slf_path.open("rb") as f:
        hdr = f.read(532)
        n = struct.unpack_from("<i", hdr, 512)[0]
        f.seek(-n * 280, os.SEEK_END)
        entries = []
        for _ in range(n):
            e = f.read(280)
            name = e[0:256].split(b"\x00")[0].decode("latin1", errors="ignore")
            off, ln, st = struct.unpack_from("<IIB", e, 256)
            if st == 0 and name.lower().endswith(".nsf"):
                base = PureWindowsPath(name).name.upper()
                entries.append((base, off, ln))
        for base, off, ln in sorted(entries):
            f.seek(off)
            res[base] = f.read(ln)
    return res


def load_all_source_nsfs() -> dict[str, bytes]:
    nsfs = load_nsfs_from_slf(DATA_SLF)
    nsfs.update(load_nsfs_from_slf(ENG_SLF))  # preserve Fan-Patch fixes like NPC_ZANT.NSF
    return nsfs


def process_nsf(raw: bytes, repl_map: dict[tuple[int, int], str] | None = None) -> tuple[bytes, list[tuple[int, int, str]], int]:
    pos = 0
    out = bytearray()
    hdr = raw[pos : pos + 14]
    pos += 14
    out += hdr
    _, quote_count, name_ptr, _ = struct.unpack("<4sHII", hdr)
    if name_ptr != 0:
        (nlen,) = struct.unpack_from("<H", raw, pos)
        pos += 2
        out += struct.pack("<H", nlen)
        if nlen != 0:
            out += raw[pos : pos + nlen]
            pos += nlen

    quotes_found = []
    replaced = 0
    for qi in range(quote_count):
        qhdr = raw[pos : pos + 12]
        pos += 12
        out += qhdr
        _, subq_ptr, _, entry_count, _ = struct.unpack("<BIIHB", qhdr)
        if subq_ptr != 0:
            subq_cnt = raw[pos]
            pos += 1
            out.append(subq_cnt)
            for si in range(subq_cnt):
                (wlen,) = struct.unpack_from("<H", raw, pos)
                pos += 2
                if wlen != 0:
                    wbytes = raw[pos : pos + wlen * 2]
                    pos += wlen * 2
                    orig_txt = wbytes.decode("utf-16le", errors="replace")
                    quotes_found.append((qi, si, orig_txt))
                    if repl_map is not None and (qi, si) in repl_map:
                        new_txt = repl_map[(qi, si)]
                        if len(new_txt) > 1990:
                            raise ValueError(f"Subquote ({qi},{si}) exceeds 1990 wchar buffer: {len(new_txt)}")
                        new_bytes = new_txt.encode("utf-16le")
                        out += struct.pack("<H", len(new_txt))
                        out += new_bytes
                        replaced += 1
                    else:
                        out += struct.pack("<H", wlen)
                        out += wbytes
                else:
                    out += struct.pack("<H", 0)
        for _ in range(entry_count):
            ehdr = raw[pos : pos + 18]
            pos += 18
            out += ehdr
            _, _, _, _, sub_cnt, _ = struct.unpack("<BiiiBI", ehdr)
            for _ in range(sub_cnt):
                se = raw[pos : pos + 8]
                pos += 8
                out += se
                _, se_txt_ptr = struct.unpack("<iI", se)
                if se_txt_ptr != 0:
                    (tlen,) = struct.unpack_from("<H", raw, pos)
                    pos += 2
                    out += struct.pack("<H", tlen)
                    out += raw[pos : pos + tlen]
                    pos += tlen
    assert pos == len(raw), f"NSF parse trailing bytes: {pos} != {len(raw)}"
    return bytes(out), quotes_found, replaced


def cmd_extract() -> None:
    nsfs = load_all_source_nsfs()
    existing = {}
    if JSON_PATH.exists():
        prev = json.loads(JSON_PATH.read_text(encoding="utf-8"))
        for it in prev.get("entries", []):
            if it.get("zh"):
                existing[it["key"]] = it["zh"]

    entries = []
    total_chars = 0
    for fname, raw in sorted(nsfs.items()):
        rt, qs, _ = process_nsf(raw, None)
        assert rt == raw, f"Roundtrip failed on {fname}"
        for qi, si, txt in qs:
            ts = txt.strip()
            if not ts or ts.upper() in SENTINELS:
                continue
            key = f"{fname}:{qi}:{si}"
            total_chars += len(txt)
            entries.append(
                {
                    "key": key,
                    "file": fname,
                    "q": qi,
                    "s": si,
                    "en": txt,
                    "zh": existing.get(key, ""),
                }
            )

    JSON_PATH.parent.mkdir(parents=True, exist_ok=True)
    JSON_PATH.write_text(
        json.dumps(
            {
                "file_count": len(nsfs),
                "total_quotes": len(entries),
                "total_en_chars": total_chars,
                "entries": entries,
            },
            ensure_ascii=False,
            indent=2,
        ),
        encoding="utf-8",
    )
    print(f"Extracted {len(nsfs)} .NSF files, {len(entries)} translatable quotes, {total_chars} EN chars -> {JSON_PATH}")


def cmd_pack() -> None:
    nsfs = load_all_source_nsfs()
    doc = json.loads(JSON_PATH.read_text(encoding="utf-8"))
    by_file: dict[str, dict[tuple[int, int], str]] = {}
    for e in doc["entries"]:
        zh = e.get("zh", "")
        if zh:
            if FMT_RE.findall(e["en"]) != FMT_RE.findall(zh):
                raise ValueError(f"{e['key']} format mismatch: {FMT_RE.findall(e['en'])} vs {FMT_RE.findall(zh)}")
            by_file.setdefault(e["file"], {})[(e["q"], e["s"])] = zh

    OUT_NSF_DIR.mkdir(parents=True, exist_ok=True)
    files_written = 0
    total_tr = 0
    for fname, raw in sorted(nsfs.items()):
        rmap = by_file.get(fname)
        if not rmap:
            continue
        new_raw, _, rep = process_nsf(raw, rmap)
        (OUT_NSF_DIR / fname).write_bytes(new_raw)
        files_written += 1
        total_tr += rep
    print(f"Packed {files_written} .NSF files ({total_tr} quotes translated) -> {OUT_NSF_DIR}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["extract", "pack"])
    args = ap.parse_args()
    if args.cmd == "extract":
        cmd_extract()
    else:
        cmd_pack()
