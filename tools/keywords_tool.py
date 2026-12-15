"""Build Traditional Chinese NPC dialogue keyword display dictionary.

Generates:
  - translations/keywords.json (structured source)
  - game/Wizardry8/Data/STRINGS/keywords_zh_tw.txt (UTF-8 TSV: English<TAB>Traditional Chinese)

Used at runtime by cfagent1.28.dll ONLY for display in the right-hand NPC keyword list.
Underlying keywords, save files, sorting, auto-categorization, and bottom input box
remain 100% pure English.
"""
import json
import os
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME_DIR = Path(os.environ.get("WIZ8_GAME_DIR", str(ROOT / "game" / "Wizardry8")))
DATA_SLF = GAME_DIR / "Data" / "DATA.SLF"
ITEMS_JSON = ROOT / "translations" / "dbs" / "items.json"
OUT_JSON = Path(os.environ.get("WIZ8_KEYWORDS_JSON", ROOT / "translations" / "keywords.json"))
OUT_TXT = GAME_DIR / "Data" / "STRINGS" / "keywords_zh_tw.txt"

sys.path.insert(0, str(ROOT / "tools"))
import nsf_tool  # noqa: E402

# Curated Taiwan Traditional Chinese translations (matching glossary.md & npc_scripts.json).
# Keys are matched case-insensitively at runtime. Values should be pure Chinese (no English suffix),
# because the DLL automatically formats them as "<中文> <English>" (or "<中文>\n<English>" when wrapping).
CURATED: dict[str, str] = {
    # --- Built-in UI placeholder ---
    "[No Keywords]": "[無關鍵字]",

    # --- All 102 NSF taught keywords (kinds 25-28, 31-34) ---
    "Al-Adryian": "阿爾阿德里安",
    "Al-Sedexus": "阿爾塞德克薩斯",
    "Alliance": "結盟",
    "Anna": "安娜",
    "Anselm": "安瑟姆",
    "Antone": "安東尼",
    "Arnika": "亞尼卡",
    "Ascension": "飛昇",
    "Ascension Peak": "飛昇峰",
    "Astral Dominae": "星界主宰",
    "Background": "身世背景",
    "Bayjin": "貝金灘",
    "Beastslayer Axe": "屠獸者戰斧",
    "Bela": "貝拉",
    "Bomb": "炸彈",
    "Braffit": "布拉菲特",
    "Brekek": "布雷克克",
    "Brotherhood": "兄弟會",
    "Canezou of Al-Sedexus": "阿爾塞德克薩斯胸甲",
    "Change": "變革",
    "Chaos Moliri": "混沌造物",
    "Chief Gari": "酋長加里",
    "Cosmic Circle": "星界之環",
    "Cosmic Forge": "星界神筆",
    "Cosmic Lord": "星界領主",
    "Cosmic Lords": "星界領主",
    "Crock": "克洛克",
    "Dark Savant": "黑暗智者",
    "Destinae Dominus": "命運主宰",
    "Destiny Arrives Tonight": "命運今夜降臨",
    "Dominus": "多明納斯",
    "Don Barlone": "巴隆老大",
    "Drazic": "德拉齊克",
    "Ebon Staff": "黑檀法杖",
    "Featherweight Armor": "羽輕護甲",
    "Ferro": "費羅",
    "Fuzzfas": "法茲法斯",
    "General Yamir": "亞米爾將軍",
    "Glumph": "格朗夫",
    "Guardia": "瓜迪亞",
    "He'Li": "赫莉",
    "Helazoid": "海拉佐德族",
    "Helazoids": "海拉佐德族",
    "Helm of Serenity": "寧靜頭盔",
    "Higardi": "海加迪人",
    "Ivory Blade": "象牙之刃",
    "Knowledge": "知識",
    "Kunar": "庫納爾",
    "Life": "生命",
    "Madras": "馬德拉斯",
    "Marten": "馬丁",
    "Marten's Bluff": "馬丁斷崖",
    "Marten's Helm": "馬丁頭盔",
    "Milano Calzone": "米蘭諾‧卡爾佐內",
    "Mirror Armor": "鏡面護甲",
    "Monastery": "修道院",
    "Monestary": "修道院",
    "Mook": "穆克人",
    "Mt. Gigas": "吉加斯山",
    "Nargisst": "納吉斯特號",
    "Perfume": "香水",
    "Phoonzang": "馮桑",
    "Rapax": "拉帕克斯族",
    "Rapax Army": "拉帕克斯軍隊",
    "Rapax Away Camp": "拉帕克斯前線營地",
    "Rapax Castle": "拉帕克斯城堡",
    "Rapax King": "拉帕克斯王",
    "Rapax Rift": "拉帕克斯裂谷",
    "Rattkin": "鼠人幫",
    "Rattus": "拉圖斯",
    "Razuka": "拉祖卡派",
    "Roadhouse": "路邊酒館",
    "Rodan Lewarx": "羅丹‧勒瓦克斯",
    "Rubble": "拉布爾",
    "Rynjin": "林金族",
    "Sadok": "薩多克",
    "Sea Caves": "海蝕洞",
    "Seventh Bough": "第七枝幹",
    "Sex": "情色",
    "Sgt. Balbrak": "巴布拉克中士",
    "Shaman": "薩滿",
    "Sparkle": "史帕克",
    "Steelhide Armor": "鋼皮護甲",
    "Steelhide Breastplate": "鋼皮胸甲",
    "T'Rang": "泰朗族",
    "Templar": "聖殿騎士",
    "Templars": "聖殿騎士",
    "Temple": "神殿",
    "Temple of the Initiate": "初階者神殿",
    "Tower": "高塔",
    "Tramain": "特拉曼",
    "Transfer to Base": "調派至主營地",
    "Trinity": "三大神器",
    "Trooper": "機械騎兵",
    "Troopers": "智者機械兵",
    "Trynnie": "特林尼族",
    "Trynton": "特林頓",
    "Umpani": "安帕尼族",
    "Vampire Chain": "吸血鬼鏈甲",
    "Vi Domina": "薇‧多米娜",
    "Yamir": "亞米爾",
    "Z'Ant": "贊特",
    "Zynaryx Plate": "辛納里克斯板甲",

    # --- All remaining NPC.DBS names & built-in person keywords ---
    "Al-Asaiz": "阿爾阿賽茲",
    "Al-Child": "阿爾之子",
    "Al-Lure": "阿爾魯爾",
    "Al-Madeus": "阿爾馬德烏斯",
    "Aletheides": "阿勒泰德斯",
    "Amit": "阿米特",
    "Armika Harassment": "亞尼卡巡邏兵",
    "Arnika Bank Guard": "亞尼卡銀行守衛",
    "Arnika Fellow": "亞尼卡居民",
    "Arnika Guard": "亞尼卡守衛",
    "Arnika Patrol": "亞尼卡巡邏隊",
    "Balbrak": "巴布拉克",
    "Bildublu": "比爾杜布魯",
    "Blackbox": "黑盒子",
    "Burz": "布爾茲",
    "Callisto": "卡利斯托號",
    "Constable": "治安官",
    "DS Ball": "黑暗智者球體",
    "DS Bomb": "黑暗智者炸彈",
    "EWAXX": "EWAXX終端機",
    "EWAXX CANNON1": "EWAXX主砲一號",
    "EWAXX Landing": "EWAXX降落平台",
    "EWAXX Officer 2": "EWAXX軍官二號",
    "EWAXX Officer1": "EWAXX軍官一號",
    "EWAXX SENTRY": "EWAXX哨兵",
    "EWAXX Teleport": "EWAXX傳送裝置",
    "EWAXXCANNON2": "EWAXX主砲二號",
    "EWAXXLIFT1": "EWAXX升降梯一號",
    "EWAXXLIFT2": "EWAXX升降梯二號",
    "EWAXXLIFT3": "EWAXX升降梯三號",
    "EWAXXTOPDOOR1": "EWAXX頂門一號",
    "EWAXXTOPDOOR2": "EWAXX頂門二號",
    "EWAXXTRAIN": "EWAXX列車",
    "HLL Scanning Panel": "HLL掃描面板",
    "HllIntruder": "HLL入侵警報",
    "Jan-Ette": "珍妮特",
    "King's Assassin": "國王刺客",
    "Lorrac": "洛拉克",
    "Mook Guard": "穆克守衛",
    "Mook Patrol": "穆克巡邏隊",
    "Myles": "邁爾斯",
    "Nord": "諾德",
    "Orbittracker": "軌道追蹤器",
    "Panrack": "潘拉克",
    "Pvt. Panrack": "潘拉克一等兵",
    "Pvt. Sparkle": "史帕克二等兵",
    "RFS-81": "RFS-81機器人",
    "Rafe": "雷夫",
    "Rapax Drunk": "醉酒拉帕克斯",
    "Rapax Female Guard": "拉帕克斯女守衛",
    "Rapax Female Patrol": "拉帕克斯女巡邏隊",
    "Rapax Guard": "拉帕克斯守衛",
    "Rapax Harassment": "拉帕克斯巡邏兵",
    "Rapax Jail Guard": "拉帕克斯獄卒",
    "Rapax Patrol": "拉帕克斯巡邏隊",
    "Rapax Prisoner": "拉帕克斯囚犯",
    "Rapax Trooper": "拉帕克斯騎兵",
    "Rattkin Guard": "鼠人守衛",
    "Rattkin Harass": "鼠人幫眾",
    "Rattkin Patrol": "鼠人巡邏隊",
    "Rattus Rattus": "拉圖斯",
    "Raven Rapax": "渡鴉拉帕克斯",
    "Roddy T'Rang": "羅迪泰朗",
    "Savant Henchman": "智者爪牙",
    "Savant Trooper": "智者機械騎兵",
    "Saxx": "薩克斯",
    "Saydin": "賽丁",
    "Screg": "斯克雷格",
    "Sexus": "賽克薩斯",
    "Sgt. Bildublu": "比爾杜布魯中士",
    "Sgt. Glumph": "格朗夫中士",
    "Sgt. Kunar": "庫納爾中士",
    "Sgt. Rubble": "拉布爾中士",
    "Shaman Das": "薩滿達斯",
    "Speaker": "擴音器",
    "Surdan": "蘇丹",
    "T'Rang Guard": "泰朗守衛",
    "T'Rang Harassment": "泰朗巡邏兵",
    "T'Rang Patrol": "泰朗巡邏隊",
    "T'Rang Pilot": "泰朗飛行員",
    "Tantris": "坦特里斯",
    "Templar Guard": "聖殿騎士守衛",
    "The Rapax King": "拉帕克斯王",
    "The Rapax Prince": "拉帕克斯王子",
    "The Rapax Queen": "拉帕克斯女王",
    "Trynnie Ghost": "特林尼幽靈",
    "Trynnie Guard": "特林尼守衛",
    "Trynnie Patrol": "特林尼巡邏隊",
    "Umpani Guard": "安帕尼守衛",
    "Umpani Harass": "安帕尼巡邏兵",
    "Umpani Hut Hut": "安帕尼操練兵",
    "Umpani Patrol": "安帕尼巡邏隊",
    "Urq": "烏爾克",

    # --- Built-in places & high-frequency dialogue keywords / aliases ---
    "Mine Tunnels": "礦坑隧道",
    "Swamp": "沼澤區",
    "Arnika Road": "亞尼卡大道",
    "Northern Wilderness": "北部荒野",
    "Wilderness Clearing": "荒野空地",
    "Bayjin Shallows": "貝金淺灘",
    "Mt. Gigas Caves": "吉加斯山洞窟",
    "Mt. Gigas Water Caves": "吉加斯山水洞",
    "Umpani Base Camp": "安帕尼主營地",
    "Lower Monastery": "修道院底層",
    "Upper Monastery": "修道院上層",
    "City of Skies": "天空之城",
    "New City": "新城",
    "Munkharama": "蒙卡拉瑪",
    "Ukpyr": "烏克皮爾",
    "Nyctalinth": "尼克塔林斯",
    "Dionysceus": "戴歐尼修斯",
    "Gorn": "戈恩族",
    "Gorns": "戈恩族",
    "Dane": "丹恩族",
    "Danes": "丹恩族",
    "Munk": "蒙克族",
    "Munks": "蒙克族",
    "IUF": "星際聯合軍",
    "I.U.F.": "星際聯合軍",
    "Black Ship": "黑船",
    "Savant": "黑暗智者",
    "Savant Ship": "智者飛船",
    "T'Rang Ship": "泰朗飛船",
    "Umpani Ship": "安帕尼飛船",
    "Rapax Queen": "拉帕克斯女王",
    "Rapax Prince": "拉帕克斯王子",
    "Rattkin Ruins": "鼠人廢墟",
    "Rodan": "羅丹",
    "Milano": "米蘭諾",
    "Vi": "薇‧多米娜",
    "Zant": "贊特",
    "Gari": "加里",
    "Barlone": "巴隆",
    "Sedexus": "阿爾塞德克薩斯",
    "Dominae": "星界主宰",
    "Moliri": "混沌造物",
    "Destinae": "命運主宰",
    "Mount Gigas": "吉加斯山",
    "Gigas": "吉加斯山",
    "Sea Cave": "海蝕洞",
    "Mooks": "穆克人",
    "T'Rangs": "泰朗族",
    "Trangs": "泰朗族",
    "Trang": "泰朗族",
    "Umpanis": "安帕尼族",
    "Trynnies": "特林尼族",
    "Higardis": "海加迪人",
    "Rattkins": "鼠人幫",
    "Rapaxes": "拉帕克斯族",
    "Rynjins": "林金族",

    # Common player-typed topics
    "Name": "姓名",
    "Job": "職業",
    "Work": "工作",
    "Mission": "任務",
    "Quest": "任務",
    "Quests": "任務",
    "Rumors": "傳聞",
    "Rumours": "傳聞",
    "News": "消息",
    "Story": "故事",
    "Stories": "故事",
    "Tale": "傳說",
    "History": "歷史",
    "Help": "幫忙",
    "Join": "入隊",
    "Leave": "離開",
    "Recruit": "招募",
    "Trade": "交易",
    "Buy": "購買",
    "Sell": "販售",
    "Shop": "商店",
    "Store": "商店",
    "Supplies": "補給",
    "Items": "物品",
    "Weapons": "武器",
    "Weapon": "武器",
    "Armor": "護甲",
    "Magic": "魔法",
    "Spell": "法術",
    "Spells": "法術",
    "Scroll": "卷軸",
    "Scrolls": "卷軸",
    "Potion": "藥水",
    "Potions": "藥水",
    "Heal": "治療",
    "Train": "訓練",
    "Training": "訓練",
    "Artifact": "神器",
    "Artifacts": "神器",
    "Relic": "聖物",
    "Relics": "聖物",
    "Prophecy": "預言",
    "Portal": "傳送門",
    "Teleporter": "傳送器",
    "Ship": "飛船",
    "Space": "太空",
    "Map": "地圖",
    "Key": "鑰匙",
    "Keys": "鑰匙",
    "Password": "密碼",
    "Code": "代碼",
    "Secret": "秘密",
    "Secrets": "秘密",
    "War": "戰爭",
    "Peace": "和平",
    "God": "神明",
    "Gods": "眾神",
    "Deity": "神祇",
    "Deities": "神祇",
    "King": "國王",
    "Queen": "女王",
    "Prince": "王子",
    "Lord": "領主",
    "Lords": "領主",
    "Castle": "城堡",
    "Cave": "洞窟",
    "Caves": "洞窟",
    "Rift": "裂谷",
    "Peak": "山峰",
    "Bluff": "斷崖",
    "Circle": "之環",
    "Forge": "熔爐",
    "Sea": "大海",
    "Ocean": "海洋",
    "Bank": "銀行",
    "Jail": "監獄",
    "Prison": "監獄",
    "Hello": "你好",
    "Hi": "嗨",
    "Greetings": "問候",
    "Goodbye": "再見",
    "Bye": "再見",
    "Farewell": "告別",
    "Yes": "是",
    "No": "否",
    "Chaos": "混沌",
    "Destiny": "命運",
    "Galleon": "大帆船",
}

STRIP_PAREN_EN = re.compile(r"\s*\([A-Za-z0-9'\-\.\s/:+]+\)\s*$")


def load_taught_keywords() -> set[str]:
    nsfs = nsf_tool.load_all_source_nsfs()
    out = set()
    for raw in nsfs.values():
        pos = 0
        _, quote_count, name_ptr, _ = struct.unpack_from("<4sHII", raw, pos)
        pos += 14
        if name_ptr != 0:
            (nlen,) = struct.unpack_from("<H", raw, pos)
            pos += 2 + nlen
        for _ in range(quote_count):
            _, subq_ptr, _, entry_count, _ = struct.unpack_from("<BIIHB", raw, pos)
            pos += 12
            if subq_ptr != 0:
                subq_cnt = raw[pos]
                pos += 1
                for _ in range(subq_cnt):
                    (wlen,) = struct.unpack_from("<H", raw, pos)
                    pos += 2 + wlen * 2
            for _ in range(entry_count):
                kind, _, _, _, sub_cnt, _ = struct.unpack_from("<BiiiBI", raw, pos)
                pos += 18
                for _ in range(sub_cnt):
                    _, se_txt_ptr = struct.unpack_from("<iI", raw, pos)
                    pos += 8
                    if se_txt_ptr != 0:
                        (tlen,) = struct.unpack_from("<H", raw, pos)
                        pos += 2
                        txt = raw[pos : pos + tlen].decode("latin1", "ignore").strip("\x00").strip()
                        pos += tlen
                        if txt and kind in (25, 26, 27, 28, 31, 32, 33, 34):
                            out.add(txt)
    return out


def load_npc_names() -> set[str]:
    with DATA_SLF.open("rb") as f:
        hdr = f.read(532)
        n = struct.unpack_from("<i", hdr, 512)[0]
        f.seek(-n * 280, 2)
        npc_raw = None
        for _ in range(n):
            e = f.read(280)
            name = e[:256].split(b"\x00", 1)[0].decode("latin1", "ignore")
            off, ln, st = struct.unpack_from("<IIB", e, 256)
            if st == 0 and name.lower().endswith("npc.dbs"):
                f.seek(off)
                npc_raw = f.read(ln)
                break
    assert npc_raw is not None
    count = struct.unpack_from("<I", npc_raw, 0)[0]
    pos = 4
    names = set()
    for _ in range(count):
        rec = npc_raw[pos : pos + 0x309]
        pos += 0x309
        ver = struct.unpack_from("<H", rec, 0)[0]
        src_name = rec[4 : 4 + 0x50].decode("utf-16le", "ignore").split("\x00", 1)[0].strip()
        no_stock = rec[0x9D]
        if no_stock == 0 and ver > 1:
            ec = struct.unpack_from("<I", npc_raw, pos)[0]
            pos += 4 + ec * 6
        if src_name:
            names.add(src_name)
    return names


def main() -> None:
    kw_map: dict[str, str] = {}  # lower -> (orig_key, zh)
    orig_case: dict[str, str] = {}

    def add_entry(en: str, zh: str, overwrite: bool = False) -> None:
        en = en.strip()
        zh = zh.strip()
        if not en or not zh:
            return
        k = en.lower()
        if k in kw_map and not overwrite:
            return
        kw_map[k] = zh
        orig_case[k] = en

    # 1. Curated entries (highest priority)
    for en, zh in CURATED.items():
        add_entry(en, zh, overwrite=True)

    # 2. All 818 items from translations/dbs/items.json (fill any not already in CURATED)
    if ITEMS_JSON.exists():
        items_data = json.loads(ITEMS_JSON.read_text(encoding="utf-8"))
        entries = items_data.get("entries", items_data) if isinstance(items_data, dict) else items_data
        for e in entries:
            en = (e.get("en") or "").strip()
            zh = (e.get("zh") or "").strip()
            if not en or not zh or en.lower() == zh.lower():
                continue
            zh_clean = STRIP_PAREN_EN.sub("", zh).strip()
            if zh_clean:
                add_entry(en, zh_clean, overwrite=False)

    # 3. Verify 100% coverage of all 102 taught NSF keywords
    taught = load_taught_keywords()
    missing_taught = sorted(t for t in taught if t.lower() not in kw_map)
    if missing_taught:
        raise SystemExit(f"Missing taught keywords: {missing_taught}")

    # 4. Check NPC.DBS coverage (ignore internal non-dialogue placeholders like 'Play Day', 'Set Fact', 'TRYNFOUN')
    internal_npcs = {"Play Day", "Set Fact", "TRYNFOUN"}
    npcs = load_npc_names()
    missing_npcs = sorted(n for n in npcs if n not in internal_npcs and n.lower() not in kw_map)
    if missing_npcs:
        raise SystemExit(f"Missing NPC names: {missing_npcs}")

    # 5. Write JSON and runtime TSV
    ordered = [{"en": orig_case[k], "zh": kw_map[k]} for k in sorted(kw_map)]
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(
        json.dumps({"total": len(ordered), "entries": ordered}, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )

    OUT_TXT.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "# Wizardry 8 Traditional Chinese NPC Dialogue Keyword Display Table (UTF-8)",
        "# Format: English<TAB>Traditional Chinese",
        "# Underlying game logic, saves, and bottom input box remain pure English.",
    ]
    for item in ordered:
        en = item["en"].replace("\t", " ").replace("\r", "").replace("\n", "")
        zh = item["zh"].replace("\t", " ").replace("\r", "").replace("\n", "")
        lines.append(f"{en}\t{zh}")
    OUT_TXT.write_text("\n".join(lines) + "\n", encoding="utf-8")

    print(f"Built keyword dictionary: {len(ordered)} entries (102/102 taught NSF, {len(npcs) - len(internal_npcs)} NPCs + items + common topics)")
    print(f"  JSON -> {OUT_JSON}")
    print(f"  TXT  -> {OUT_TXT}")


if __name__ == "__main__":
    main()
