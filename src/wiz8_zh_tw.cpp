// Wizardry 8 Traditional Chinese text support. W8_STEAM uses the original OpenGL renderer.
// The default Fan-Patch 6735 build is loaded via cfagent1.28.dll proxy (forwards to cfagent1.28_orig.dll).
// Renders Unicode characters >= 0x0100 (excluding spell icons 0xFFF0-0xFFF4)
// via cached GDI bitmap glyphs matched to each SGP font's exact height and
// dynamic 16BPP palette color, while preserving native .sti glyphs for ASCII.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <unordered_map>
#include <string>
#include <vector>

// Original Steam Mac bundle (Wiz8.exe) and Fan-Patch 6735 have distinct layouts.
#ifdef W8_STEAM
#define W8_ADDR(fan, steam) steam
#else
#define W8_ADDR(fan, steam) fan
#endif

// ---------------------------------------------------------------------------
// SGP / Wizardry 8 (Fan-Patch 1.28 build 6735) exact memory layout
// ---------------------------------------------------------------------------
#pragma pack(push, 1)
struct SGPRect {
    int32_t iLeft;
    int32_t iTop;
    int32_t iRight;
    int32_t iBottom;
};

struct SGPPaletteEntry {
    uint8_t peRed;
    uint8_t peGreen;
    uint8_t peBlue;
    uint8_t peFlags;
};

struct ETRLEObject {
    uint32_t uiDataOffset;
    uint32_t uiDataLength;
    int16_t  sOffsetX;
    int16_t  sOffsetY;
    uint16_t usHeight;
    uint16_t usWidth;
};

struct SGPVObject {
    uint32_t         fFlags;          // +0x00
    uint32_t         uiSizePixData;   // +0x04
    SGPPaletteEntry* pPaletteEntry;   // +0x08
    uint32_t         TransparentColor;// +0x0C
    uint16_t*        p16BPPPalette;   // +0x10
    uint8_t*         pPixData;        // +0x14
    ETRLEObject*     pETRLEObject;    // +0x18
    void*            p16BPPObject;    // +0x1C
    uint16_t*        pShades[48];     // +0x20..+0xDF
    uint16_t*        pShadeCurrent;   // +0xE0
};

struct FontTranslationTable {
    uint16_t  usNumberOfSymbols;
    uint16_t  _pad;
    uint16_t* DynamicArrayOf16BitValues;
};

struct FontManager {
    uint16_t              usDefaultPixelDepth;
    uint16_t              _pad;
    FontTranslationTable* pTranslationTable;
};
#pragma pack(pop)

static_assert(offsetof(SGPVObject, pPixData) == 0x14, "pPixData offset");
static_assert(offsetof(SGPVObject, pETRLEObject) == 0x18, "pETRLEObject offset");
static_assert(offsetof(SGPVObject, pShadeCurrent) == 0xE0, "pShadeCurrent offset");
static_assert(offsetof(FontTranslationTable, DynamicArrayOf16BitValues) == 0x04, "DynamicArray offset");
static_assert(offsetof(FontManager, pTranslationTable) == 0x04, "pTranslationTable offset");

// Globals in Wiz8_v128.exe (build 6735)
static auto& gbPixelDepth     = *reinterpret_cast<uint8_t*>(0x005FF450);
static auto& FontDefault      = *reinterpret_cast<int32_t*>(0x005FF5F0);
static auto& FontDestBuffer   = *reinterpret_cast<uint32_t*>(0x005FF5F4);
static auto& FontDestRegion   = *reinterpret_cast<SGPRect*>(0x005FF600);
static auto& FontShadow16     = *reinterpret_cast<uint16_t*>(0x005FF610);
static auto& FontDestWrap     = *reinterpret_cast<uint8_t*>(W8_ADDR(0x0065123C, 0x00650E38));
static auto& FontForeground16 = *reinterpret_cast<uint16_t*>(W8_ADDR(0x0065123E, 0x00650E3A));
static auto& FontBackground16 = *reinterpret_cast<uint16_t*>(W8_ADDR(0x00651240, 0x00650E3C));
static auto& FontForeground8  = *reinterpret_cast<uint8_t*>(W8_ADDR(0x00651242, 0x00650E3E));
static auto& FontBackground8  = *reinterpret_cast<uint8_t*>(W8_ADDR(0x00651243, 0x00650E3F));
static auto* FontObjs         =  reinterpret_cast<SGPVObject**>(W8_ADDR(0x006EBAC0, 0x006EB6A0));
static auto& pFManager        = *reinterpret_cast<FontManager**>(W8_ADDR(0x006EBB24, 0x006EB704));

// Engine helper functions in Wiz8_v128.exe (build 6735)
using vswprintf_t    = int (__cdecl*)(wchar_t*, const wchar_t*, va_list);
using LockSurf_t     = uint8_t* (__cdecl*)(uint32_t, uint32_t*);
using UnlockSurf_t   = void (__cdecl*)(uint32_t);
using BltClipped_t   = uint8_t (__cdecl*)(SGPVObject*, int32_t, int32_t, int32_t, SGPRect*);
using Blt8Mono_t     = uint8_t (__cdecl*)(uint8_t*, uint32_t, SGPVObject*, int32_t, int32_t, uint16_t, SGPRect*, uint8_t, uint8_t);
using Blt8Trans_t    = uint8_t (__cdecl*)(uint16_t*, uint32_t, SGPVObject*, int32_t, int32_t, uint16_t, SGPRect*);
using Blt16Mono_t    = uint8_t (__cdecl*)(uint16_t*, uint32_t, SGPVObject*, int32_t, int32_t, uint16_t, SGPRect*, uint16_t, uint16_t, uint16_t);
using Blt16Trans_t   = uint8_t (__cdecl*)(uint16_t*, uint32_t, SGPVObject*, int32_t, int32_t, uint16_t, SGPRect*);
using Invalidate_t   = void (__cdecl*)(int32_t, int32_t, int32_t, int32_t, uint32_t);
using OpNew_t        = void* (__cdecl*)(size_t);
using OpDelete_t     = void (__cdecl*)(void*);
using Get16BPP_t     = uint16_t (__cdecl*)(uint32_t);
using FileRead_t     = uint8_t (__cdecl*)(int32_t, void*, uint32_t, uint32_t*);
using Malloc_t       = void* (__cdecl*)(size_t);
using Swprintf_t     = int (__cdecl*)(wchar_t*, const wchar_t*, ...);
using GetFontHeight_t = uint16_t (__cdecl*)(int32_t);
using SetFontShadow_t = void (__cdecl*)(uint8_t);
using DrawWrappedTextLine_t = uint8_t (__cdecl*)(
    wchar_t*, int32_t, int32_t, int32_t, int32_t, uint8_t, uint8_t, uint8_t, uint32_t);
using DialogTextEntryCtor_t = void* (__thiscall*)(
    void*, const wchar_t*, const wchar_t*, uint32_t, uint32_t,
    const SGPRect*, int32_t, uint8_t, uint32_t, uint8_t);
using TextBufferDtor_t = void (__thiscall*)(void*);
using AreaSelectEntry_t = uint8_t (__thiscall*)(void*, int32_t);
using AreaClearSelection_t = uint8_t (__thiscall*)(void*);
using AreaConfigure_t = void (__thiscall*)(void*, const SGPRect*, int32_t, uint32_t);

static inline vswprintf_t  GameVswprintf() { return *reinterpret_cast<vswprintf_t*>(0x005EB1F0); }
static inline Malloc_t     GameMalloc()    { return *reinterpret_cast<Malloc_t*>(0x005EB1A0); }
static auto& GameFont12Point1         = *reinterpret_cast<int32_t*>(W8_ADDR(0x00683A50, 0x00683648));
static auto GameFileRead              = reinterpret_cast<FileRead_t>(W8_ADDR(0x00404F50, 0x00404EA0));
static auto GameLockSurface           = reinterpret_cast<LockSurf_t>(W8_ADDR(0x00402C40, 0x00402B90));
static auto GameUnlockSurface         = reinterpret_cast<UnlockSurf_t>(W8_ADDR(0x00402CE0, 0x00402C30));
static auto GameSetFontShadow         = reinterpret_cast<SetFontShadow_t>(W8_ADDR(0x00406D40, 0x00406C90));
static auto GameGetFontHeight         = reinterpret_cast<GetFontHeight_t>(W8_ADDR(0x004072A0, 0x004071F0));
static auto GameGet16BPPColor         = reinterpret_cast<Get16BPP_t>(W8_ADDR(0x00410560, 0x004104B0));
static auto GameBltIsClipped          = reinterpret_cast<BltClipped_t>(W8_ADDR(0x00412160, 0x004120B0));
static auto GameBlt8Mono              = reinterpret_cast<Blt8Mono_t>(W8_ADDR(0x00410800, 0x00410750));
static auto GameBlt8Trans             = reinterpret_cast<Blt8Trans_t>(W8_ADDR(0x00410AA0, 0x004109F0));
static auto GameBlt16Mono             = reinterpret_cast<Blt16Mono_t>(W8_ADDR(0x00411240, 0x00411190));
static auto GameBlt16Trans            = reinterpret_cast<Blt16Trans_t>(W8_ADDR(0x00411E90, 0x00411DE0));
static auto GameInvalidate            = reinterpret_cast<Invalidate_t>(W8_ADDR(0x00422E30, 0x00422D50));
static auto GameW8TextBufferDtor      = reinterpret_cast<TextBufferDtor_t>(W8_ADDR(0x004F3560, 0x004F3480));
static auto GameDrawWrappedTextLine   = reinterpret_cast<DrawWrappedTextLine_t>(W8_ADDR(0x005D0630, 0x005D0590));
static auto GameDialogTextEntryCtor   = reinterpret_cast<DialogTextEntryCtor_t>(W8_ADDR(0x005D10F0, 0x005D1050));
static auto GameAreaConfigure         = reinterpret_cast<AreaConfigure_t>(W8_ADDR(0x005D16E0, 0x005D1640));
static auto GameAreaSelectEntry       = reinterpret_cast<AreaSelectEntry_t>(W8_ADDR(0x005D1F20, 0x005D1E80));
static auto GameAreaClearSelection    = reinterpret_cast<AreaClearSelection_t>(W8_ADDR(0x005D1F70, 0x005D1ED0));
static auto GameOpDelete              = reinterpret_cast<OpDelete_t>(W8_ADDR(0x005E1CB0, 0x005E1C10));
static auto GameOpNew                 = reinterpret_cast<OpNew_t>(W8_ADDR(0x005E1D80, 0x005E1CE0));

// Target addresses to hook in Wiz8_v128.exe (build 6735)
static constexpr uintptr_t ADDR_StringPixLengthArg           = W8_ADDR(0x00406F50, 0x00406EA0);
static constexpr uintptr_t ADDR_StringNPixLength             = W8_ADDR(0x00407040, 0x00406F90);
static constexpr uintptr_t ADDR_StringPixLength              = W8_ADDR(0x004070C0, 0x00407010);
static constexpr uintptr_t ADDR_mprintf                      = W8_ADDR(0x00407310, 0x00407260);
static constexpr uintptr_t ADDR_VarFindFontRightCoordinates  = W8_ADDR(0x004074D0, 0x00407420);
static constexpr uintptr_t ADDR_VarFindFontCenterCoordinates = W8_ADDR(0x004075E0, 0x00407530);
static constexpr uintptr_t ADDR_gprintf                      = W8_ADDR(0x00407700, 0x00407650);
static constexpr uintptr_t ADDR_gprintfDirty                 = W8_ADDR(0x00407880, 0x004077D0);
static constexpr uintptr_t ADDR_gprintf_buffer               = W8_ADDR(0x00407AC0, 0x00407A10);
static constexpr uintptr_t ADDR_mprintf_buffer               = W8_ADDR(0x00407C30, 0x00407B80);
static constexpr uintptr_t ADDR_W8TextBuffer_UpdateLayout    = W8_ADDR(0x004F3690, 0x004F35B0);
static constexpr uintptr_t ADDR_W8TextBuffer_CopyTextTo      = W8_ADDR(0x004F3A70, 0x004F3990);
static constexpr uintptr_t ADDR_ReadNpcSubquote              = W8_ADDR(0x0055A363, 0x0055A1E3);
static constexpr uintptr_t ADDR_ReadNpcSubquote_Ok           = W8_ADDR(0x0055A3CB, 0x0055A24B);
static constexpr uintptr_t ADDR_ReadNpcSubquote_Fail         = W8_ADDR(0x0055A2F8, 0x0055A178);
static constexpr uintptr_t ADDR_NpcCtrl_CallCfgCtor          = W8_ADDR(0x0055E0A2, 0x0055DF52);
static constexpr uintptr_t ADDR_NpcCtrl_CallCfgExpand        = W8_ADDR(0x0055E3AA, 0x0055E25A);
static constexpr uintptr_t ADDR_NpcCtrl_CallCfgCollapse      = W8_ADDR(0x0055E52C, 0x0055E3DC);
static constexpr uintptr_t ADDR_IAT_swprintf                 = 0x005EB188;
static constexpr uintptr_t ADDR_ShowNotice_WordBreak         = W8_ADDR(0x0058AF27, 0x0058AE17);
static constexpr uintptr_t ADDR_ShowNotice_BreakYes          = W8_ADDR(0x0058AF49, 0x0058AE39);
static constexpr uintptr_t ADDR_ShowNotice_BreakNo           = W8_ADDR(0x0058AF3E, 0x0058AE2E);
static constexpr uintptr_t ADDR_MeasureWrappedText           = W8_ADDR(0x005D00F0, 0x005D0050);
static constexpr uintptr_t ADDR_DrawWrappedText              = W8_ADDR(0x005D0810, 0x005D0770);
static constexpr uintptr_t ADDR_W8DialogTextEntry_Dtor       = W8_ADDR(0x005D10C0, 0x005D1020);
static constexpr uintptr_t ADDR_DialogTextArea_CallEntryCtor = W8_ADDR(0x005D1811, 0x005D1771);
static constexpr uintptr_t ADDR_DialogTextArea_ScrollDown    = W8_ADDR(0x005D1B80, 0x005D1AE0);
static constexpr uintptr_t ADDR_DialogTextArea_HitTestEntry  = W8_ADDR(0x005D1E70, 0x005D1DD0);
static constexpr uintptr_t ADDR_DialogTextArea_UpdateSelPt   = W8_ADDR(0x005D1FC0, 0x005D1F20);
static constexpr uintptr_t ADDR_SGPExit_CheckErrorMsg        = 0x00401890;
static constexpr uintptr_t ADDR_SGPExit_CheckErrorMsg_Resume = 0x00401895;
static constexpr uintptr_t ADDR_WndProc_CallQueueWheel       = 0x0040151B;
static constexpr uintptr_t ADDR_QueueEvent                   = W8_ADDR(0x00401FB0, 0x00401F90);
static constexpr uintptr_t ADDR_MouseHandler                 = W8_ADDR(0x00401C90, 0x00401C70);
static constexpr uintptr_t ADDR_IAT_GetCursorPos             = 0x005EB250;
static constexpr uintptr_t ADDR_IAT_SetCursorPos             = 0x005EB254;
static constexpr uintptr_t ADDR_gzErrorMsg                   = W8_ADDR(0x006509AC, 0x006505AC);
static constexpr uintptr_t ADDR_ghWindow                     = W8_ADDR(0x00659AD4, 0x006596CC);
static constexpr uintptr_t ADDR_g_fullscreen                 = W8_ADDR(0x00604039, 0x00603C39);
static constexpr uintptr_t ADDR_gfApplicationActive          = W8_ADDR(0x006F0A50, 0x006F0630);
static constexpr uintptr_t ADDR_fResizing                    = W8_ADDR(0x006511BE, 0x00650DBA);

// ---------------------------------------------------------------------------
// Config & Logging
// ---------------------------------------------------------------------------
static wchar_t g_fontFace[64]           = L"PMingLiU";
static wchar_t g_journalFace[64]        = L"PMingLiU";
static wchar_t g_fontFile[MAX_PATH]     = L"";
static wchar_t g_journalFontFile[MAX_PATH] = L"";
static int     g_minCjkPx               = 0; // 0 = auto (12 for Cubic 11, 11 for PMingLiU)
static uint32_t g_journalDoneRGB        = RGB(28, 18, 10);   // Deep espresso black ink
static uint32_t g_journalActiveRGB      = RGB(165, 18, 18);  // Crimson red ink for active quests
static bool    g_enableShadow           = true;
static bool    g_debugLog               = true;
static bool    g_diagTrace              = false;
static bool    g_fixExitBeep            = true;
static bool    g_fixMouseScale          = true;
static FILE*   g_logFile                = nullptr;
static HANDLE  g_hPrivateFontMain       = nullptr;
static HANDLE  g_hPrivateFontJournal    = nullptr;
static bool    g_loggedSelectedFace     = false;

static void LogMsg(const char* fmt, ...) {
    if (!g_debugLog) return;
    if (!g_logFile) {
        fopen_s(&g_logFile, "wiz8_zh_tw.log", "w");
    }
    if (!g_logFile) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_logFile, fmt, ap);
    va_end(ap);
    fprintf(g_logFile, "\n");
    fflush(g_logFile);
}

#ifdef W8_STEAM
#include "steam_gl.h"
#endif
static uint32_t ParseHexRGB(const wchar_t* hex, uint32_t fallback) {
    if (!hex || !hex[0]) return fallback;
    if (hex[0] == L'#') ++hex;
    unsigned int val = 0;
    if (swscanf_s(hex, L"%x", &val) == 1) {
        return RGB((val >> 16) & 0xFF, (val >> 8) & 0xFF, val & 0xFF);
    }
    return fallback;
}

static HANDLE LoadPrivateFontFromFile(HMODULE hMod, const wchar_t* relPath) {
    if (!relPath || !relPath[0]) return nullptr;
    std::vector<std::wstring> candidates;
    candidates.push_back(relPath);
    wchar_t modPath[MAX_PATH] = {};
    if (GetModuleFileNameW(hMod, modPath, MAX_PATH) > 0) {
        std::wstring dir(modPath);
        size_t sl = dir.find_last_of(L"\\/");
        if (sl != std::wstring::npos) {
            candidates.push_back(dir.substr(0, sl + 1) + relPath);
        }
    }

    FILE* fp = nullptr;
    std::wstring opened;
    for (const auto& p : candidates) {
        if (_wfopen_s(&fp, p.c_str(), L"rb") == 0 && fp) {
            opened = p;
            break;
        }
    }
    if (!fp) {
        LogMsg("WARNING: Private font file not found: %ls (falling back to system font)", relPath);
        return nullptr;
    }

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    std::vector<uint8_t> buf;
    if (sz > 0) {
        buf.resize(static_cast<size_t>(sz));
        size_t rd = fread(buf.data(), 1, buf.size(), fp);
        buf.resize(rd);
    }
    fclose(fp);
    if (buf.empty()) return nullptr;

    DWORD numFonts = 0;
    HANDLE h = AddFontMemResourceEx(buf.data(), static_cast<DWORD>(buf.size()), nullptr, &numFonts);
    if (h) {
        LogMsg("Loaded private font in memory: %ls (%zu bytes, %lu faces)", opened.c_str(), buf.size(), numFonts);
    } else {
        LogMsg("WARNING: AddFontMemResourceEx failed for %ls (err=%lu)", opened.c_str(), GetLastError());
    }
    return h;
}

static void LoadConfig(HMODULE hMod) {
    wchar_t iniPath[MAX_PATH] = {};
#ifdef W8_STEAM
    // The renderer loader sets the current directory to Dll.
    DWORD len = GetModuleFileNameW(hMod, iniPath, MAX_PATH);
    if (!len || len >= MAX_PATH) return;
    wchar_t* slash = wcsrchr(iniPath, L'\\');
    if (!slash) return;
    slash[1] = 0;
    if (wcscat_s(iniPath, MAX_PATH, L"wiz8_zh_tw.ini")) return;
    g_fixTileEdges = GetPrivateProfileIntW(L"OpenGL", L"FixTileEdges", 1, iniPath) != 0;
    g_anisotropy = GetPrivateProfileIntW(L"OpenGL", L"Anisotropy", 8, iniPath);
    char af[8] = {};
    DWORD afLen = GetEnvironmentVariableA("W8_AF", af, sizeof(af));
    if (afLen && afLen < sizeof(af)) {
        int value = atoi(af);
        if (value >= 1 && value <= 16) g_anisotropy = value;
    }
    HDText::enabled = GetPrivateProfileIntW(L"OpenGL", L"HDText", 0, iniPath) != 0;
    g_crispUI = GetPrivateProfileIntW(L"OpenGL", L"CrispUI", 0, iniPath) != 0;
#else
    GetFullPathNameW(L"wiz8_zh_tw.ini", MAX_PATH, iniPath, nullptr);
#endif
    GetPrivateProfileStringW(L"Font", L"FaceName", L"PMingLiU", g_fontFace, 64, iniPath);
    GetPrivateProfileStringW(L"Font", L"FontFile", L"", g_fontFile, MAX_PATH, iniPath);
    g_minCjkPx = static_cast<int>(GetPrivateProfileIntW(L"Font", L"MinPx", 0, iniPath));
    GetPrivateProfileStringW(L"Journal", L"FaceName", L"PMingLiU", g_journalFace, 64, iniPath);
    GetPrivateProfileStringW(L"Journal", L"FontFile", L"", g_journalFontFile, MAX_PATH, iniPath);
    wchar_t hexBuf[32] = {};
    GetPrivateProfileStringW(L"Journal", L"DoneColor", L"1C120A", hexBuf, 32, iniPath);
    g_journalDoneRGB = ParseHexRGB(hexBuf, RGB(28, 18, 10));
    GetPrivateProfileStringW(L"Journal", L"ActiveColor", L"A51212", hexBuf, 32, iniPath);
    g_journalActiveRGB = ParseHexRGB(hexBuf, RGB(165, 18, 18));
    g_enableShadow  = GetPrivateProfileIntW(L"Font", L"Shadow", 1, iniPath) != 0;
    g_debugLog      = GetPrivateProfileIntW(L"Debug", L"Log", 1, iniPath) != 0;
    g_diagTrace     = GetPrivateProfileIntW(L"Debug", L"DiagTrace", 0, iniPath) != 0;
    g_fixExitBeep   = GetPrivateProfileIntW(L"Fixes", L"SuppressExitErrorBeep", 1, iniPath) != 0;
    g_fixMouseScale = GetPrivateProfileIntW(L"Fixes", L"ScaleMouseCursor", 1, iniPath) != 0;

    if (g_fontFile[0]) {
        g_hPrivateFontMain = LoadPrivateFontFromFile(hMod, g_fontFile);
        if (!g_hPrivateFontMain) {
            wcscpy_s(g_fontFace, L"PMingLiU");
        }
    }
    if (g_journalFontFile[0]) {
        if (_wcsicmp(g_journalFontFile, g_fontFile) == 0 && g_hPrivateFontMain) {
            g_hPrivateFontJournal = g_hPrivateFontMain;
        } else {
            g_hPrivateFontJournal = LoadPrivateFontFromFile(hMod, g_journalFontFile);
            if (!g_hPrivateFontJournal) {
                wcscpy_s(g_journalFace, L"PMingLiU");
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Glyph Cache & GDI Rasterizer
// ---------------------------------------------------------------------------
struct CachedGlyph {
    int width;      // bitmap width
    int height;     // bitmap height
    int advance;    // horizontal advance in pixels
    int offsetY;    // vertical offset relative to y
    bool isAlpha;   // true = 0..255 grayscale alpha, false = 0/1 crisp bitmap
#ifdef W8_STEAM
    std::vector<uint8_t> hd;
#endif
    std::vector<uint8_t> bits;
};

static CRITICAL_SECTION g_cacheCS;
static HDC     g_memDC  = nullptr;
static HBITMAP g_dibBmp = nullptr;
static void*   g_dibBits = nullptr;
static constexpr int DIB_SIZE = 64;

static std::unordered_map<int, HFONT>       g_hfonts;
static std::unordered_map<uint32_t, CachedGlyph> g_glyphCache;

struct FontColorProfile {
    uint8_t fgIndex;
    uint8_t shadowIndex;
    bool    hasShadow;
    bool    isDarkInkFont;
    int     inkedMinY;
    int     inkedMaxY;
    int     inkedHeight;
};
static std::unordered_map<SGPVObject*, FontColorProfile> g_colorProfiles;

static inline bool IsCustomUnicodeChar(uint16_t ch) {
    // Keep ASCII/Latin-1 (<= 0xFF) and spell targeting icons (0xFFF0..0xFFF4) native .sti
    if (ch <= 0x00FF) return false;
    if (ch >= 0xFFF0 && ch <= 0xFFF4) return false;
    return true;
}

static inline int16_t GetNativeGlyphIndex(uint16_t siChar) {
    if (!pFManager || !pFManager->pTranslationTable) return 0;
    uint16_t count = pFManager->pTranslationTable->usNumberOfSymbols;
    uint16_t* tbl  = pFManager->pTranslationTable->DynamicArrayOf16BitValues;
    for (uint16_t i = 0; i < count; ++i) {
        if (tbl[i] == siChar) return static_cast<int16_t>(i);
    }
    return 0;
}

static inline int GetNativeCharWidth(SGPVObject* vobj, int16_t idx) {
    if (!vobj || !vobj->pETRLEObject) return 0;
    const ETRLEObject& e = vobj->pETRLEObject[idx];
    return static_cast<int>(e.usWidth) + static_cast<int>(e.sOffsetX);
}

static inline int GetNativeFontHeight(int32_t fontIdx) {
    if (fontIdx < 0 || fontIdx >= 25 || !FontObjs[fontIdx] || !FontObjs[fontIdx]->pETRLEObject) {
        return 12;
    }
    const ETRLEObject& e = FontObjs[fontIdx]->pETRLEObject[0];
    int h = static_cast<int>(e.usHeight) + static_cast<int>(e.sOffsetY);
    return (h > 4 && h < 48) ? h : 12;
}

// Inspect glyph 0 ('A') of an SGP font to determine its brightest foreground palette index
// AND its true inked vertical bounds (excluding transparent line-spacing padding like journal_font.sti)
static FontColorProfile AnalyzeFontPalette(SGPVObject* vobj) {
    auto it = g_colorProfiles.find(vobj);
    if (it != g_colorProfiles.end()) return it->second;

    FontColorProfile prof{ 1, 0, false, false, 0, 11, 12 };
    if (vobj && vobj->pPixData && vobj->pETRLEObject && vobj->pPaletteEntry) {
        uint32_t hist[256] = {};
        const ETRLEObject& e = vobj->pETRLEObject[0]; // 'A'
        const uint8_t* src = vobj->pPixData + e.uiDataOffset;
        const uint8_t* end = src + e.uiDataLength;
        int rows = 0;
        int minRow = 9999;
        int maxRow = -1;
        while (src < end && rows < e.usHeight) {
            uint8_t cl = *src++;
            if (cl == 0) {
                ++rows;
            } else if (cl & 0x80) {
                // transparent run
            } else {
                if (rows < minRow) minRow = rows;
                if (rows > maxRow) maxRow = rows;
                for (int k = 0; k < cl && src < end; ++k) {
                    hist[*src++]++;
                }
            }
        }
        if (maxRow >= minRow) {
            prof.inkedMinY   = minRow + e.sOffsetY;
            prof.inkedMaxY   = maxRow + e.sOffsetY;
            prof.inkedHeight = maxRow - minRow + 1;
        } else {
            prof.inkedMinY   = e.sOffsetY;
            prof.inkedMaxY   = e.sOffsetY + e.usHeight - 1;
            prof.inkedHeight = e.usHeight;
        }
        // Check max RGB brightness in glyph 'A' to distinguish light-on-dark UI fonts
        // from dark-ink-on-parchment fonts (like journal_font.sti, whose max channel is ~172 tan)
        int maxChan = 0;
        for (int i = 1; i < 256; ++i) {
            if (hist[i] == 0) continue;
            int r = vobj->pPaletteEntry[i].peRed;
            int g = vobj->pPaletteEntry[i].peGreen;
            int b = vobj->pPaletteEntry[i].peBlue;
            int m = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
            if (m > maxChan) maxChan = m;
        }

        // journal_font.sti is uniquely identified by canvas height 28 with inked height <= 14
        // (and max RGB <= 215, since its brightest pixel is parchment tan 202,165,108).
        bool isJournalFont = (e.usHeight == 28 && prof.inkedHeight <= 14) || (maxChan < 190);

        if (isJournalFont) {
            // Dark-ink font (e.g., Journal parchment): pick the darkest frequent ink index!
            prof.isDarkInkFont = true;
            int bestDarkIdx = 1;
            int bestDarkScore = -999999;
            for (int i = 1; i < 256; ++i) {
                if (hist[i] == 0) continue;
                int r = vobj->pPaletteEntry[i].peRed;
                int g = vobj->pPaletteEntry[i].peGreen;
                int b = vobj->pPaletteEntry[i].peBlue;
                int luma = r * 3 + g * 6 + b;
                // Prefer darkest pixels with highest frequency (e.g. index 102 dark espresso or 117 black)
                int score = (2550 - luma) + static_cast<int>(hist[i]) * 120;
                if (score > bestDarkScore) {
                    bestDarkScore = score;
                    bestDarkIdx = i;
                }
            }
            prof.fgIndex = static_cast<uint8_t>(bestDarkIdx);
            prof.hasShadow = false;
            LogMsg("Detected Journal dark-ink font: vobj=%p sh=%u inkedH=%d fgIdx=%u maxChan=%d",
                   vobj, e.usHeight, prof.inkedHeight, prof.fgIndex, maxChan);
        } else {
            // Standard light-on-dark UI font: pick the brightest foreground pixel
            int bestIdx = 1;
            int bestScore = -1;
            int darkIdx = 0;
            int darkLuma = 999999;
            for (int i = 1; i < 256; ++i) {
                if (hist[i] == 0) continue;
                int r = vobj->pPaletteEntry[i].peRed;
                int g = vobj->pPaletteEntry[i].peGreen;
                int b = vobj->pPaletteEntry[i].peBlue;
                int luma = r * 3 + g * 6 + b;
                int score = luma * 4 + static_cast<int>(hist[i]);
                if (score > bestScore) {
                    bestScore = score;
                    bestIdx = i;
                }
                if (luma < darkLuma && luma < 400) {
                    darkLuma = luma;
                    darkIdx = i;
                }
            }
            prof.fgIndex = static_cast<uint8_t>(bestIdx);
            if (darkIdx > 0 && darkIdx != bestIdx) {
                prof.shadowIndex = static_cast<uint8_t>(darkIdx);
                prof.hasShadow = true;
            }
        }
    }
    g_colorProfiles[vobj] = prof;
    return prof;
}

static void EnsureGdiInitialized() {
    if (g_memDC) return;
    g_memDC = CreateCompatibleDC(nullptr);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = DIB_SIZE;
    bmi.bmiHeader.biHeight      = -DIB_SIZE; // top-down
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    g_dibBmp = CreateDIBSection(g_memDC, &bmi, DIB_RGB_COLORS, &g_dibBits, nullptr, 0);
    SelectObject(g_memDC, g_dibBmp);
    SetBkMode(g_memDC, TRANSPARENT);
    SetTextColor(g_memDC, RGB(255, 255, 255));
}

struct FontRefMetrics {
    int refMinY;
    int refMaxY;
};
static std::unordered_map<int, FontRefMetrics> g_fontRefMetrics;

static inline bool IsCubicFontName(const wchar_t* face) {
    if (!face) return false;
    return (wcsstr(face, L"Cubic") != nullptr) || (wcsstr(face, L"cubic") != nullptr) ||
           (wcsstr(face, L"俐方體") != nullptr);
}

static bool IsNotoTC(const wchar_t* face) {
    return !_wcsicmp(face, L"Noto Sans TC") || !_wcsicmp(face, L"Noto Sans TC Regular");
}

static inline int GetMinPxForFace(const wchar_t* face) {
    if (g_minCjkPx >= 10 && g_minCjkPx <= 16) return g_minCjkPx;
    // Cubic 11 maps 1:1 to its native 11x11 pixel grid at CreateFontW(-12, ...)
    if (IsCubicFontName(face)) return 12;
    return 11;
}

static inline int GetTargetCjkPx(int32_t fontIdx, int nativeH, const FontColorProfile& prof) {
    int minPx = GetMinPxForFace(g_fontFace);
    if (fontIdx == 16) return minPx;
    int baseH = (prof.inkedHeight > 4 && prof.inkedHeight <= nativeH) ? prof.inkedHeight : nativeH;
    int px = (baseH <= 10) ? minPx : (baseH + 1);
    if (px < minPx) px = minPx;
    if (px > 22) px = 22;
    return px;
}

static HFONT GetOrCreateHFont(int px, bool isJournal, bool forceFallback = false) {
    if (px < 8) px = 8;
    if (px > 28) px = 28;
    int key = px | (isJournal ? 0x1000 : 0) | (forceFallback ? 0x2000 : 0);
    auto it = g_hfonts.find(key);
    if (it != g_hfonts.end()) return it->second;

    const wchar_t* face = forceFallback ? L"PMingLiU" : (isJournal ? g_journalFace : g_fontFace);
    bool isPixelCustom = !forceFallback && IsCubicFontName(face);
    DWORD charset = forceFallback ? CHINESEBIG5_CHARSET : DEFAULT_CHARSET;
    bool noto = IsNotoTC(face);
    // Wine indexes the bundled OTF by its legacy family (name ID 1).
    if (noto) face = L"Noto Sans TC Regular";
    int weight = (!noto && !isJournal && !isPixelCustom && px >= 16) ? FW_BOLD : FW_NORMAL;

    HFONT hf = CreateFontW(
        -px, 0, 0, 0,
        weight,
        FALSE, FALSE, FALSE,
        charset,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        noto ? ANTIALIASED_QUALITY : NONANTIALIASED_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE,
        face
    );
    g_hfonts[key] = hf;
    return hf;
}

static FontRefMetrics GetFontRefBox(int px, bool isJournal, bool forceFallback, HFONT hf) {
    int key = px | (isJournal ? 0x1000 : 0) | (forceFallback ? 0x2000 : 0);
    auto it = g_fontRefMetrics.find(key);
    if (it != g_fontRefMetrics.end()) return it->second;

    HGDIOBJ oldFont = SelectObject(g_memDC, hf);
    if (!g_loggedSelectedFace && !forceFallback && !isJournal) {
        g_loggedSelectedFace = true;
        wchar_t actualFace[64] = {};
        GetTextFaceW(g_memDC, 64, actualFace);
        LogMsg("Active CJK GDI face: requested=%ls actual=%ls px=%d", g_fontFace, actualFace, px);
    }

    wchar_t refCh = L'國';
    std::memset(g_dibBits, 0, DIB_SIZE * DIB_SIZE * 4);
    SIZE sz = {};
    GetTextExtentPoint32W(g_memDC, &refCh, 1, &sz);
    TextOutW(g_memDC, 0, 0, &refCh, 1);
    GdiFlush();
    SelectObject(g_memDC, oldFont);

    int w = (sz.cx > 0 && sz.cx <= DIB_SIZE) ? sz.cx : px;
    int h = (sz.cy > 0 && sz.cy <= DIB_SIZE) ? sz.cy : px;
    const uint32_t* pixels = static_cast<const uint32_t*>(g_dibBits);
    int minY = h, maxY = -1;
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            if ((pixels[row * DIB_SIZE + col] & 0x00FFFFFF) != 0) {
                if (row < minY) minY = row;
                if (row > maxY) maxY = row;
            }
        }
    }
    FontRefMetrics m;
    if (maxY >= minY) {
        m.refMinY = minY;
        m.refMaxY = maxY;
    } else {
        m.refMinY = 0;
        m.refMaxY = (h >= 2) ? (h - 2) : 0;
    }
    g_fontRefMetrics[key] = m;
    return m;
}

static const CachedGlyph& GetCachedGlyph(int32_t fontIdx, int fontHeight, const FontColorProfile& prof, wchar_t ch) {
    bool isJournal = prof.isDarkInkFont;
    const wchar_t* activeFace = isJournal ? g_journalFace : g_fontFace;
    int px = isJournal ? 12 : GetTargetCjkPx(fontIdx, fontHeight, prof);

    uint32_t key = (static_cast<uint32_t>((fontIdx & 0x7F) | (isJournal ? 0x80 : 0)) << 16) | static_cast<uint16_t>(ch);
    auto it = g_glyphCache.find(key);
    if (it != g_glyphCache.end()) return it->second;

    EnsureGdiInitialized();
    bool useFallback = false;
    HFONT hf = GetOrCreateHFont(px, isJournal, false);
    HGDIOBJ oldFont = SelectObject(g_memDC, hf);

    // Per-glyph fallback to PMingLiU if a custom font (e.g. Cubic 11) lacks this character
    if (_wcsicmp(activeFace, L"PMingLiU") != 0 && _wcsicmp(activeFace, L"MingLiU") != 0) {
        WORD gid = 0xFFFF;
        if (GetGlyphIndicesW(g_memDC, &ch, 1, &gid, GGI_MARK_NONEXISTING_GLYPHS) == 1 &&
            (gid == 0 || gid == 0xFFFF)) {
            useFallback = true;
            SelectObject(g_memDC, oldFont);
            hf = GetOrCreateHFont(isJournal ? 12 : ((px <= 12) ? 11 : px), isJournal, true);
            oldFont = SelectObject(g_memDC, hf);
        }
    }

    std::memset(g_dibBits, 0, DIB_SIZE * DIB_SIZE * 4);
    SIZE sz = {};
    GetTextExtentPoint32W(g_memDC, &ch, 1, &sz);
    TextOutW(g_memDC, 0, 0, &ch, 1);
    GdiFlush();
    SelectObject(g_memDC, oldFont);

    int w = sz.cx;
    int h = sz.cy;
    if (w < 1) w = px;
    if (w > DIB_SIZE) w = DIB_SIZE;
    if (h < 1) h = px;
    if (h > DIB_SIZE) h = DIB_SIZE;

    CachedGlyph g;
    g.width   = w;
    g.height  = h;
    g.isAlpha = !useFallback && IsNotoTC(activeFace);
    g.bits.resize(w * h);

    const uint32_t* pixels = static_cast<const uint32_t*>(g_dibBits);
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            uint32_t p = pixels[row * DIB_SIZE + col];
            int coverage = p & 255;
            // Preserve antialiasing but increase contrast before UI magnification.
            if (g.isAlpha && px <= 13) {
                coverage = (coverage - 32) * 3 / 2;
                if (coverage < 0) coverage = 0;
                if (coverage > 255) coverage = 255;
            }
            g.bits[row * w + col] = g.isAlpha ? uint8_t(coverage) : ((p & 0x00FFFFFF) != 0);
        }
    }

    // Measure actual inked vertical box of this font (via '國') so ANY font
    // (PMingLiU 0..9, Cubic 11 1..11, etc.) aligns cleanly with native English baselines.
    int refPx = useFallback ? (isJournal ? 12 : ((px <= 12) ? 11 : px)) : px;
    FontRefMetrics ref = GetFontRefBox(refPx, isJournal, useFallback, hf);
    int refH = ref.refMaxY - ref.refMinY + 1;
    int refMid = (ref.refMinY + ref.refMaxY) / 2;
    int inkedMid = (prof.inkedMinY + prof.inkedMaxY) / 2;
    int offY = inkedMid - refMid;
    if (offY + ref.refMaxY > prof.inkedMaxY && prof.inkedMaxY >= (refH - 1)) {
        offY = prof.inkedMaxY - ref.refMaxY;
    }
    if (offY + ref.refMinY < 0) {
        offY = -ref.refMinY;
    }
    g.offsetY = offY;

    // Compact horizontal advance: Cubic 11 at px=12 has 1px blank left & right (sz.cx=13),
    // so w-1=12 gives a clean 1px inter-character gap; PMingLiU uses w (or w+1 for >=13px titles).
    if (!useFallback && IsCubicFontName(activeFace) && px == 12 && w == 13) {
        g.advance = 12;
    } else {
        g.advance = (!isJournal && px >= 13) ? (w + 1) : w;
    }

#ifdef W8_STEAM
    if (HDText::enabled && g.isAlpha && px <= 14) {
        HFONT large = GetOrCreateHFont(px*2, isJournal, false);
        auto box = GetFontRefBox(px*2, isJournal, false, large);
        oldFont = SelectObject(g_memDC, large);
        std::memset(g_dibBits, 0, DIB_SIZE * DIB_SIZE * 4);
        TextOutW(g_memDC, 0, 0, &ch, 1);
        GdiFlush();
        SelectObject(g_memDC, oldFont);
        g.hd.resize(w*h*4);
        int rows = fontHeight <= px ? 2*fontHeight-3 : 2*px;
        if (rows < 16) rows = 16;
        int start = 2*(inkedMid-offY)+1-rows/2;
        if (start < -2*offY) start = -2*offY;
        int span = box.refMaxY-box.refMinY+1;
        for (int r=0; r<rows; ++r) {
            int first = r*span, end = first+span;
            if (start+r < 0 || start+r >= 2*h) continue;
            for (int c=0; c<2*w && c<DIB_SIZE; ++c) {
                int sum = 0;
                for (int t=first; t<end; ) {
                    int next = (t/rows+1)*rows;
                    if (next>end) next=end;
                    sum += (next-t)*(pixels[(box.refMinY+t/rows)*DIB_SIZE+c]&255);
                    t=next;
                }
                int a = (sum+span/2)/span;
                a = (a-20)*5/4;
                if (a<0) a=0;
                if (a>255) a=255;
                g.hd[(start+r)*2*w+c] = uint8_t(a);
            }
        }
    }
#endif
    auto res = g_glyphCache.emplace(key, std::move(g));
    return res.first->second;
}

struct PixelFormat16 {
    bool initialized;
    bool is565;
    uint16_t alphaMask;
};
static PixelFormat16 g_pf16 = { false, false, 0 };

static inline void EnsurePixelFormat16() {
    if (g_pf16.initialized) return;
    uint16_t pureGreen = GameGet16BPPColor(RGB(0, 255, 0));
    uint16_t pureWhite = GameGet16BPPColor(RGB(255, 255, 255));
    g_pf16.is565     = ((pureGreen & 0x07E0) == 0x07E0);
    g_pf16.alphaMask = g_pf16.is565 ? 0 : (pureWhite & 0x8000);
    g_pf16.initialized = true;
}

static inline uint16_t BlendPixel16(uint16_t dst, uint16_t fg, uint8_t alpha) {
    if (alpha >= 250) return fg;
    if (alpha == 0) return dst;
    EnsurePixelFormat16();
    uint32_t a = alpha;
    uint32_t inv = 255 - a;
    if (g_pf16.is565) {
        uint32_t dR = (dst >> 11) & 31, dG = (dst >> 5) & 63, dB = dst & 31;
        uint32_t fR = (fg  >> 11) & 31, fG = (fg  >> 5) & 63, fB = fg  & 31;
        uint32_t oR = (dR * inv + fR * a + 127) / 255;
        uint32_t oG = (dG * inv + fG * a + 127) / 255;
        uint32_t oB = (dB * inv + fB * a + 127) / 255;
        return static_cast<uint16_t>((oR << 11) | (oG << 5) | oB);
    } else {
        uint32_t dR = (dst >> 10) & 31, dG = (dst >> 5) & 31, dB = dst & 31;
        uint32_t fR = (fg  >> 10) & 31, fG = (fg  >> 5) & 31, fB = fg  & 31;
        uint32_t oR = (dR * inv + fR * a + 127) / 255;
        uint32_t oG = (dG * inv + fG * a + 127) / 255;
        uint32_t oB = (dB * inv + fB * a + 127) / 255;
        return static_cast<uint16_t>(g_pf16.alphaMask | (oR << 10) | (oG << 5) | oB);
    }
}

static void BlitGlyph16(
    uint16_t* pDestBuf, uint32_t pitchBytes,
    int32_t x, int32_t y,
    const CachedGlyph& g,
    const SGPRect* clip,
    uint16_t fgColor, uint16_t shadowColor, bool drawShadow)
{
    if (!pDestBuf || pitchBytes == 0) return;
    int32_t cL = clip ? clip->iLeft   : 0;
    int32_t cT = clip ? clip->iTop    : 0;
    int32_t cR = clip ? clip->iRight  : 640;
    int32_t cB = clip ? clip->iBottom : 480;

    int32_t baseY = y + g.offsetY;

#ifdef W8_STEAM
    bool hd = !g.hd.empty() && pitchBytes == 1280;
    if (hd) {
        EnsurePixelFormat16();
        HDText::rgb565 = g_pf16.is565;
        for (int r=0; r<g.height; ++r) {
            int dy = baseY+r;
            if (dy<cT || dy>=cB || dy<0 || dy>=480) continue;
            for (int c=0; c<g.width; ++c) {
                int dx=x+c;
                if (dx<cL || dx>=cR || dx<0 || dx>=640) continue;
                auto& p = HDText::screen[dy][dx];
                uint16_t bg = pDestBuf[dy*640+dx];
                // Adjacent lines may share the old low-resolution ink box.
                bool overlap = p.valid && p.expected == bg;
                p.valid = overlap || g.bits[r*g.width+c] != 0;
                if (r && c && drawShadow && g_enableShadow && g.bits[(r-1)*g.width+c-1]) p.valid=true;
                for (int i=0;i<4;++i) {
                    int u=2*c+i%2, v=2*r+i/2;
                    int index=v*2*g.width+u;
                    uint16_t base=overlap ? p.samples[i] : bg;
                    if (drawShadow && g_enableShadow && u && v) {
                        int a=g.hd[index-2*g.width-1]/2;
                        if (a) p.valid=true;
                        base=BlendPixel16(base,shadowColor,a);
                    }
                    if (g.hd[index]) p.valid=true;
                    p.samples[i]=BlendPixel16(base,fgColor,g.hd[index]);
                }
            }
        }
    }
#endif
    // Pass 1: optional 1px drop shadow (+1, +1)
    if (drawShadow && g_enableShadow) {
        for (int row = 0; row < g.height; ++row) {
            int32_t dy = baseY + row + 1;
            if (dy < cT || dy >= cB) continue;
            uint16_t* dstRow = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(pDestBuf) + dy * pitchBytes);
            const uint8_t* srcRow = &g.bits[row * g.width];
            for (int col = 0; col < g.width; ++col) {
                if (!srcRow[col]) continue;
                int32_t dx = x + col + 1;
                if (dx >= cL && dx < cR) {
                    dstRow[dx] = g.isAlpha ? BlendPixel16(dstRow[dx], shadowColor, srcRow[col]) : shadowColor;
                }
            }
        }
    }

    // Pass 2: foreground pixels
    for (int row = 0; row < g.height; ++row) {
        int32_t dy = baseY + row;
        if (dy < cT || dy >= cB) continue;
        uint16_t* dstRow = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(pDestBuf) + dy * pitchBytes);
        const uint8_t* srcRow = &g.bits[row * g.width];
        for (int col = 0; col < g.width; ++col) {
            if (!srcRow[col]) continue;
            int32_t dx = x + col;
            if (dx >= cL && dx < cR) {
                dstRow[dx] = g.isAlpha ? BlendPixel16(dstRow[dx], fgColor, srcRow[col]) : fgColor;
            }
        }
    }
#ifdef W8_STEAM
    if (hd) {
        for (int r=0;r<g.height;++r) {
            int dy=baseY+r;
            if (dy<cT || dy>=cB || dy<0 || dy>=480) continue;
            for (int c=0;c<g.width;++c) {
                int dx=x+c;
                if (dx>=cL && dx<cR && dx>=0 && dx<640)
                    HDText::screen[dy][dx].expected=pDestBuf[dy*640+dx];
            }
        }
    }
#endif
}

// ---------------------------------------------------------------------------
// Hooked SGP Font Functions
// ---------------------------------------------------------------------------
static int16_t MeasureStringN(const wchar_t* str, uint32_t maxCount, int32_t useFont) {
    if (!str || useFont < 0 || useFont >= 25 || !FontObjs[useFont]) return 0;
    SGPVObject* vobj = FontObjs[useFont];
    int fontH = GetNativeFontHeight(useFont);
    FontColorProfile prof = AnalyzeFontPalette(vobj);
    uint32_t total = 0;
    uint32_t count = 0;

    EnterCriticalSection(&g_cacheCS);
    while (*str != L'\0' && count < maxCount) {
        uint16_t ch = static_cast<uint16_t>(*str++);
        if (prof.isDarkInkFont || IsCustomUnicodeChar(ch)) {
            total += GetCachedGlyph(useFont, fontH, prof, ch).advance;
        } else {
            int16_t idx = GetNativeGlyphIndex(ch);
            total += GetNativeCharWidth(vobj, idx);
        }
        ++count;
    }
    LeaveCriticalSection(&g_cacheCS);
    return static_cast<int16_t>(total);
}

static int16_t __cdecl Hook_StringPixLength(wchar_t* str, int32_t useFont) {
    return MeasureStringN(str, 0xFFFFFFFFu, useFont);
}

static int16_t __cdecl Hook_StringNPixLength(wchar_t* str, uint32_t maxCount, int32_t useFont) {
    return MeasureStringN(str, maxCount, useFont);
}

static int16_t __cdecl Hook_StringPixLengthArg(int32_t useFont, uint32_t charCount, wchar_t* fmt, ...) {
    if (!fmt) return 0;
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);
    return MeasureStringN(buf, charCount, useFont);
}

static void __cdecl Hook_VarFindFontRightCoordinates(
    int16_t sLeft, int16_t sTop, int16_t sWidth, int16_t sHeight,
    int32_t iFontIndex, int16_t* psNewX, int16_t* psNewY, wchar_t* fmt, ...)
{
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);
    int16_t pixLen = MeasureStringN(buf, 0xFFFFFFFFu, iFontIndex);
    int16_t fontH  = static_cast<int16_t>(GetNativeFontHeight(iFontIndex));
    *psNewX = static_cast<int16_t>((sWidth - pixLen) + sLeft);
    *psNewY = static_cast<int16_t>(((sHeight - fontH) / 2) + sTop);
}

static void __cdecl Hook_VarFindFontCenterCoordinates(
    int16_t sLeft, int16_t sTop, int16_t sWidth, int16_t sHeight,
    int32_t iFontIndex, int16_t* psNewX, int16_t* psNewY, wchar_t* fmt, ...)
{
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);
    int16_t pixLen = MeasureStringN(buf, 0xFFFFFFFFu, iFontIndex);
    int16_t fontH  = static_cast<int16_t>(GetNativeFontHeight(iFontIndex));
    *psNewX = static_cast<int16_t>(((sWidth - pixLen + 1) / 2) + sLeft);
    *psNewY = static_cast<int16_t>(((sHeight - fontH) / 2) + sTop);
}

static inline bool IsLightColor16(uint16_t c) {
    EnsurePixelFormat16();
    if (g_pf16.is565) {
        int r = (c >> 11) & 31;
        int g = (c >> 5) & 63;
        int b = c & 31;
        return (r * 3 + (g >> 1) * 6 + b) > 160;
    } else {
        int r = (c >> 10) & 31;
        int g = (c >> 5) & 31;
        int b = c & 31;
        return (r * 3 + g * 6 + b) > 160;
    }
}

static void RenderStringToBuffer(
    uint8_t* pDestBuf, uint32_t pitchBytes,
    int32_t fontIdx, int32_t x, int32_t y,
    const wchar_t* str, bool isMono)
{
    if (!pDestBuf || !str || fontIdx < 0 || fontIdx >= 25 || !FontObjs[fontIdx]) return;
    SGPVObject* vobj = FontObjs[fontIdx];
    int fontH = GetNativeFontHeight(fontIdx);
    FontColorProfile prof = AnalyzeFontPalette(vobj);
    int targetPx = prof.isDarkInkFont ? 13 : GetTargetCjkPx(fontIdx, fontH, prof);
    int32_t destx = x;
    int32_t desty = y;

    // Resolve 16BPP color for CJK / Journal glyphs
    uint16_t fg16 = 0xFFFF;
    uint16_t sh16 = 0x0001;
    bool drawShadow = true;

    if (isMono) {
        fg16 = FontForeground16;
        sh16 = (FontShadow16 != 0) ? FontShadow16 : 0x0001;
        drawShadow = (FontShadow16 != 0) && IsLightColor16(fg16);
    } else {
        uint16_t* pal16 = vobj->pShadeCurrent ? vobj->pShadeCurrent : vobj->p16BPPPalette;
        if (pal16) {
            fg16 = pal16[prof.fgIndex];
            if (fg16 == 0) {
                fg16 = prof.isDarkInkFont ? 0x0001 : 0xFFFF;
            }
            if (prof.hasShadow) {
                sh16 = pal16[prof.shadowIndex];
            }
        }
        if (prof.isDarkInkFont) {
            // High-contrast Journal parchment colors:
            //   Completed / Headers (originally dark) -> Deep espresso ink (DoneColor)
            //   Active / Unfinished (originally hard-to-read white) -> Crimson red ink (ActiveColor)
            bool isActiveQuest = IsLightColor16(fg16);
            fg16 = GameGet16BPPColor(isActiveQuest ? g_journalActiveRGB : g_journalDoneRGB);
            drawShadow = false;
        } else {
            drawShadow = IsLightColor16(fg16);
        }
    }

    // Special compact 2-line auto-wrap for tall single-line cells (e.g. Journal rows: 30px tall)
    bool autoTwoLineWrap = false;
    int32_t lineStepY = fontH;
    int32_t wrapRight = FontDestRegion.iRight - 2;
    if (!FontDestWrap && fontH >= 24 && targetPx <= 15) {
        int32_t clipH = FontDestRegion.iBottom - FontDestRegion.iTop;
        if (clipH >= 28) {
            int16_t fullW = MeasureStringN(str, 0xFFFFFFFFu, fontIdx);
            if (x + fullW > wrapRight) {
                autoTwoLineWrap = true;
                lineStepY = 14;
                desty = FontDestRegion.iTop - (prof.inkedMinY > 2 ? (prof.inkedMinY - 2) : 0);
            }
        }
    }

    EnterCriticalSection(&g_cacheCS);
    while (*str != L'\0') {
        uint16_t ch = static_cast<uint16_t>(*str++);
        if (prof.isDarkInkFont || IsCustomUnicodeChar(ch)) {
            static bool s_loggedFirst = false;
            if (!s_loggedFirst) {
                s_loggedFirst = true;
                LogMsg("First CJK render: U+%04X font=%d h=%d inkedH=%d px=%d bpp=%u pitch=%u fg16=0x%04X mono=%d",
                       ch, fontIdx, fontH, prof.inkedHeight, targetPx, gbPixelDepth, pitchBytes, fg16, isMono ? 1 : 0);
            }
            // In autoTwoLineWrap, wrap BEFORE an ASCII word if the whole word won't fit
            if (autoTwoLineWrap && !IsCustomUnicodeChar(ch) && ch != L' ' && destx > x) {
                const wchar_t* wp = str - 1;
                int wordW = 0;
                while (*wp && *wp != L' ' && !IsCustomUnicodeChar(static_cast<uint16_t>(*wp))) {
                    wordW += GetCachedGlyph(fontIdx, fontH, prof, *wp).advance;
                    ++wp;
                }
                if (destx + wordW > wrapRight && (x + wordW <= wrapRight)) {
                    destx = x;
                    desty += lineStepY;
                }
            }
            const CachedGlyph& g = GetCachedGlyph(fontIdx, fontH, prof, ch);
#ifdef W8_STEAM
            static bool firstHan = true;
            if (firstHan && ch >= 0x4e00 && ch <= 0x9fff) {
                firstHan = false;
                int ink = 0;
                for (auto pixel : g.bits) if (pixel) ++ink;
                LogMsg("First Han glyph U+%04X, advance=%d ink=%d", ch, g.advance, ink);
            }
#endif
            if ((FontDestWrap || autoTwoLineWrap) && (destx + g.width > wrapRight)) {
                destx = x;
                desty += lineStepY;
                if (ch == L' ') continue;
            }
            if (gbPixelDepth != 8) {
                bool glyphShadow = drawShadow && (targetPx >= 10);
                BlitGlyph16(reinterpret_cast<uint16_t*>(pDestBuf), pitchBytes,
                            destx, desty, g, &FontDestRegion, fg16, sh16, glyphShadow);
            }
            destx += g.advance;
        } else {
            // In autoTwoLineWrap, wrap BEFORE an English word (e.g. "(Mt." or "Gigas") if the whole word won't fit
            if (autoTwoLineWrap && ch != L' ' && destx > x) {
                // Measure contiguous ASCII word starting at (str - 1)
                const wchar_t* wp = str - 1;
                int wordW = 0;
                while (*wp && *wp != L' ' && !IsCustomUnicodeChar(static_cast<uint16_t>(*wp))) {
                    wordW += GetNativeCharWidth(vobj, GetNativeGlyphIndex(static_cast<uint16_t>(*wp)));
                    ++wp;
                }
                if (destx + wordW > wrapRight && (x + wordW <= wrapRight)) {
                    destx = x;
                    desty += lineStepY;
                }
            }
            int16_t idx = GetNativeGlyphIndex(ch);
            int charW = GetNativeCharWidth(vobj, idx);
            if (autoTwoLineWrap && (destx + charW > wrapRight)) {
                destx = x;
                desty += lineStepY;
                if (ch == L' ') continue;
            } else if (FontDestWrap && GameBltIsClipped(vobj, destx, desty, idx, &FontDestRegion)) {
                destx = x;
                const ETRLEObject& e = vobj->pETRLEObject[idx];
                desty += static_cast<int32_t>(e.usHeight) + static_cast<int32_t>(e.sOffsetY);
            }
            if (isMono) {
                if (gbPixelDepth == 8) {
                    GameBlt8Mono(pDestBuf, pitchBytes, vobj, destx, desty, idx, &FontDestRegion,
                                 FontForeground8, FontBackground8);
                } else {
                    GameBlt16Mono(reinterpret_cast<uint16_t*>(pDestBuf), pitchBytes, vobj,
                                  destx, desty, idx, &FontDestRegion,
                                  FontForeground16, FontBackground16, FontShadow16);
                }
            } else {
                if (gbPixelDepth == 8) {
                    GameBlt8Trans(reinterpret_cast<uint16_t*>(pDestBuf), pitchBytes, vobj,
                                  destx, desty, idx, &FontDestRegion);
                } else {
                    GameBlt16Trans(reinterpret_cast<uint16_t*>(pDestBuf), pitchBytes, vobj,
                                   destx, desty, idx, &FontDestRegion);
                }
            }
            destx += charW;
        }
    }
    LeaveCriticalSection(&g_cacheCS);
}

static uint32_t __cdecl Hook_mprintf(int32_t x, int32_t y, wchar_t* fmt, ...) {
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);

    uint32_t pitch = 0;
    uint8_t* pDest = GameLockSurface(FontDestBuffer, &pitch);
    RenderStringToBuffer(pDest, pitch, FontDefault, x, y, buf, true);
    GameUnlockSurface(FontDestBuffer);
    return 0;
}

static uint32_t __cdecl Hook_gprintf(int32_t x, int32_t y, wchar_t* fmt, ...) {
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);

    uint32_t pitch = 0;
    uint8_t* pDest = GameLockSurface(FontDestBuffer, &pitch);
    RenderStringToBuffer(pDest, pitch, FontDefault, x, y, buf, false);
    GameUnlockSurface(FontDestBuffer);
    return 0;
}

static uint32_t __cdecl Hook_gprintfDirty(int32_t x, int32_t y, wchar_t* fmt, ...) {
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);

    uint32_t pitch = 0;
    uint8_t* pDest = GameLockSurface(FontDestBuffer, &pitch);
    RenderStringToBuffer(pDest, pitch, FontDefault, x, y, buf, false);
    GameUnlockSurface(FontDestBuffer);

    int16_t w = MeasureStringN(buf, 0xFFFFFFFFu, FontDefault);
    int32_t h = GetNativeFontHeight(FontDefault);
    GameInvalidate(x, y, x + w, y + h, 1);
    return 0;
}

static uint32_t __cdecl Hook_gprintf_buffer(
    uint8_t* pDestBuf, uint32_t pitchBytes, uint32_t fontType,
    int32_t x, int32_t y, wchar_t* fmt, ...)
{
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);

    RenderStringToBuffer(pDestBuf, pitchBytes, static_cast<int32_t>(fontType), x, y, buf, false);
    return 0;
}

static uint32_t __cdecl Hook_mprintf_buffer(
    uint8_t* pDestBuf, uint32_t pitchBytes, uint32_t fontType,
    int32_t x, int32_t y, wchar_t* fmt, ...)
{
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    GameVswprintf()(buf, fmt, ap);
    va_end(ap);

    RenderStringToBuffer(pDestBuf, pitchBytes, static_cast<int32_t>(fontType), x, y, buf, true);
    return 0;
}

// ---------------------------------------------------------------------------
// CJK Line-Wrapping Hooks (W8TextBuffer::UpdateLayout & ShowNotice)
// ---------------------------------------------------------------------------
static inline bool IsCjkBreakable(uint16_t ch) {
    return (ch >= 0x2E80 && ch <= 0x9FFF) ||
           (ch >= 0xF900 && ch <= 0xFAFF) ||
           (ch >= 0xFF00 && ch <= 0xFFEF);
}

static inline bool IsNoLineStartPunct(uint16_t ch) {
    switch (ch) {
        case L'，': case L'。': case L'！': case L'？': case L'、':
        case L'：': case L'；': case L'）': case L'」': case L'』':
        case L'】': case L'》': case L'〉': case L'．': case L'…':
        case L'—': case L'～':
        case L',': case L'.': case L'!': case L'?': case L':':
        case L';': case L')': case L']': case L'}':
            return true;
        default:
            return false;
    }
}

static inline bool IsNoLineEndPunct(uint16_t ch) {
    switch (ch) {
        case L'（': case L'「': case L'『': case L'【': case L'《': case L'〈':
        case L'(': case L'[': case L'{':
            return true;
        default:
            return false;
    }
}

static bool __fastcall ShouldBreakShowNotice(uint16_t prevChar, uint16_t curChar) {
    if (curChar == L' ' || curChar == L'\t' || curChar == 0 || curChar == L'\n') {
        return true;
    }
    if (IsNoLineStartPunct(curChar)) {
        return false;
    }
    if (IsNoLineEndPunct(prevChar)) {
        return false;
    }
    return IsCjkBreakable(prevChar) || IsCjkBreakable(curChar);
}

static const uintptr_t g_showNoticeBreakYes = ADDR_ShowNotice_BreakYes;
static const uintptr_t g_showNoticeBreakNo  = ADDR_ShowNotice_BreakNo;

// Mid-function detour at W8_ADDR(0x0058AF27, 0x0058AE17) inside ShowNotice:
//   edi points to curChar (already advanced +2); [edi-2] is prevChar; ax == curChar
static __declspec(naked) void Hook_ShowNotice_WordBreak() {
    __asm {
        push ecx
        push edx
        movzx edx, ax              // arg2 (edx) = curChar
        movzx ecx, word ptr [edi-2]// arg1 (ecx) = prevChar
        call ShouldBreakShowNotice
        test al, al
        pop edx
        pop ecx
        jnz do_break
        mov ax, word ptr [edi]     // restore ax = curChar
        jmp dword ptr [g_showNoticeBreakNo]
    do_break:
        jmp dword ptr [g_showNoticeBreakYes]
    }
}

struct W8TextBufferRaw {
    void*    vtable;          // +0x00
    int32_t  left;            // +0x04
    int32_t  top;             // +0x08
    int32_t  right;           // +0x0C
    int32_t  bottom;          // +0x10
    int32_t  pLeft;           // +0x14
    int32_t  pTop;            // +0x18
    int32_t  pRight;          // +0x1C
    int32_t  pBottom;         // +0x20
    int32_t  field_24;        // +0x24
    int32_t  m_font;          // +0x28
    int32_t  m_lineCount;     // +0x2C
    uint32_t m_lineHeight;    // +0x30
    wchar_t* m_buffer;        // +0x34
    uint32_t m_layoutMode;    // +0x38
    uint32_t m_maxLineWidth;  // +0x3C
};
static_assert(offsetof(W8TextBufferRaw, m_font) == 0x28, "m_font offset");
static_assert(offsetof(W8TextBufferRaw, m_lineCount) == 0x2C, "m_lineCount offset");
static_assert(offsetof(W8TextBufferRaw, m_buffer) == 0x34, "m_buffer offset");
static_assert(offsetof(W8TextBufferRaw, m_layoutMode) == 0x38, "m_layoutMode offset");
static_assert(offsetof(W8TextBufferRaw, m_maxLineWidth) == 0x3C, "m_maxLineWidth offset");

static void __fastcall Hook_W8TextBuffer_UpdateLayout(W8TextBufferRaw* self, void*) {
    if (!self || !self->m_buffer) return;
    self->m_lineCount = 1;
    if ((self->m_layoutMode & 0x40u) != 0) {
        self->m_maxLineWidth = static_cast<uint32_t>(wcslen(self->m_buffer));
        return;
    }

    int32_t availWidth = self->right - self->left;
    if (availWidth <= 0) availWidth = 1;
    int32_t font = self->m_font;

    // Check if string contains any Unicode char >= 0x0100
    bool hasCjk = false;
    for (const wchar_t* p = self->m_buffer; *p; ++p) {
        if (IsCustomUnicodeChar(static_cast<uint16_t>(*p))) {
            hasCjk = true;
            break;
        }
    }

    // Standard English / mixed CJK token-based wrapping
    // For English-only text, preserve spaces and exact width logic;
    // for CJK/mixed text, break cleanly between CJK glyphs while keeping Latin words intact.
    std::wstring src(self->m_buffer);
    std::wstring out;
    out.reserve(src.size() + 32);

    uint32_t maxLineW = 0;
    int32_t  curLineW = 0;
    int32_t  lines    = 1;

    size_t i = 0;
    size_t n = src.size();
    while (i < n) {
        wchar_t ch = src[i];
        if (ch == L'\n') {
            if (static_cast<uint32_t>(curLineW) > maxLineW) maxLineW = static_cast<uint32_t>(curLineW);
            out.push_back(L'\n');
            curLineW = 0;
            ++lines;
            ++i;
            continue;
        }

        // Build one indivisible token
        size_t tokStart = i;
        if (ch == L' ') {
            ++i;
        } else if (hasCjk && IsCjkBreakable(static_cast<uint16_t>(ch))) {
            ++i;
            // Attach opening punct to following char, and trailing closing punct to current char
            while (i < n && IsNoLineEndPunct(static_cast<uint16_t>(src[i - 1])) && src[i] != L'\n') {
                ++i;
            }
            while (i < n && IsNoLineStartPunct(static_cast<uint16_t>(src[i]))) {
                ++i;
            }
        } else {
            // Latin/ASCII word (keep whole word together, e.g. "(Arnika)")
            while (i < n && src[i] != L' ' && src[i] != L'\n' &&
                   !(hasCjk && IsCjkBreakable(static_cast<uint16_t>(src[i])))) {
                ++i;
            }
            // Attach trailing CJK closing punct if any
            while (i < n && IsNoLineStartPunct(static_cast<uint16_t>(src[i]))) {
                ++i;
            }
        }

        std::wstring tok = src.substr(tokStart, i - tokStart);
        int32_t tokW = MeasureStringN(tok.c_str(), static_cast<uint32_t>(tok.size()), font);

        if (curLineW > 0 && curLineW + tokW >= availWidth) {
            if (static_cast<uint32_t>(curLineW) > maxLineW) maxLineW = static_cast<uint32_t>(curLineW);
            // Strip trailing space before newline
            if (!out.empty() && out.back() == L' ') out.pop_back();
            out.push_back(L'\n');
            curLineW = 0;
            ++lines;
            // Skip leading space on newly wrapped line
            if (tok == L" ") continue;
        }

        out += tok;
        curLineW += tokW;
    }

    if (static_cast<uint32_t>(curLineW) > maxLineW) maxLineW = static_cast<uint32_t>(curLineW);
    self->m_lineCount = lines;
    self->m_maxLineWidth = maxLineW;

    // Reallocate m_buffer using the game's own operator new/delete if length changed
    if (out.size() <= src.size()) {
        std::memcpy(self->m_buffer, out.c_str(), (out.size() + 1) * sizeof(wchar_t));
    } else {
        wchar_t* newBuf = static_cast<wchar_t*>(GameOpNew((out.size() + 1) * sizeof(wchar_t)));
        if (newBuf) {
            std::memcpy(newBuf, out.c_str(), (out.size() + 1) * sizeof(wchar_t));
            GameOpDelete(self->m_buffer);
            self->m_buffer = newBuf;
        }
    }
}

// ---------------------------------------------------------------------------
// PortraitQuote Top Dialogue Bubble CJK Wrapping (MeasureWrappedText / DrawWrappedText)
// ---------------------------------------------------------------------------
static inline bool IsQuoteControlChar(uint16_t ch) {
    return ch >= 0x00B2 && ch <= 0x00B5;
}

static int32_t ProcessPortraitWrappedText(
    int32_t x, int32_t y, uint32_t wrapWidth, int32_t lineSpacing, int32_t font,
    uint8_t colour, const wchar_t* text, int32_t background, int32_t dirty, int32_t flags,
    uint32_t* outEdge, bool doDraw)
{
    if (!text) return 0;

    const uint32_t wrapW     = wrapWidth & 0xFFFFu;
    const int32_t  spacing   = lineSpacing & 0xFF;
    int32_t  activeFont      = font;
    uint8_t  activeColour    = colour;
    int32_t  drawX           = x;
    int32_t  drawY           = y;
    int32_t  remainingWidth  = static_cast<int32_t>(wrapWidth);
    uint32_t lineWidth       = 0;
    int32_t  lineCount       = 1;
    uint16_t section         = 1;   // 1 = WRAPPED_TEXT_LEFT, 2 = WRAPPED_TEXT_CENTER (0xB3)
    bool     alternate       = false;
    bool     justAutoWrapped = false;

    std::wstring line;
    line.reserve(128);

    auto emitLine = [&](bool trimTrailingSpace) {
        if (!doDraw) return;
        std::wstring renderBuf = line;
        if (trimTrailingSpace) {
            while (!renderBuf.empty() && renderBuf.back() == L' ') {
                renderBuf.pop_back();
            }
        }
        if (flags & 0x20) GameSetFontShadow(0);
        GameDrawWrappedTextLine(
            renderBuf.empty() ? const_cast<wchar_t*>(L"") : &renderBuf[0],
            drawX, drawY, remainingWidth, activeFont,
            activeColour, static_cast<uint8_t>(background),
            static_cast<uint8_t>(dirty != 0 ? 1 : 0),
            static_cast<uint32_t>(section));
        if (flags & 0x20) GameSetFontShadow(2);
    };

    auto startNewLine = [&]() {
        drawY += static_cast<int32_t>(GameGetFontHeight(activeFont)) + spacing;
        ++lineCount;
        line.clear();
        lineWidth = 0;
        remainingWidth = static_cast<int32_t>(wrapWidth);
        drawX = x;
    };

    // Check if string contains any custom Unicode character >= 0x0100
    bool hasCjk = false;
    for (const wchar_t* p = text; *p; ++p) {
        if (IsCustomUnicodeChar(static_cast<uint16_t>(*p))) {
            hasCjk = true;
            break;
        }
    }

    const size_t n = wcslen(text);
    size_t i = 0;

    while (i < n) {
        wchar_t ch = text[i];

        // Explicit newline
        if (ch == L'\n') {
            emitLine(true);
            if (lineCount == 1 && outEdge != nullptr) {
                *outEdge = 0xFFFFFFFFu;
            }
            startNewLine();
            justAutoWrapped = false;
            ++i;
            continue;
        }

        // Inline control codes 0xB2..0xB5 (font toggle / centered section / color)
        if (IsQuoteControlChar(static_cast<uint16_t>(ch))) {
            size_t tokStart = i;
            while (i < n && text[i] != L' ' && text[i] != L'\n') {
                ++i;
            }
            size_t tokLen = i - tokStart;
            if (i < n && text[i] == L' ') {
                ++i; // consume delimiter space just like original parser
            }
            wchar_t code = text[tokStart];

            if (code == 0x00B2) {
                emitLine(false);
                int32_t span = MeasureStringN(line.c_str(), static_cast<uint32_t>(line.size()), activeFont);
                remainingWidth -= static_cast<int32_t>(lineWidth);
                drawX += span;
                line.clear();
                if (alternate) {
                    alternate = false;
                    activeFont = font;
                } else {
                    activeFont = GameFont12Point1;
                    GameSetFontShadow(0);
                    alternate = true;
                }
            } else if (code == 0x00B3) {
                if (section == 2) {
                    emitLine(true);
                    section = 1;
                    if (lineCount == 1 && outEdge != nullptr) {
                        *outEdge = 0xFFFFFFFFu;
                    }
                    startNewLine();
                } else {
                    section = 2;
                    line.clear();
                    lineWidth = 0;
                }
            } else if (code == 0x00B4 || code == 0x00B5) {
                emitLine(false);
                if (code == 0x00B4 && tokLen >= 2 && text[tokStart + 1] != L' ' && text[tokStart + 1] < 0x100) {
                    activeColour = static_cast<uint8_t>(text[tokStart + 1]);
                }
                int32_t span = MeasureStringN(line.c_str(), static_cast<uint32_t>(line.size()), activeFont);
                remainingWidth -= static_cast<int32_t>(lineWidth);
                drawX += span;
                line.clear();
                if (code == 0x00B5) {
                    activeColour = colour;
                }
            }
            justAutoWrapped = false;
            continue;
        }

        // Space token
        if (ch == L' ') {
            ++i;
            if (line.empty() && justAutoWrapped) {
                continue; // skip leading space on an auto-wrapped line
            }
            // Peek ahead: ignore trailing spaces immediately before '\n' or end-of-string
            size_t peek = i;
            while (peek < n && text[peek] == L' ') ++peek;
            if (peek >= n || text[peek] == L'\n') {
                continue;
            }
            uint32_t spW = static_cast<uint32_t>(MeasureStringN(L" ", 1, activeFont));
            if (lineWidth > 0 && lineWidth + spW > wrapW) {
                emitLine(true);
                if (lineCount == 1 && outEdge != nullptr) {
                    *outEdge = 0xFFFFFFFFu;
                }
                startNewLine();
                justAutoWrapped = true;
            } else {
                line.push_back(L' ');
                lineWidth += spW;
                justAutoWrapped = false;
            }
            continue;
        }

        // Build one indivisible text token (CJK char + attached kinsoku punct, or whole Latin word)
        size_t tokStart = i;
        if (hasCjk && IsCjkBreakable(static_cast<uint16_t>(ch))) {
            ++i;
            while (i < n && IsNoLineEndPunct(static_cast<uint16_t>(text[i - 1])) &&
                   text[i] != L'\n' && !IsQuoteControlChar(static_cast<uint16_t>(text[i]))) {
                if (IsCjkBreakable(static_cast<uint16_t>(text[i]))) {
                    ++i;
                } else if (text[i] != L' ') {
                    // Glue opening CJK bracket/quote to following Latin word, e.g. 「Arnika」
                    while (i < n && text[i] != L' ' && text[i] != L'\n' &&
                           !IsQuoteControlChar(static_cast<uint16_t>(text[i])) &&
                           !IsCjkBreakable(static_cast<uint16_t>(text[i]))) {
                        ++i;
                    }
                } else {
                    break;
                }
            }
            while (i < n && IsNoLineStartPunct(static_cast<uint16_t>(text[i]))) {
                ++i;
            }
        } else {
            // Latin/ASCII word (keep whole word together, e.g. "(Arnika)")
            while (i < n && text[i] != L' ' && text[i] != L'\n' &&
                   !IsQuoteControlChar(static_cast<uint16_t>(text[i])) &&
                   !(hasCjk && IsCjkBreakable(static_cast<uint16_t>(text[i])))) {
                ++i;
            }
            // Glue opening ASCII bracket directly before CJK if any, e.g. "(中文)"
            while (i < n && IsNoLineEndPunct(static_cast<uint16_t>(text[i - 1])) &&
                   text[i] != L'\n' && !IsQuoteControlChar(static_cast<uint16_t>(text[i]))) {
                ++i;
            }
            // Attach trailing closing punctuation (e.g. "(Arnika)，" or "(Mook)。")
            while (i < n && IsNoLineStartPunct(static_cast<uint16_t>(text[i]))) {
                ++i;
            }
        }

        size_t tokLen = i - tokStart;
        uint32_t tokW = static_cast<uint32_t>(
            MeasureStringN(text + tokStart, static_cast<uint32_t>(tokLen), activeFont));

        if (lineWidth > 0 && lineWidth + tokW > wrapW) {
            emitLine(true);
            if (lineCount == 1 && outEdge != nullptr) {
                *outEdge = lineWidth + tokW;
            }
            startNewLine();
            justAutoWrapped = true;
        }

        line.append(text + tokStart, tokLen);
        lineWidth += tokW;
        justAutoWrapped = false;
    }

    // Flush final line
    emitLine(true);

    return (static_cast<int32_t>(GameGetFontHeight(font)) + spacing) * lineCount;
}

static int32_t __cdecl Hook_MeasureWrappedText(
    int32_t x, int32_t y, uint32_t wrapWidth, int32_t lineSpacing, int32_t font,
    int32_t /*altFontUnused*/, const wchar_t* text, int32_t /*p8*/, int32_t /*p9*/, int32_t /*p10*/,
    uint32_t* outEdge)
{
    return ProcessPortraitWrappedText(
        x, y, wrapWidth, lineSpacing, font, 0, text, 0, 0, 0, outEdge, false);
}

static int32_t __cdecl Hook_DrawWrappedText(
    int32_t x, int32_t y, uint32_t wrapWidth, int32_t lineSpacing, int32_t font,
    uint8_t colour, const wchar_t* text, int32_t background, int32_t dirty, int32_t flags)
{
    return ProcessPortraitWrappedText(
        x, y, wrapWidth, lineSpacing, font, colour, text, background, dirty, flags, nullptr, true);
}

// ---------------------------------------------------------------------------
// NPC Dialogue Keyword List Display Localization + Multi-Line Wrapping
// (Underlying entries, saves, sorting, and bottom input box stay pure English)
// ---------------------------------------------------------------------------
static CRITICAL_SECTION g_kwCS;
static std::unordered_map<std::wstring, std::wstring> g_keywordDisplayMap; // lower EN -> ZH
static std::unordered_map<const void*, std::wstring>  g_keywordOrigMap;    // W8DialogTextEntry* -> raw EN

static std::wstring TrimWide(const std::wstring& s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r' || s[b] == L'\n')) ++b;
    size_t e = s.size();
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r' || s[e - 1] == L'\n')) --e;
    return s.substr(b, e - b);
}

// Mirror StripNpcKeywordPunctuation (NPC Scripting.cpp:332) so "Sgt. Balbrak" / "Sgt Balbrak"
// and "Mt. Gigas" / "Mt Gigas" always normalize to the exact same lookup key.
static std::wstring NormalizeKeywordKey(const std::wstring& s) {
    std::wstring trimmed = TrimWide(s);
    std::wstring out;
    out.reserve(trimmed.size());
    bool prevSpace = false;
    for (wchar_t c : trimmed) {
        if (c == L'!' || c == L'?' || c == L'@' || c == L'#' ||
            c == L'$' || c == L',' || c == L'.' || c == L'"' || c == L':') {
            continue;
        }
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        if (c == L' ') {
            if (prevSpace || out.empty()) continue;
            prevSpace = true;
        } else {
            prevSpace = false;
        }
        out.push_back(c);
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    return out;
}

static void LoadKeywordDisplayMap(HMODULE hMod) {
    std::vector<std::string> candidates;
    candidates.push_back("Data\\STRINGS\\keywords_zh_tw.txt");
    char modPath[MAX_PATH] = {};
    if (GetModuleFileNameA(hMod, modPath, MAX_PATH) > 0) {
        std::string dir(modPath);
        size_t sl = dir.find_last_of("\\/");
        if (sl != std::string::npos) {
            candidates.push_back(dir.substr(0, sl + 1) + "Data\\STRINGS\\keywords_zh_tw.txt");
        }
    }

    FILE* fp = nullptr;
    std::string openedPath;
    for (const auto& p : candidates) {
        if (fopen_s(&fp, p.c_str(), "rb") == 0 && fp) {
            openedPath = p;
            break;
        }
    }
    if (!fp) {
        LogMsg("INFO: keywords_zh_tw.txt not found; keyword list display localization disabled.");
        return;
    }

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    std::string raw;
    if (sz > 0) {
        raw.resize(static_cast<size_t>(sz));
        size_t rd = fread(&raw[0], 1, raw.size(), fp);
        raw.resize(rd);
    }
    fclose(fp);

    size_t pos = 0;
    if (raw.size() >= 3 &&
        static_cast<uint8_t>(raw[0]) == 0xEF &&
        static_cast<uint8_t>(raw[1]) == 0xBB &&
        static_cast<uint8_t>(raw[2]) == 0xBF) {
        pos = 3;
    }

    size_t loaded = 0;
    while (pos < raw.size()) {
        size_t eol = raw.find('\n', pos);
        if (eol == std::string::npos) eol = raw.size();
        std::string line = raw.substr(pos, eol - pos);
        pos = (eol < raw.size()) ? (eol + 1) : raw.size();

        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        std::string enUtf8 = line.substr(0, tab);
        std::string zhUtf8 = line.substr(tab + 1);
        if (enUtf8.empty() || zhUtf8.empty()) continue;

        int enLen = MultiByteToWideChar(CP_UTF8, 0, enUtf8.c_str(), static_cast<int>(enUtf8.size()), nullptr, 0);
        int zhLen = MultiByteToWideChar(CP_UTF8, 0, zhUtf8.c_str(), static_cast<int>(zhUtf8.size()), nullptr, 0);
        if (enLen <= 0 || zhLen <= 0) continue;

        std::wstring enW(static_cast<size_t>(enLen), 0);
        std::wstring zhW(static_cast<size_t>(zhLen), 0);
        MultiByteToWideChar(CP_UTF8, 0, enUtf8.c_str(), static_cast<int>(enUtf8.size()), &enW[0], enLen);
        MultiByteToWideChar(CP_UTF8, 0, zhUtf8.c_str(), static_cast<int>(zhUtf8.size()), &zhW[0], zhLen);

        std::wstring key = NormalizeKeywordKey(enW);
        std::wstring val = TrimWide(zhW);
        if (!key.empty() && !val.empty()) {
            g_keywordDisplayMap[key] = val;
            ++loaded;
        }
    }

    LogMsg("Loaded %zu keyword display entries from %s", loaded, openedPath.c_str());
}

static void* __fastcall Hook_CreateDialogTextEntry(
    void* self, void*,
    const wchar_t* prefix, const wchar_t* text,
    uint32_t prefixPal, uint32_t textPal,
    const SGPRect* bounds, int32_t font,
    uint8_t category, uint32_t layoutMode, uint8_t shorten)
{
    // Only intercept NPC dialogue keyword list entries (prefix == nullptr && shorten != 0)
    if (prefix == nullptr && text != nullptr && shorten != 0) {
        std::wstring orig(text);
        std::wstring trimmed = TrimWide(orig);
        std::wstring key = NormalizeKeywordKey(trimmed);

        std::wstring display = orig;
        auto it = g_keywordDisplayMap.find(key);
        if (it != g_keywordDisplayMap.end()) {
            if (key == L"[no keywords]") {
                display = L" " + it->second;
            } else {
                const std::wstring& zh = it->second;
                int32_t availW = (bounds && bounds->iRight > bounds->iLeft)
                    ? (bounds->iRight - bounds->iLeft)
                    : 120;
                std::wstring singleLine = zh + L" " + trimmed;
                int32_t singleW = MeasureStringN(singleLine.c_str(), static_cast<uint32_t>(singleLine.size()), font);
                if (singleW < availW) {
                    display = singleLine;
                } else {
                    // Wrap cleanly with Chinese on line 1 and English on line 2
                    display = zh + L"\n" + trimmed;
                }
            }
        }

        // Enable multi-line wrapping (clear NoWrap bit 0x40) and disable single-line truncation
        uint32_t wrapLayoutMode = layoutMode & ~0x40u;
        void* res = GameDialogTextEntryCtor(
            self, prefix, display.c_str(), prefixPal, textPal,
            bounds, font, category, wrapLayoutMode, 0);

        EnterCriticalSection(&g_kwCS);
        g_keywordOrigMap[self] = orig;
        LeaveCriticalSection(&g_kwCS);
        return res;
    }

    return GameDialogTextEntryCtor(
        self, prefix, text, prefixPal, textPal, bounds, font, category, layoutMode, shorten);
}

static void __fastcall Hook_NpcKeywordArea_Configure(
    void* self, void*, const SGPRect* bounds, int32_t font, uint32_t flags)
{
    if (bounds && (bounds->iRight - bounds->iLeft) == 0x76) {
        // Vanilla uses 118px (x=482..600); 120px (x=482..602) stops cleanly right before
        // the right scrollbar/frame so no glyph touches the border.
        SGPRect widened = *bounds;
        widened.iRight = widened.iLeft + 120;
        GameAreaConfigure(self, &widened, font, flags);
        return;
    }
    GameAreaConfigure(self, bounds, font, flags);
}

static void __fastcall Hook_W8DialogTextEntry_Dtor(void* self, void*) {
    if (self) {
        EnterCriticalSection(&g_kwCS);
        g_keywordOrigMap.erase(self);
        LeaveCriticalSection(&g_kwCS);
        *reinterpret_cast<uint32_t*>(self) = W8_ADDR(0x005EF7E4u, 0x005EF894u);
        GameW8TextBufferDtor(self);
    }
}

static void __fastcall Hook_W8TextBuffer_CopyTextTo(W8TextBufferRaw* self, void*, wchar_t* dst) {
    if (!dst) return;
    if (self) {
        EnterCriticalSection(&g_kwCS);
        auto it = g_keywordOrigMap.find(self);
        if (it != g_keywordOrigMap.end()) {
            wcscpy(dst, it->second.c_str());
            LeaveCriticalSection(&g_kwCS);
            return;
        }
        LeaveCriticalSection(&g_kwCS);
        if (self->m_buffer) {
            wcscpy(dst, self->m_buffer);
            return;
        }
    }
    dst[0] = L'\0';
}

struct W8DialogTextAreaRaw {
    SGPRect           m_bounds;                // +0x00
    int32_t           m_font;                  // +0x10
    int32_t           m_first_visible_entry;   // +0x14
    int32_t           m_first_visible_line;    // +0x18
    void*             all_vtable;              // +0x1C
    int32_t           all_count;               // +0x20
    int32_t           all_cap;                 // +0x24
    W8TextBufferRaw** all_data;                // +0x28
    void*             vis_vtable;              // +0x2C
    int32_t           vis_count;               // +0x30
    int32_t           vis_cap;                 // +0x34
    W8TextBufferRaw** vis_data;                // +0x38
    uint8_t           m_layout_initialized;    // +0x3C
    uint8_t           m_dirty;                 // +0x3D
    uint8_t           m_selection_dirty;       // +0x3E
    uint8_t           _pad3F;                  // +0x3F
    int32_t           m_entry_spacing;         // +0x40
    uint32_t          m_behavior_flags;        // +0x44
    int32_t           m_line_height_override;  // +0x48
    int32_t           m_selected_visible_entry;// +0x4C
    int32_t           m_highlighted_entry;     // +0x50
    uint8_t           m_relayout_needed;       // +0x54
    int8_t            m_category_filter;       // +0x55
    uint8_t           m_sorted;                // +0x56
};
static_assert(offsetof(W8DialogTextAreaRaw, m_first_visible_entry) == 0x14, "first_vis_entry");
static_assert(offsetof(W8DialogTextAreaRaw, vis_count) == 0x30, "vis_count");
static_assert(offsetof(W8DialogTextAreaRaw, vis_data) == 0x38, "vis_data");
static_assert(offsetof(W8DialogTextAreaRaw, m_behavior_flags) == 0x44, "behavior_flags");
static_assert(offsetof(W8DialogTextAreaRaw, m_selected_visible_entry) == 0x4C, "selected_vis_entry");
static_assert(offsetof(W8DialogTextAreaRaw, m_relayout_needed) == 0x54, "relayout_needed");

static int32_t GetDialogTextAreaLineHeight(const W8DialogTextAreaRaw* area) {
    if (!area || !area->m_layout_initialized) return -1;
    if (area->m_line_height_override != -1) return area->m_line_height_override;
    return static_cast<int32_t>(GameGetFontHeight(area->m_font));
}

static uint32_t FindVisibleEntryAtLineFixed(const W8DialogTextAreaRaw* area, int32_t target, uint32_t spacing) {
    if (!area || target < 0 || !area->vis_data || area->vis_count <= 0) return 0xFFFFFFFFu;
    uint32_t pos = 0;
    for (int32_t idx = area->m_first_visible_entry; idx < area->vis_count; ++idx) {
        W8TextBufferRaw* entry = area->vis_data[idx];
        uint32_t lines = (entry && entry->m_lineCount > 0) ? static_cast<uint32_t>(entry->m_lineCount) : 1u;
        uint32_t startLine = (idx == area->m_first_visible_entry && area->m_first_visible_line > 0)
            ? static_cast<uint32_t>(area->m_first_visible_line)
            : 0u;
        for (uint32_t ln = startLine; ln < lines + spacing; ++ln, ++pos) {
            if (pos == static_cast<uint32_t>(target)) {
                return static_cast<uint32_t>(idx);
            }
        }
    }
    return 0xFFFFFFFFu;
}

static uint32_t __fastcall Hook_DialogTextArea_HitTestEntry(W8DialogTextAreaRaw* self, void*, int32_t /*x*/, int32_t y) {
    if (!self) return 0xFFFFFFFFu;
    int32_t lh = GetDialogTextAreaLineHeight(self);
    if (lh <= 0) return 0xFFFFFFFFu;
    if (y < self->m_bounds.iTop || y >= self->m_bounds.iBottom) return 0xFFFFFFFFu;
    uint32_t fh = GameGetFontHeight(self->m_font);
    uint32_t spacing = (fh > 0) ? (static_cast<uint32_t>(self->m_entry_spacing) / fh) : 0u;
    int32_t target = (y - self->m_bounds.iTop) / lh;
    return FindVisibleEntryAtLineFixed(self, target, spacing);
}

static uint8_t __fastcall Hook_DialogTextArea_UpdateSelectionFromPoint(
    W8DialogTextAreaRaw* self, void*, int32_t x, int32_t y)
{
    if (!self || (self->m_behavior_flags & 2u) == 0) return 0;
    uint32_t found = Hook_DialogTextArea_HitTestEntry(self, nullptr, x, y);
    if (static_cast<int32_t>(found) == self->m_selected_visible_entry) {
        return 0;
    }
    uint8_t changed = GameAreaClearSelection(self);
    if (found != 0xFFFFFFFFu) {
        return GameAreaSelectEntry(self, static_cast<int32_t>(found));
    }
    return changed;
}

static uint8_t __fastcall Hook_DialogTextArea_ScrollDown(W8DialogTextAreaRaw* self, void*, uint8_t checkOnly) {
    if (!self || !self->vis_data || self->vis_count <= 0) return 0;
    int32_t lh = GetDialogTextAreaLineHeight(self);
    if (lh <= 0) return 0;
    uint32_t fh = GameGetFontHeight(self->m_font);
    uint32_t spacing = (fh > 0) ? (static_cast<uint32_t>(self->m_entry_spacing) / fh) : 0u;
    int32_t availH = self->m_bounds.iBottom - self->m_bounds.iTop;

    int32_t visibleLine = 1;
    bool hasOverflow = false;
    for (int32_t idx = self->m_first_visible_entry; idx < self->vis_count && !hasOverflow; ++idx) {
        W8TextBufferRaw* entry = self->vis_data[idx];
        uint32_t lines = (entry && entry->m_lineCount > 0) ? static_cast<uint32_t>(entry->m_lineCount) : 1u;
        uint32_t startLine = (idx == self->m_first_visible_entry && self->m_first_visible_line > 0)
            ? static_cast<uint32_t>(self->m_first_visible_line)
            : 0u;
        for (uint32_t ln = startLine; ln < lines + spacing; ++ln, ++visibleLine) {
            if (lh * visibleLine > availH) {
                hasOverflow = true;
                break;
            }
        }
    }
    if (!hasOverflow) return 0;

    if (self->m_behavior_flags & 2u) {
        // Keyword list (PointSelection): scroll by whole entry so 2-line keywords never split in half
        if (self->m_first_visible_entry >= self->vis_count - 1) return 0;
        if (!checkOnly) {
            ++self->m_first_visible_entry;
            self->m_first_visible_line = 0;
            self->m_dirty = 1;
            self->m_relayout_needed = 1;
        }
        return 1;
    }

    // Standard non-selectable text area: preserve vanilla per-line scrolling
    W8TextBufferRaw* first = self->vis_data[self->m_first_visible_entry];
    uint32_t firstLines = (first && first->m_lineCount > 0) ? static_cast<uint32_t>(first->m_lineCount) : 1u;
    if (static_cast<uint32_t>(self->m_first_visible_line) < firstLines - 1 + spacing) {
        if (!checkOnly) {
            ++self->m_first_visible_line;
            self->m_dirty = 1;
            self->m_relayout_needed = 1;
        }
        return 1;
    }
    if (self->m_first_visible_entry >= self->vis_count - 1) return 0;
    if (!checkOnly) {
        ++self->m_first_visible_entry;
        self->m_first_visible_line = 0;
        self->m_dirty = 1;
        self->m_relayout_needed = 1;
    }
    return 1;
}

// ---------------------------------------------------------------------------
// NSF NPC Script UTF-8 Round-Trip Hooks (ReadNpcScriptQuote + IAT swprintf)
// ---------------------------------------------------------------------------
static const uintptr_t g_readNpcSubquoteOk   = ADDR_ReadNpcSubquote_Ok;
static const uintptr_t g_readNpcSubquoteFail = ADDR_ReadNpcSubquote_Fail;

static uint8_t __cdecl ReadUtf8NpcSubquote(int32_t handle, char** subquotes, int32_t index, uint32_t wlenRaw) {
    uint32_t wlen = wlenRaw & 0xFFFFu;
    if (!subquotes || wlen == 0) return 1;

    std::vector<wchar_t> wide(wlen + 1, 0);
    uint32_t transferred = 0;
    GameFileRead(handle, wide.data(), wlen * 2, &transferred);
    wide[wlen] = 0;

    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wlen), nullptr, 0, nullptr, nullptr);
    if (utf8Len < 0) utf8Len = 0;

    char* dst = static_cast<char*>(GameMalloc()(static_cast<size_t>(utf8Len) + 1));
    if (!dst) return 0;

    if (utf8Len > 0) {
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wlen), dst, utf8Len, nullptr, nullptr);
    }
    dst[utf8Len] = '\0';
    subquotes[index] = dst;
    return 1;
}

static __declspec(naked) void Hook_ReadNpcSubquote() {
    __asm {
        push eax                 // arg4: wlenRaw (ax)
        push esi                 // arg3: index
        mov  edx, dword ptr [ebx+1]
        push edx                 // arg2: record->subquotes
        push edi                 // arg1: handle
        call ReadUtf8NpcSubquote
        add  esp, 16
        test al, al
        jz   fail_exit
        jmp  dword ptr [g_readNpcSubquoteOk]
    fail_exit:
        jmp  dword ptr [g_readNpcSubquoteFail]
    }
}

static int __cdecl Hook_Swprintf(wchar_t* dst, const wchar_t* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);

    if (dst && fmt) {
        bool isQuotedS = (fmt[0] == L' ' && fmt[1] == L'"' && fmt[2] == L'%' && fmt[3] == L'S' && fmt[4] == L'"' && fmt[5] == L'\0');
        bool isPlainS  = (!isQuotedS && fmt[0] == L'%' && fmt[1] == L'S' && fmt[2] == L'\0');
        if (isPlainS || isQuotedS) {
            const char* src = va_arg(ap, const char*);
            if (src) {
                bool hasHigh = false;
                for (const unsigned char* p = reinterpret_cast<const unsigned char*>(src); *p; ++p) {
                    if (*p >= 0x80) { hasHigh = true; break; }
                }
                if (hasHigh) {
                    int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, src, -1, nullptr, 0);
                    if (wlen > 0) {
                        va_end(ap);
                        int outChars = wlen - 1;
                        if (isQuotedS) {
                            dst[0] = L' ';
                            dst[1] = L'"';
                            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, src, -1, dst + 2, wlen);
                            dst[2 + outChars] = L'"';
                            dst[3 + outChars] = L'\0';
                            return outChars + 3;
                        } else {
                            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, src, -1, dst, wlen);
                            return outChars;
                        }
                    }
                }
            }
            // Re-init ap if falling through
            va_end(ap);
            va_start(ap, fmt);
        }
    }

    int ret = GameVswprintf()(dst, fmt, ap);
    va_end(ap);
    return ret;
}

// ---------------------------------------------------------------------------
// Engine QoL Fixes for Fan-Patch 1.28 on Modern High-Res Windows
// 1. SuppressExitErrorBeep: Wiz8.dll+0x2316D borrows gzErrorMsg (W8_ADDR(0x006509AC, 0x006505AC))
//    as a temporary sprintf("%d") buffer when saving Launcher checkboxes to
//    wiz8.ini and never clears it, leaving "0" in gzErrorMsg. On normal exit,
//    SGPExit sees strlen(gzErrorMsg) > 0 and calls MessageBoxA(..., "0",
//    "Error", MB_ICONERROR), which vanishes on WM_QUIT after playing the
//    Windows error sound.
// 2. ScaleMouseCursor: In high-res Windowed Method=3 (e.g. 1789x1296) and
//    high-res OpenGLa Fullscreen (e.g. 1600x1200), SyncSystemCursor and
//    MouseHandler map OS pixels 1:1 into 640x480 without scaling, leaving ~87%
//    of the window as a dead zone where the OS cursor is hidden and the 3D
//    cursor is clamped off-screen at (640, 480) until dragged to top-left.
// ---------------------------------------------------------------------------
#ifndef W8_STEAM
static void __cdecl ClearLauncherJunkErrorMsg() {
    char* msg = reinterpret_cast<char*>(ADDR_gzErrorMsg);
    if (!msg[0]) return;
    size_t len = 0;
    bool allDigits = true;
    while (len < 16 && msg[len] != '\0') {
        char c = msg[len];
        if (!((c >= '0' && c <= '9') || (len == 0 && c == '-'))) {
            allDigits = false;
            break;
        }
        ++len;
    }
    if (allDigits && len > 0 && len <= 6 && msg[len] == '\0') {
        LogMsg("Cleared Fan-Patch launcher leftover gzErrorMsg=\"%s\" (prevents spurious exit Error beep)", msg);
        msg[0] = '\0';
    }
}

static const uintptr_t g_sgpExitResume = ADDR_SGPExit_CheckErrorMsg_Resume;
static __declspec(naked) void Hook_SGPExit_CheckErrorMsg() {
    __asm {
        pushad
        call ClearLauncherJunkErrorMsg
        popad
        mov edi, ADDR_gzErrorMsg
        jmp dword ptr [g_sgpExitResume]
    }
}

#endif

using GetCursorPos_t = BOOL (WINAPI*)(LPPOINT);
using SetCursorPos_t = BOOL (WINAPI*)(int, int);
using MouseHandler_t = LRESULT (CALLBACK*)(int, WPARAM, LPARAM);
using QueueEvent_t   = void (__cdecl*)(uint16_t, uint32_t, uint32_t);

static GetCursorPos_t g_origGameGetCursorPos = nullptr;
static SetCursorPos_t g_origGameSetCursorPos = nullptr;
static MouseHandler_t g_origMouseHandler     = nullptr;
static uint8_t*       g_mouseTrampoline      = nullptr;
static auto           GameQueueEvent         = reinterpret_cast<QueueEvent_t>(ADDR_QueueEvent);

static bool GetWindowClientScreenRect(HWND hwnd, RECT* outRect) {
    if (!hwnd || !outRect || !IsWindow(hwnd)) return false;
    RECT r = {};
    if (!GetClientRect(hwnd, &r)) return false;
    if (r.right <= r.left || r.bottom <= r.top) return false;
    POINT tl = { r.left, r.top };
    POINT br = { r.right, r.bottom };
    if (!ClientToScreen(hwnd, &tl) || !ClientToScreen(hwnd, &br)) return false;
    outRect->left   = tl.x;
    outRect->top    = tl.y;
    outRect->right  = br.x;
    outRect->bottom = br.y;
    return (outRect->right > outRect->left) && (outRect->bottom > outRect->top);
}

static inline int ScaleCoordToGame(int rel, int span, int gameSpan) {
    if (span <= 0) return 0;
    int v = (rel * gameSpan) / span;
    if (v < 0) v = 0;
    if (v >= gameSpan) v = gameSpan - 1;
    return v;
}

static BOOL WINAPI Hook_GameGetCursorPos(LPPOINT pt) {
    if (!g_origGameGetCursorPos || !g_origGameGetCursorPos(pt) || !pt) return FALSE;
    HWND hwnd = *reinterpret_cast<HWND*>(ADDR_ghWindow);
    uint8_t isFull = *reinterpret_cast<uint8_t*>(ADDR_g_fullscreen);
    RECT cr = {};
    if (hwnd && GetWindowClientScreenRect(hwnd, &cr)) {
        int W = cr.right - cr.left;
        int H = cr.bottom - cr.top;
        if (W > 640 || H > 480) {
            if (isFull) {
                pt->x = ScaleCoordToGame(pt->x - cr.left, W, 640);
                pt->y = ScaleCoordToGame(pt->y - cr.top,  H, 480);
            } else if (pt->x >= cr.left && pt->x < cr.right &&
                       pt->y >= cr.top  && pt->y < cr.bottom) {
                pt->x = cr.left + ScaleCoordToGame(pt->x - cr.left, W, 640);
                pt->y = cr.top  + ScaleCoordToGame(pt->y - cr.top,  H, 480);
            }
        }
    }
    return TRUE;
}

static BOOL WINAPI Hook_GameSetCursorPos(int x, int y) {
    if (!g_origGameSetCursorPos) return FALSE;
    HWND hwnd = *reinterpret_cast<HWND*>(ADDR_ghWindow);
    uint8_t isFull = *reinterpret_cast<uint8_t*>(ADDR_g_fullscreen);
    RECT cr = {};
    if (hwnd && GetWindowClientScreenRect(hwnd, &cr)) {
        int W = cr.right - cr.left;
        int H = cr.bottom - cr.top;
        if (W > 640 || H > 480) {
            int gx = isFull ? x : (x - cr.left);
            int gy = isFull ? y : (y - cr.top);
            if (gx < 0) gx = 0; else if (gx > 639) gx = 639;
            if (gy < 0) gy = 0; else if (gy > 479) gy = 479;
            // If the real OS cursor already maps to (gx, gy), avoid fighting/quantizing movement
            POINT cur = {};
            if (g_origGameGetCursorPos && g_origGameGetCursorPos(&cur)) {
                bool inBounds = isFull || (cur.x >= cr.left && cur.x < cr.right &&
                                           cur.y >= cr.top  && cur.y < cr.bottom);
                if (inBounds) {
                    int curGx = ScaleCoordToGame(cur.x - cr.left, W, 640);
                    int curGy = ScaleCoordToGame(cur.y - cr.top,  H, 480);
                    if (curGx == gx && curGy == gy) {
                        return TRUE;
                    }
                }
            }
            int sx = cr.left + (gx * W + W / 2) / 640;
            int sy = cr.top  + (gy * H + H / 2) / 480;
            return g_origGameSetCursorPos(sx, sy);
        }
    }
    return g_origGameSetCursorPos(x, y);
}

static LRESULT CALLBACK Hook_MouseHandler(int code, WPARAM wParam, LPARAM lParam) {
    if (code >= 0 && lParam && wParam != WM_MOUSEWHEEL &&
        *reinterpret_cast<uint8_t*>(ADDR_gfApplicationActive) != 0 &&
        *reinterpret_cast<uint8_t*>(ADDR_fResizing) == 0) {
        HWND hwnd = *reinterpret_cast<HWND*>(ADDR_ghWindow);
        uint8_t isFull = *reinterpret_cast<uint8_t*>(ADDR_g_fullscreen);
        RECT cr = {};
        if (hwnd && GetWindowClientScreenRect(hwnd, &cr)) {
            int W = cr.right - cr.left;
            int H = cr.bottom - cr.top;
            if (W > 640 || H > 480) {
                const MOUSEHOOKSTRUCT* mhs = reinterpret_cast<const MOUSEHOOKSTRUCT*>(lParam);
                if (isFull) {
                    MOUSEHOOKSTRUCT scaled = *mhs;
                    scaled.pt.x = ScaleCoordToGame(mhs->pt.x - cr.left, W, 640);
                    scaled.pt.y = ScaleCoordToGame(mhs->pt.y - cr.top,  H, 480);
                    return g_origMouseHandler(code, wParam, reinterpret_cast<LPARAM>(&scaled));
                } else if (mhs->pt.x >= cr.left && mhs->pt.x < cr.right &&
                           mhs->pt.y >= cr.top  && mhs->pt.y < cr.bottom) {
                    MOUSEHOOKSTRUCT scaled = *mhs;
                    scaled.pt.x = cr.left + ScaleCoordToGame(mhs->pt.x - cr.left, W, 640);
                    scaled.pt.y = cr.top  + ScaleCoordToGame(mhs->pt.y - cr.top,  H, 480);
                    return g_origMouseHandler(code, wParam, reinterpret_cast<LPARAM>(&scaled));
                }
            }
        }
    }
    return g_origMouseHandler(code, wParam, lParam);
}

static void __cdecl Hook_QueueMouseWheelEvent(uint16_t ev, uint32_t usParam, uint32_t uiParam) {
    HWND hwnd = *reinterpret_cast<HWND*>(ADDR_ghWindow);
    RECT cr = {};
    if (hwnd && GetWindowClientScreenRect(hwnd, &cr)) {
        int W = cr.right - cr.left;
        int H = cr.bottom - cr.top;
        if (W > 0 && H > 0) {
            int sx = static_cast<int16_t>(uiParam & 0xFFFFu);
            int sy = static_cast<int16_t>((uiParam >> 16) & 0xFFFFu);
            int gx = ScaleCoordToGame(sx - cr.left, W, 640);
            int gy = ScaleCoordToGame(sy - cr.top,  H, 480);
            uiParam = (static_cast<uint32_t>(static_cast<uint16_t>(gy)) << 16) |
                       static_cast<uint32_t>(static_cast<uint16_t>(gx));
        }
    }
    GameQueueEvent(ev, usParam, uiParam);
}

static bool WriteJmpHook(uintptr_t targetAddr, void* hookFunc, const char* name);

static void InstallQoLFixes() {
#ifndef W8_STEAM
    if (g_fixExitBeep) {
        ClearLauncherJunkErrorMsg();
        const uint8_t* sig = reinterpret_cast<const uint8_t*>(ADDR_SGPExit_CheckErrorMsg);
        if (sig[0] == 0xBF && sig[1] == 0xAC && sig[2] == 0x09 && sig[3] == 0x65 && sig[4] == 0x00) {
            WriteJmpHook(ADDR_SGPExit_CheckErrorMsg, reinterpret_cast<void*>(&Hook_SGPExit_CheckErrorMsg), "SGPExit::CheckErrorMsg");
        } else {
            LogMsg("WARNING: SGPExit::CheckErrorMsg signature mismatch; skipping exit beep hook.");
        }
    }

#endif
    if (g_fixMouseScale) {
        const uint8_t* mhSig = reinterpret_cast<const uint8_t*>(ADDR_MouseHandler);
        if (mhSig[0] == 0x83 && mhSig[1] == 0xEC && mhSig[2] == 0x10 && mhSig[3] == 0x53 && mhSig[4] == 0x55) {
            g_mouseTrampoline = reinterpret_cast<uint8_t*>(
                VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
            if (g_mouseTrampoline) {
                std::memcpy(g_mouseTrampoline, mhSig, 5);
                g_mouseTrampoline[5] = 0xE9;
                int32_t backRel = static_cast<int32_t>(
                    (ADDR_MouseHandler + 5) - (reinterpret_cast<uintptr_t>(g_mouseTrampoline) + 10));
                std::memcpy(g_mouseTrampoline + 6, &backRel, 4);
                g_origMouseHandler = reinterpret_cast<MouseHandler_t>(g_mouseTrampoline);
                WriteJmpHook(ADDR_MouseHandler, reinterpret_cast<void*>(&Hook_MouseHandler), "MouseHandler");
            }
        } else {
            LogMsg("WARNING: MouseHandler signature mismatch; skipping mouse handler scale hook.");
        }

        DWORD oldProt = 0;
        if (VirtualProtect(reinterpret_cast<void*>(ADDR_IAT_GetCursorPos), 8, PAGE_READWRITE, &oldProt)) {
            g_origGameGetCursorPos = *reinterpret_cast<GetCursorPos_t*>(ADDR_IAT_GetCursorPos);
            g_origGameSetCursorPos = *reinterpret_cast<SetCursorPos_t*>(ADDR_IAT_SetCursorPos);
            *reinterpret_cast<GetCursorPos_t*>(ADDR_IAT_GetCursorPos) = &Hook_GameGetCursorPos;
            *reinterpret_cast<SetCursorPos_t*>(ADDR_IAT_SetCursorPos) = &Hook_GameSetCursorPos;
            VirtualProtect(reinterpret_cast<void*>(ADDR_IAT_GetCursorPos), 8, oldProt, &oldProt);
            LogMsg("Hooked IAT GetCursorPos/SetCursorPos at 0x%08X/0x%08X for high-res mouse scaling",
                   ADDR_IAT_GetCursorPos, ADDR_IAT_SetCursorPos);
        }

        // Scale WM_MOUSEWHEEL screen coordinates into 640x480 game coordinates before QueueEvent
        const uint8_t* mwSig = reinterpret_cast<const uint8_t*>(ADDR_WndProc_CallQueueWheel);
        if (mwSig[0] == 0xE8 && mwSig[1] == W8_ADDR(0x90, 0x70) && mwSig[2] == 0x0A && mwSig[3] == 0x00 && mwSig[4] == 0x00) {
            DWORD oldP = 0;
            if (VirtualProtect(reinterpret_cast<void*>(ADDR_WndProc_CallQueueWheel), 5, PAGE_EXECUTE_READWRITE, &oldP)) {
                uint8_t* p = reinterpret_cast<uint8_t*>(ADDR_WndProc_CallQueueWheel);
                int32_t rel = static_cast<int32_t>(
                    reinterpret_cast<uintptr_t>(&Hook_QueueMouseWheelEvent) - (ADDR_WndProc_CallQueueWheel + 5));
                std::memcpy(p + 1, &rel, 4);
                VirtualProtect(reinterpret_cast<void*>(ADDR_WndProc_CallQueueWheel), 5, oldP, &oldP);
                FlushInstructionCache(GetCurrentProcess(), p, 5);
                LogMsg("Hooked WndProc::WM_MOUSEWHEEL->QueueEvent CALL at 0x%08X -> %p",
                       ADDR_WndProc_CallQueueWheel, &Hook_QueueMouseWheelEvent);
            }
        } else {
            LogMsg("WARNING: WM_MOUSEWHEEL CALL signature mismatch; skipping wheel coordinate hook.");
        }
    }
}

// ---------------------------------------------------------------------------
// Detour Installer (5-byte relative JMP)
// ---------------------------------------------------------------------------
static bool WriteJmpHook(uintptr_t targetAddr, void* hookFunc, const char* name) {
    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(targetAddr), 5, PAGE_EXECUTE_READWRITE, &oldProt)) {
        LogMsg("ERROR: VirtualProtect failed for %s at 0x%08X", name, targetAddr);
        return false;
    }
    uint8_t* p = reinterpret_cast<uint8_t*>(targetAddr);
    int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(hookFunc) - (targetAddr + 5));
    p[0] = 0xE9;
    std::memcpy(p + 1, &rel, 4);
    VirtualProtect(reinterpret_cast<void*>(targetAddr), 5, oldProt, &oldProt);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    LogMsg("Hooked %s at 0x%08X -> %p", name, targetAddr, hookFunc);
    return true;
}

#ifdef W8_STEAM
// The Steam movie player allocates 12 bytes but initializes only the first
// eight. If DirectDraw mode setup fails, SetSurface(nullptr) leaves the
// last pointer untouched. A null surface selects the game's software blit.
static void* __fastcall InitMoviePlayer(void* player, void*) {
    std::memset(player, 0, 12);
    return player;
}

static void InstallMovieFix() {
    constexpr uintptr_t ctor = 0x005E2F90;
    const uint8_t signature[] = {
        0x8b,0xc1, 0xc7,0x00,0,0,0,0, 0xc7,0x40,0x04,0,0,0,0, 0xc3
    };
    if (std::memcmp(reinterpret_cast<const void*>(ctor), signature, sizeof(signature)) == 0)
        WriteJmpHook(ctor, reinterpret_cast<void*>(&InitMoviePlayer), "Bink player initialization");
    else
        LogMsg("Skipping movie fix: unknown player constructor");
}
#endif

static void InstallFontHooks() {
    // Verify we are inside Wiz8_v128.exe build 6735 (mprintf starts with 81 EC 10 04 00 00)
    const uint8_t* sig = reinterpret_cast<const uint8_t*>(ADDR_mprintf);
    if (sig[0] != 0x81 || sig[1] != 0xEC || sig[2] != 0x10 || sig[3] != 0x04) {
        LogMsg("WARNING: game signature mismatch at 0x%08X (%02X %02X %02X %02X); skipping hooks.",
               ADDR_mprintf, sig[0], sig[1], sig[2], sig[3]);
        return;
    }

    WriteJmpHook(ADDR_StringPixLengthArg,           reinterpret_cast<void*>(&Hook_StringPixLengthArg),           "StringPixLengthArg");
    WriteJmpHook(ADDR_StringNPixLength,             reinterpret_cast<void*>(&Hook_StringNPixLength),             "StringNPixLength");
    WriteJmpHook(ADDR_StringPixLength,              reinterpret_cast<void*>(&Hook_StringPixLength),              "StringPixLength");
    WriteJmpHook(ADDR_mprintf,                      reinterpret_cast<void*>(&Hook_mprintf),                      "mprintf");
    WriteJmpHook(ADDR_VarFindFontRightCoordinates,  reinterpret_cast<void*>(&Hook_VarFindFontRightCoordinates),  "VarFindFontRightCoordinates");
    WriteJmpHook(ADDR_VarFindFontCenterCoordinates, reinterpret_cast<void*>(&Hook_VarFindFontCenterCoordinates), "VarFindFontCenterCoordinates");
    WriteJmpHook(ADDR_gprintf,                      reinterpret_cast<void*>(&Hook_gprintf),                      "gprintf");
    WriteJmpHook(ADDR_gprintfDirty,                 reinterpret_cast<void*>(&Hook_gprintfDirty),                 "gprintfDirty");
    WriteJmpHook(ADDR_gprintf_buffer,               reinterpret_cast<void*>(&Hook_gprintf_buffer),               "gprintf_buffer");
    WriteJmpHook(ADDR_mprintf_buffer,               reinterpret_cast<void*>(&Hook_mprintf_buffer),               "mprintf_buffer");

    // CJK line-wrapping hooks (verify exact signatures before patching)
    const uint8_t* ulSig = reinterpret_cast<const uint8_t*>(ADDR_W8TextBuffer_UpdateLayout);
    if (ulSig[0] == 0x83 && ulSig[1] == 0xEC && ulSig[2] == 0x10 && ulSig[3] == 0x55) {
        WriteJmpHook(ADDR_W8TextBuffer_UpdateLayout, reinterpret_cast<void*>(&Hook_W8TextBuffer_UpdateLayout), "W8TextBuffer::UpdateLayout");
    } else {
        LogMsg("WARNING: W8TextBuffer::UpdateLayout signature mismatch; skipping wrap hook.");
    }

    const uint8_t* snSig = reinterpret_cast<const uint8_t*>(ADDR_ShowNotice_WordBreak);
    if (snSig[0] == 0x66 && snSig[1] == 0x3D && snSig[2] == 0x20 && snSig[3] == 0x00) {
        WriteJmpHook(ADDR_ShowNotice_WordBreak, reinterpret_cast<void*>(&Hook_ShowNotice_WordBreak), "ShowNotice::WordBreak");
    } else {
        LogMsg("WARNING: ShowNotice::WordBreak signature mismatch; skipping wrap hook.");
    }

    const uint8_t* mwtSig = reinterpret_cast<const uint8_t*>(ADDR_MeasureWrappedText);
    const uint8_t* dwtSig = reinterpret_cast<const uint8_t*>(ADDR_DrawWrappedText);
    if (mwtSig[0] == 0x81 && mwtSig[1] == 0xEC && mwtSig[2] == 0x1C && mwtSig[3] == 0x0A &&
        dwtSig[0] == 0x81 && dwtSig[1] == 0xEC && dwtSig[2] == 0xA0 && dwtSig[3] == 0x01) {
        WriteJmpHook(ADDR_MeasureWrappedText, reinterpret_cast<void*>(&Hook_MeasureWrappedText), "PortraitQuote::MeasureWrappedText");
        WriteJmpHook(ADDR_DrawWrappedText,    reinterpret_cast<void*>(&Hook_DrawWrappedText),    "PortraitQuote::DrawWrappedText");
    } else {
        LogMsg("WARNING: PortraitQuote Measure/DrawWrappedText signature mismatch (%02X %02X %02X %02X / %02X %02X %02X %02X); skipping bubble wrap hooks.",
               mwtSig[0], mwtSig[1], mwtSig[2], mwtSig[3], dwtSig[0], dwtSig[1], dwtSig[2], dwtSig[3]);
    }

    // NPC dialogue keyword list display localization + multi-line wrapping hooks
    const uint8_t* callCtorSig = reinterpret_cast<const uint8_t*>(ADDR_DialogTextArea_CallEntryCtor);
    const uint8_t* dtorSig     = reinterpret_cast<const uint8_t*>(ADDR_W8DialogTextEntry_Dtor);
    const uint8_t* copySig     = reinterpret_cast<const uint8_t*>(ADDR_W8TextBuffer_CopyTextTo);
    const uint8_t* sdSig       = reinterpret_cast<const uint8_t*>(ADDR_DialogTextArea_ScrollDown);
    const uint8_t* htSig       = reinterpret_cast<const uint8_t*>(ADDR_DialogTextArea_HitTestEntry);
    const uint8_t* usSig       = reinterpret_cast<const uint8_t*>(ADDR_DialogTextArea_UpdateSelPt);
    if (callCtorSig[0] == 0xE8 && callCtorSig[1] == 0xDA && callCtorSig[2] == 0xF8 &&
        dtorSig[0] == 0xC7 && dtorSig[1] == 0x01 && dtorSig[2] == W8_ADDR(0xE4, 0x94) && dtorSig[3] == W8_ADDR(0xF7, 0xF8) &&
        copySig[0] == 0x8B && copySig[1] == 0x41 && copySig[2] == 0x34 && copySig[3] == 0x8B) {
        DWORD oldProt = 0;
        if (VirtualProtect(reinterpret_cast<void*>(ADDR_DialogTextArea_CallEntryCtor), 5, PAGE_EXECUTE_READWRITE, &oldProt)) {
            uint8_t* p = reinterpret_cast<uint8_t*>(ADDR_DialogTextArea_CallEntryCtor);
            int32_t rel = static_cast<int32_t>(
                reinterpret_cast<uintptr_t>(&Hook_CreateDialogTextEntry) - (ADDR_DialogTextArea_CallEntryCtor + 5));
            p[0] = 0xE8; // preserve CALL instruction
            std::memcpy(p + 1, &rel, 4);
            VirtualProtect(reinterpret_cast<void*>(ADDR_DialogTextArea_CallEntryCtor), 5, oldProt, &oldProt);
            FlushInstructionCache(GetCurrentProcess(), p, 5);
            LogMsg("Hooked W8DialogTextArea::AddEntry->EntryCtor CALL at 0x%08X -> %p",
                   ADDR_DialogTextArea_CallEntryCtor, &Hook_CreateDialogTextEntry);
        }
        WriteJmpHook(ADDR_W8DialogTextEntry_Dtor, reinterpret_cast<void*>(&Hook_W8DialogTextEntry_Dtor), "W8DialogTextEntry::~dtor");
        WriteJmpHook(ADDR_W8TextBuffer_CopyTextTo, reinterpret_cast<void*>(&Hook_W8TextBuffer_CopyTextTo), "W8TextBuffer::CopyTextTo");
        // Widen W8NpcDialogueTextController::text_area right edge from 118px to 134px
        auto patchCall5 = [](uintptr_t site, void* target, const char* label) {
            const uint8_t* sig = reinterpret_cast<const uint8_t*>(site);
            if (sig[0] != 0xE8) return;
            DWORD oldP = 0;
            if (VirtualProtect(reinterpret_cast<void*>(site), 5, PAGE_EXECUTE_READWRITE, &oldP)) {
                uint8_t* p = reinterpret_cast<uint8_t*>(site);
                int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
                std::memcpy(p + 1, &rel, 4);
                VirtualProtect(reinterpret_cast<void*>(site), 5, oldP, &oldP);
                FlushInstructionCache(GetCurrentProcess(), p, 5);
                LogMsg("Hooked %s CALL at 0x%08X -> %p", label, site, target);
            }
        };
        patchCall5(ADDR_NpcCtrl_CallCfgCtor,     reinterpret_cast<void*>(&Hook_NpcKeywordArea_Configure), "NpcCtrl::ctor->Configure");
        patchCall5(ADDR_NpcCtrl_CallCfgExpand,   reinterpret_cast<void*>(&Hook_NpcKeywordArea_Configure), "NpcCtrl::Expand->Configure");
        patchCall5(ADDR_NpcCtrl_CallCfgCollapse, reinterpret_cast<void*>(&Hook_NpcKeywordArea_Configure), "NpcCtrl::Collapse->Configure");
        if (sdSig[0] == 0x83 && sdSig[1] == 0xEC && sdSig[2] == 0x0C &&
            htSig[0] == 0x51 && htSig[1] == 0x53 && htSig[2] == 0x55 &&
            usSig[0] == 0x83 && usSig[1] == 0xEC && usSig[2] == 0x0C) {
            WriteJmpHook(ADDR_DialogTextArea_ScrollDown,   reinterpret_cast<void*>(&Hook_DialogTextArea_ScrollDown),             "W8DialogTextArea::ScrollDown");
            WriteJmpHook(ADDR_DialogTextArea_HitTestEntry, reinterpret_cast<void*>(&Hook_DialogTextArea_HitTestEntry),           "W8DialogTextArea::HitTestEntry");
            WriteJmpHook(ADDR_DialogTextArea_UpdateSelPt,  reinterpret_cast<void*>(&Hook_DialogTextArea_UpdateSelectionFromPoint),"W8DialogTextArea::UpdateSelectionFromPoint");
        }
    } else {
        LogMsg("WARNING: Keyword list hook signature mismatch; skipping keyword list hooks.");
    }

    // NSF NPC script UTF-8 hooks
    const uint8_t* nsfSig = reinterpret_cast<const uint8_t*>(ADDR_ReadNpcSubquote);
    if (nsfSig[0] == 0x25 && nsfSig[1] == 0xFF && nsfSig[2] == 0xFF && nsfSig[3] == 0x00) {
        WriteJmpHook(ADDR_ReadNpcSubquote, reinterpret_cast<void*>(&Hook_ReadNpcSubquote), "ReadNpcScriptQuote::Subquote");
        DWORD oldProt = 0;
        if (VirtualProtect(reinterpret_cast<void*>(ADDR_IAT_swprintf), 4, PAGE_READWRITE, &oldProt)) {
            *reinterpret_cast<Swprintf_t*>(ADDR_IAT_swprintf) = &Hook_Swprintf;
            VirtualProtect(reinterpret_cast<void*>(ADDR_IAT_swprintf), 4, oldProt, &oldProt);
            LogMsg("Hooked IAT swprintf at 0x%08X -> %p", ADDR_IAT_swprintf, &Hook_Swprintf);
        }
    } else {
        LogMsg("WARNING: ReadNpcScriptQuote signature mismatch; skipping NSF UTF-8 hook.");
    }

#ifdef W8_STEAM
    LogMsg("Steam text module initialized");
#else
    InstallQoLFixes();
    LogMsg("All Font + CJK wrap + NSF UTF-8 + QoL hooks installed! FontFace=%ls JournalFace=%ls", g_fontFace, g_journalFace);
#endif
}

// ---------------------------------------------------------------------------
// Optional Runtime Diagnostics (enabled ONLY when [Debug] DiagTrace=1)
// Traces startup mouse/cursor state + exit sound/exception/process calls.
// ---------------------------------------------------------------------------
#ifndef W8_STEAM
static CRITICAL_SECTION g_diagCS;
static bool             g_diagCSInit     = false;
static FILE*            g_diagFile       = nullptr;
static DWORD            g_diagStartTick  = 0;
static volatile LONG    g_diagStop       = 0;
static volatile LONG    g_diagVehCount   = 0;
static volatile LONG    g_diagShowCurCnt = 0;
static PVOID            g_diagVehHandle  = nullptr;
static uint8_t*         g_diagTrampPool  = nullptr;
static size_t           g_diagTrampOff   = 0;

static void DiagLog(const char* fmt, ...) {
    if (!g_diagTrace || !g_diagCSInit) return;
    EnterCriticalSection(&g_diagCS);
    if (!g_diagFile) {
        fopen_s(&g_diagFile, "wiz8_zh_tw_diag.log", "w");
    }
    if (g_diagFile) {
        DWORD dt = GetTickCount() - g_diagStartTick;
        fprintf(g_diagFile, "[+%06lu ms][tid=%lu] ", dt, GetCurrentThreadId());
        va_list ap;
        va_start(ap, fmt);
        vfprintf(g_diagFile, fmt, ap);
        va_end(ap);
        fprintf(g_diagFile, "\n");
        fflush(g_diagFile);
    }
    LeaveCriticalSection(&g_diagCS);
}

static void FormatCaller(void* addr, char* out, size_t outCap) {
    if (!addr) {
        sprintf_s(out, outCap, "0x00000000");
        return;
    }
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(addr), &hm) && hm) {
        char path[MAX_PATH] = {};
        if (GetModuleFileNameA(hm, path, MAX_PATH) > 0) {
            const char* base = strrchr(path, '\\');
            base = base ? (base + 1) : path;
            uintptr_t rva = reinterpret_cast<uintptr_t>(addr) - reinterpret_cast<uintptr_t>(hm);
            sprintf_s(out, outCap, "%s+0x%06X", base, static_cast<unsigned int>(rva));
            return;
        }
    }
    sprintf_s(out, outCap, "0x%p", addr);
}

static void* InstallStdApiHook(const char* dllName, const char* funcName, void* detourFunc) {
    HMODULE hm = GetModuleHandleA(dllName);
    if (!hm) return nullptr;
    uint8_t* target = reinterpret_cast<uint8_t*>(GetProcAddress(hm, funcName));
    if (!target) return nullptr;

    // Follow up to 2 indirect JMP stubs (FF 25 [ptr] or E9 rel32) used by Win11 forwarders
    for (int hop = 0; hop < 2; ++hop) {
        if (target[0] == 0xFF && target[1] == 0x25) {
            uint8_t** slot = *reinterpret_cast<uint8_t***>(target + 2);
            if (slot && *slot) target = *slot;
        } else if (target[0] == 0xE9) {
            int32_t rel = *reinterpret_cast<int32_t*>(target + 1);
            target = target + 5 + rel;
        } else {
            break;
        }
    }

    // Only patch standard 5-byte Win32 hotpatch prologue: 8B FF 55 8B EC
    if (!(target[0] == 0x8B && target[1] == 0xFF && target[2] == 0x55 && target[3] == 0x8B && target[4] == 0xEC)) {
        char loc[96];
        FormatCaller(target, loc, sizeof(loc));
        DiagLog("DIAG hook skip %s!%s (%s): bytes=%02X %02X %02X %02X %02X %02X",
                dllName, funcName, loc, target[0], target[1], target[2], target[3], target[4], target[5]);
        return nullptr;
    }

    if (!g_diagTrampPool) {
        g_diagTrampPool = reinterpret_cast<uint8_t*>(
            VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        g_diagTrampOff = 0;
    }
    if (!g_diagTrampPool || g_diagTrampOff + 16 > 4096) return nullptr;

    uint8_t* tramp = g_diagTrampPool + g_diagTrampOff;
    g_diagTrampOff += 16;

    std::memcpy(tramp, target, 5);
    tramp[5] = 0xE9;
    int32_t backRel = static_cast<int32_t>((target + 5) - (tramp + 10));
    std::memcpy(tramp + 6, &backRel, 4);

    DWORD oldProt = 0;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt)) return nullptr;
    target[0] = 0xE9;
    int32_t fwdRel = static_cast<int32_t>(reinterpret_cast<uint8_t*>(detourFunc) - (target + 5));
    std::memcpy(target + 1, &fwdRel, 4);
    VirtualProtect(target, 5, oldProt, &oldProt);
    FlushInstructionCache(GetCurrentProcess(), target, 5);

    char loc[96];
    FormatCaller(target, loc, sizeof(loc));
    DiagLog("DIAG hooked %s!%s (%s)", dllName, funcName, loc);
    return tramp;
}

using ShowCursor_t          = int  (WINAPI*)(BOOL);
using MessageBeep_t         = BOOL (WINAPI*)(UINT);
using MessageBoxA_t         = int  (WINAPI*)(HWND, LPCSTR, LPCSTR, UINT);
using MessageBoxW_t         = int  (WINAPI*)(HWND, LPCWSTR, LPCWSTR, UINT);
using PlaySoundA_t          = BOOL (WINAPI*)(LPCSTR, HMODULE, DWORD);
using PlaySoundW_t          = BOOL (WINAPI*)(LPCWSTR, HMODULE, DWORD);
using CreateProcessA_t      = BOOL (WINAPI*)(LPCSTR, LPSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCSTR, LPSTARTUPINFOA, LPPROCESS_INFORMATION);
using CreateProcessW_t      = BOOL (WINAPI*)(LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION);
using PostQuitMessage_t     = void (WINAPI*)(int);
using ExitProcess_t         = void (WINAPI*)(UINT);
using SetForegroundWindow_t = BOOL (WINAPI*)(HWND);

static ShowCursor_t          g_origShowCursor          = nullptr;
static MessageBeep_t         g_origMessageBeep         = nullptr;
static MessageBoxA_t         g_origMessageBoxA         = nullptr;
static MessageBoxW_t         g_origMessageBoxW         = nullptr;
static PlaySoundA_t          g_origPlaySoundA          = nullptr;
static PlaySoundW_t          g_origPlaySoundW          = nullptr;
static CreateProcessA_t      g_origCreateProcessA      = nullptr;
static CreateProcessW_t      g_origCreateProcessW      = nullptr;
static PostQuitMessage_t     g_origPostQuitMessage     = nullptr;
static ExitProcess_t         g_origExitProcess         = nullptr;
static SetForegroundWindow_t g_origSetForegroundWindow = nullptr;

static int WINAPI Diag_ShowCursor(BOOL bShow) {
    int ret = g_origShowCursor(bShow);
    LONG n = InterlockedIncrement(&g_diagShowCurCnt);
    if (n <= 60 || (GetTickCount() - g_diagStartTick) < 25000) {
        char caller[96];
        FormatCaller(_ReturnAddress(), caller, sizeof(caller));
        DiagLog("ShowCursor(%d) -> %d  caller=%s", bShow ? 1 : 0, ret, caller);
    }
    return ret;
}

static BOOL WINAPI Diag_MessageBeep(UINT uType) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("!!! MessageBeep(0x%08X)  caller=%s", uType, caller);
    return g_origMessageBeep(uType);
}

static int WINAPI Diag_MessageBoxA(HWND h, LPCSTR text, LPCSTR cap, UINT type) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("!!! MessageBoxA(hwnd=%p, type=0x%X, cap=\"%.60s\", text=\"%.80s\") caller=%s",
            h, type, cap ? cap : "", text ? text : "", caller);
    return g_origMessageBoxA(h, text, cap, type);
}

static int WINAPI Diag_MessageBoxW(HWND h, LPCWSTR text, LPCWSTR cap, UINT type) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("!!! MessageBoxW(hwnd=%p, type=0x%X, cap=\"%.60ls\", text=\"%.80ls\") caller=%s",
            h, type, cap ? cap : L"", text ? text : L"", caller);
    return g_origMessageBoxW(h, text, cap, type);
}

static BOOL WINAPI Diag_PlaySoundA(LPCSTR pszSound, HMODULE hmod, DWORD fdwSound) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("!!! PlaySoundA(sound=%s, flags=0x%lX) caller=%s",
            (pszSound && reinterpret_cast<uintptr_t>(pszSound) > 0xFFFF) ? pszSound : "<atom/null>",
            fdwSound, caller);
    return g_origPlaySoundA(pszSound, hmod, fdwSound);
}

static BOOL WINAPI Diag_PlaySoundW(LPCWSTR pszSound, HMODULE hmod, DWORD fdwSound) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("!!! PlaySoundW(sound=%ls, flags=0x%lX) caller=%s",
            (pszSound && reinterpret_cast<uintptr_t>(pszSound) > 0xFFFF) ? pszSound : L"<atom/null>",
            fdwSound, caller);
    return g_origPlaySoundW(pszSound, hmod, fdwSound);
}

static BOOL WINAPI Diag_CreateProcessA(
    LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
    BOOL inh, DWORD flags, LPVOID env, LPCSTR cwd, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("!!! CreateProcessA(app=\"%.80s\", cmd=\"%.120s\") caller=%s",
            app ? app : "", cmd ? cmd : "", caller);
    return g_origCreateProcessA(app, cmd, pa, ta, inh, flags, env, cwd, si, pi);
}

static BOOL WINAPI Diag_CreateProcessW(
    LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
    BOOL inh, DWORD flags, LPVOID env, LPCWSTR cwd, LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi)
{
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("!!! CreateProcessW(app=\"%.80ls\", cmd=\"%.120ls\") caller=%s",
            app ? app : L"", cmd ? cmd : L"", caller);
    return g_origCreateProcessW(app, cmd, pa, ta, inh, flags, env, cwd, si, pi);
}

static void WINAPI Diag_PostQuitMessage(int code) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("PostQuitMessage(%d) caller=%s", code, caller);
    g_origPostQuitMessage(code);
}

static void WINAPI Diag_ExitProcess(UINT code) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    DiagLog("ExitProcess(%u) caller=%s", code, caller);
    g_origExitProcess(code);
}

static BOOL WINAPI Diag_SetForegroundWindow(HWND h) {
    char caller[96];
    FormatCaller(_ReturnAddress(), caller, sizeof(caller));
    char cls[48] = {};
    if (h) GetClassNameA(h, cls, sizeof(cls));
    DiagLog("SetForegroundWindow(hwnd=%p cls=\"%s\") caller=%s", h, cls, caller);
    return g_origSetForegroundWindow(h);
}

static LONG CALLBACK DiagVehHandler(PEXCEPTION_POINTERS ep) {
    if (!ep || !ep->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    // Skip harmless debug/thread-naming notifications
    if (code == 0x406D1388u || code == 0x40010006u || code == 0x4001000Au) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    LONG n = InterlockedIncrement(&g_diagVehCount);
    if (n <= 40) {
        char loc[96];
        FormatCaller(ep->ExceptionRecord->ExceptionAddress, loc, sizeof(loc));
        if (code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2) {
            DiagLog("!!! VEH #%ld: ACCESS_VIOLATION at %s (%s addr=0x%08lX)",
                    n, loc,
                    ep->ExceptionRecord->ExceptionInformation[0] ? "WRITE" : "READ",
                    static_cast<unsigned long>(ep->ExceptionRecord->ExceptionInformation[1]));
        } else {
            DiagLog("!!! VEH #%ld: code=0x%08lX flags=0x%lX at %s",
                    n, code, ep->ExceptionRecord->ExceptionFlags, loc);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void TryInstallLateDiagHooks() {
    if (!g_origPlaySoundA) g_origPlaySoundA = reinterpret_cast<PlaySoundA_t>(InstallStdApiHook("winmm.dll", "PlaySoundA", &Diag_PlaySoundA));
    if (!g_origPlaySoundW) g_origPlaySoundW = reinterpret_cast<PlaySoundW_t>(InstallStdApiHook("winmm.dll", "PlaySoundW", &Diag_PlaySoundW));
    if (!g_origPlaySoundA) g_origPlaySoundA = reinterpret_cast<PlaySoundA_t>(InstallStdApiHook("winmmbase.dll", "PlaySoundA", &Diag_PlaySoundA));
    if (!g_origPlaySoundW) g_origPlaySoundW = reinterpret_cast<PlaySoundW_t>(InstallStdApiHook("winmmbase.dll", "PlaySoundW", &Diag_PlaySoundW));
}

static DWORD WINAPI DiagMonitorThread(LPVOID) {
    bool dumpedRuntimeBytes = false;
    bool lateHooksTried = false;
    HWND lastHwnd = nullptr;
    HWND lastFg   = nullptr;
    uint8_t lastAct = 0xFF, lastFull = 0xFF, lastSysVis = 0xFF, lastCurScene = 0xFF;
    void* lastSurf = reinterpret_cast<void*>(1);
    void* lastNode = reinterpret_cast<void*>(1);
    DWORD lastPeriodic = 0;

    for (int iter = 0; iter < 600 && !g_diagStop; ++iter) {
        DWORD now = GetTickCount() - g_diagStartTick;
        HWND ghWnd = *reinterpret_cast<HWND*>(0x00659AD4);
        uint8_t act      = *reinterpret_cast<uint8_t*>(0x006F0A50);
        uint8_t run      = *reinterpret_cast<uint8_t*>(0x006F0A48);
        uint8_t ign      = *reinterpret_cast<uint8_t*>(0x006511AC);
        uint8_t resz     = *reinterpret_cast<uint8_t*>(0x006511BE);
        uint8_t full     = *reinterpret_cast<uint8_t*>(0x00604039);
        uint8_t curScene = *reinterpret_cast<uint8_t*>(0x00604060);
        void*   mSurf    = *reinterpret_cast<void**>(0x00659A90);
        void*   cNode    = *reinterpret_cast<void**>(0x00659A9C);
        uint8_t sysVis   = *reinterpret_cast<uint8_t*>(0x00659ACC);
        int32_t curX     = *reinterpret_cast<int32_t*>(0x00654ED8);
        int32_t curY     = *reinterpret_cast<int32_t*>(0x00654EDC);

        HWND fg = GetForegroundWindow();
        if (ghWnd && !lateHooksTried) {
            lateHooksTried = true;
            TryInstallLateDiagHooks();
        }
        if (ghWnd && !dumpedRuntimeBytes) {
            dumpedRuntimeBytes = true;
            auto dump8 = [](const char* label, uintptr_t addr) {
                const uint8_t* p = reinterpret_cast<const uint8_t*>(addr);
                DiagLog("MEM %s @ 0x%08X: %02X %02X %02X %02X %02X %02X %02X %02X",
                        label, addr, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
            };
            dump8("WndProc",          0x004011E0);
            dump8("MouseHandler",     0x00401C90);
            dump8("SyncSystemCursor", 0x00428420);
            dump8("SyncCur_Hide",     0x0042859B);
            dump8("SyncCur_Show",     0x004285B7);
            dump8("SGPExit",          0x004017F0);
            DiagLog("MODS: Wiz8.dll=%p srDD_OpenGLa=%p ddraw=%p Mss32=%p winmm=%p",
                    GetModuleHandleA("Wiz8.dll"),
                    GetModuleHandleA("srDD_OpenGLa.dll"),
                    GetModuleHandleA("ddraw.dll"),
                    GetModuleHandleA("Mss32.dll"),
                    GetModuleHandleA("winmm.dll"));
        }

        bool changed = (ghWnd != lastHwnd || fg != lastFg || act != lastAct ||
                        full != lastFull || sysVis != lastSysVis || curScene != lastCurScene ||
                        mSurf != lastSurf || cNode != lastNode);
        bool periodic = (now < 30000 && (now - lastPeriodic >= 1000));
        if (changed || periodic) {
            lastHwnd = ghWnd; lastFg = fg; lastAct = act; lastFull = full;
            lastSysVis = sysVis; lastCurScene = curScene; lastSurf = mSurf; lastNode = cNode;
            if (periodic) lastPeriodic = now;

            POINT pt = {};
            GetCursorPos(&pt);
            CURSORINFO ci = {};
            ci.cbSize = sizeof(ci);
            GetCursorInfo(&ci);

            RECT cr = {};
            if (ghWnd && IsWindow(ghWnd)) {
                GetClientRect(ghWnd, &cr);
                ClientToScreen(ghWnd, reinterpret_cast<LPPOINT>(&cr.left));
                ClientToScreen(ghWnd, reinterpret_cast<LPPOINT>(&cr.right));
            }
            char fgCls[48] = {}, fgTitle[48] = {};
            if (fg) {
                GetClassNameA(fg, fgCls, sizeof(fgCls));
                GetWindowTextA(fg, fgTitle, sizeof(fgTitle));
            }
            DiagLog("STATE hwnd=%p fg=%p(%s|%s) act=%u run=%u ign=%u resz=%u full=%u cScn=%u mSurf=%p cNode=%p sysVis=%u cur=(%d,%d) os=(%ld,%ld) ci=%lu cli=(%ld,%ld,%ld,%ld)",
                    ghWnd, fg, fgCls, fgTitle, act, run, ign, resz, full, curScene,
                    mSurf, cNode, sysVis, curX, curY, pt.x, pt.y, ci.flags,
                    cr.left, cr.top, cr.right, cr.bottom);
        }
        Sleep(now < 35000 ? 250 : 1000);
    }
    return 0;
}

static void StartDiagTrace() {
    if (!g_diagTrace) return;
    InitializeCriticalSection(&g_diagCS);
    g_diagCSInit = true;
    g_diagStartTick = GetTickCount();
    DiagLog("=== DiagTrace started (PID=%lu) ===", GetCurrentProcessId());

    g_diagVehHandle = AddVectoredExceptionHandler(1, DiagVehHandler);

    g_origShowCursor          = reinterpret_cast<ShowCursor_t>(InstallStdApiHook("user32.dll", "ShowCursor", &Diag_ShowCursor));
    g_origMessageBeep         = reinterpret_cast<MessageBeep_t>(InstallStdApiHook("user32.dll", "MessageBeep", &Diag_MessageBeep));
    g_origMessageBoxA         = reinterpret_cast<MessageBoxA_t>(InstallStdApiHook("user32.dll", "MessageBoxA", &Diag_MessageBoxA));
    g_origMessageBoxW         = reinterpret_cast<MessageBoxW_t>(InstallStdApiHook("user32.dll", "MessageBoxW", &Diag_MessageBoxW));
    g_origSetForegroundWindow = reinterpret_cast<SetForegroundWindow_t>(InstallStdApiHook("user32.dll", "SetForegroundWindow", &Diag_SetForegroundWindow));
    g_origPostQuitMessage     = reinterpret_cast<PostQuitMessage_t>(InstallStdApiHook("user32.dll", "PostQuitMessage", &Diag_PostQuitMessage));
    g_origCreateProcessA      = reinterpret_cast<CreateProcessA_t>(InstallStdApiHook("kernel32.dll", "CreateProcessA", &Diag_CreateProcessA));
    g_origCreateProcessW      = reinterpret_cast<CreateProcessW_t>(InstallStdApiHook("kernel32.dll", "CreateProcessW", &Diag_CreateProcessW));
    g_origExitProcess         = reinterpret_cast<ExitProcess_t>(InstallStdApiHook("kernel32.dll", "ExitProcess", &Diag_ExitProcess));
    TryInstallLateDiagHooks();

    HANDLE hTh = CreateThread(nullptr, 0, DiagMonitorThread, nullptr, 0, nullptr);
    if (hTh) CloseHandle(hTh);
}

// ---------------------------------------------------------------------------
// cfagent1.28.dll Proxy Forwarding
// ---------------------------------------------------------------------------
static HMODULE g_origCFAgent = nullptr;
using DummyExport_t = int (__cdecl*)();

__declspec(dllexport) int __cdecl ExportedFunctionToGenerateLibFile() {
    if (g_origCFAgent) {
        auto fn = reinterpret_cast<DummyExport_t>(
            GetProcAddress(g_origCFAgent, "?ExportedFunctionToGenerateLibFile@@YAHXZ"));
        if (fn) return fn();
    }
    return 0;
}

#endif

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID lpvReserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        InitializeCriticalSection(&g_cacheCS);
        InitializeCriticalSection(&g_kwCS);
#ifdef W8_STEAM
        HMODULE game = GetModuleHandleW(nullptr);
        if (reinterpret_cast<uintptr_t>(game) != 0x400000) return FALSE;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(game);
        const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS*>(
            reinterpret_cast<const BYTE*>(game) + dos->e_lfanew);
        if (pe->FileHeader.TimeDateStamp != 0x3C26EEE6 ||
            pe->OptionalHeader.SizeOfImage != 0x409261 ||
            std::memcmp(reinterpret_cast<void*>(ADDR_mprintf), "\x81\xec\x10\x04", 4) != 0)
            return FALSE;
        // Renderer modules may be unloaded on a display mode change.
        HMODULE pin;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(hinst), &pin)) return FALSE;
        LoadConfig(game);
        LoadKeywordDisplayMap(game);
        InstallMovieFix();
        InstallFontHooks();
#else
        LoadConfig(hinst);
        LogMsg("=== wiz8_zh_tw.dll attached ===");
        LoadKeywordDisplayMap(hinst);

        // Chain-load original cfagent1.28_orig.dll so Cosmic Forge Agent keeps working
        g_origCFAgent = LoadLibraryA("cfagent1.28_orig.dll");
        LogMsg("Loaded cfagent1.28_orig.dll: %p", g_origCFAgent);

        InstallFontHooks();
        StartDiagTrace();
#endif
    } else if (reason == DLL_PROCESS_DETACH) {
#ifndef W8_STEAM
        if (g_diagTrace) {
            InterlockedExchange(&g_diagStop, 1);
            DiagLog("=== DLL_PROCESS_DETACH lpvReserved=%p ===", lpvReserved);
            if (g_diagFile) {
                fclose(g_diagFile);
                g_diagFile = nullptr;
            }
        }
#endif
        if (g_logFile) {
            fclose(g_logFile);
            g_logFile = nullptr;
        }
        // Only tear down CS / private fonts on explicit FreeLibrary; during process exit
        // (lpvReserved != NULL) OS reclaims all resources safely without teardown races.
        if (!lpvReserved) {
            if (g_hPrivateFontJournal && g_hPrivateFontJournal != g_hPrivateFontMain) {
                RemoveFontMemResourceEx(g_hPrivateFontJournal);
            }
            if (g_hPrivateFontMain) {
                RemoveFontMemResourceEx(g_hPrivateFontMain);
            }
            DeleteCriticalSection(&g_kwCS);
            DeleteCriticalSection(&g_cacheCS);
        }
    }
    return TRUE;
}
