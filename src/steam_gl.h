#include <GL/gl.h>
#include <GL/glext.h>
#include "steam_text.h"

static bool g_fixTileEdges = true;
static int g_anisotropy = 8;
static bool g_crispUI = false;
static HGLRC filterContext = nullptr;
static GLfloat filterLimit = 1;

// GL_CLAMP blends with the default black border at a tile seam. With
// bilinear magnification this darkens both sides of each 128-pixel tile.
// Preserve GL_REPEAT for surfaces that deliberately wrap.
static void APIENTRY TextureParameter(GLenum target, GLenum name, GLint value) {
    if (target == GL_TEXTURE_2D && value == GL_CLAMP &&
        (name == GL_TEXTURE_WRAP_S || name == GL_TEXTURE_WRAP_T)) {
        value = GL_CLAMP_TO_EDGE;
        static bool logged = false;
        if (!logged) {
            LogMsg("OpenGL tile edges: GL_CLAMP_TO_EDGE");
            logged = true;
        }
    }
    glTexParameteri(target, name, value);
}

// W8GL uploads mip chains for world textures. Leave luminance maps and
// non-mipmapped images alone. Query the actual current context after startup.
static void APIENTRY Upload(GLenum target, GLint level, GLint internal, GLsizei w,
                           GLsizei h, GLint border, GLenum format, GLenum type, const void* data) {
    glTexImage2D(target, level, internal, w, h, border, format, type, data);
    if (target != GL_TEXTURE_2D || level != 1 || (format != GL_RGB && format != GL_RGBA)) return;
    // W8GL builds a mip chain even for the 128x128 RGB interface tiles.
    // Exclude them before the first draw, including tiles never updated.
    // The dimensions here are those of mip level 1.
    if (format == GL_RGB && w == 64 && h == 64) return;
    HGLRC current = wglGetCurrentContext();
    if (current && current != filterContext) {
        filterContext = current;
        filterLimit = 1;
        auto extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        if (extensions && std::strstr(extensions, "GL_EXT_texture_filter_anisotropic"))
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &filterLimit);
        LogMsg("OpenGL anisotropy: requested=%d max=%.0f", g_anisotropy, filterLimit);
    }
    if (filterLimit > 1) {
        glTexParameterf(target, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        filterLimit < g_anisotropy ? filterLimit : GLfloat(g_anisotropy));
    }
}

// The 640x480 software interface is uploaded as dirty rectangles into
// 128x128 tiles. Keep pixel glyphs sharp when magnifying these tiles.
static void APIENTRY Update(GLenum target, GLint level, GLint x, GLint y, GLsizei w,
                           GLsizei h, GLenum format, GLenum type, const void* data) {
    GLint width = 0, height = 0;
    if (target == GL_TEXTURE_2D && level == 0 && format == GL_RGB) {
        glGetTexLevelParameteriv(target, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(target, 0, GL_TEXTURE_HEIGHT, &height);
        if (width == height && HDText::update(width,x,y,w,h,type,data)) return;
    }
    glTexSubImage2D(target, level, x, y, w, h, format, type, data);
    if (!g_crispUI || width != 128 || height != 128) return;
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    static bool logged = false;
    if (!logged) {
        LogMsg("OpenGL UI: nearest magnification on dynamic RGB tiles");
        logged = true;
    }
}

static void ReplaceImport(HMODULE module, PROC original, PROC replacement) {
    if (!original) return;
    auto base = reinterpret_cast<BYTE*>(module);
    auto pe = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto dir = pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT];
    auto slots = reinterpret_cast<PROC*>(base + dir.VirtualAddress);
    for (size_t i = 0; i < dir.Size / sizeof(PROC); ++i) {
        if (slots[i] != original) continue;
        DWORD old;
        if (VirtualProtect(&slots[i], sizeof(PROC), PAGE_READWRITE, &old)) {
            slots[i] = replacement;
            VirtualProtect(&slots[i], sizeof(PROC), old, &old);
        }
        break;
    }
}

#include "steam_aa.h"
static void InstallQoLFixes();

// Steam 1.2.4 restores the outer window rectangle from this address when
// reactivating the renderer. Its /WINDOW mode ignores 3DVideo.CFG dimensions.
static constexpr uintptr_t ADDR_windowRect = 0x659610;
static void ConfigureWindow() {
    char size[32] = {};
    unsigned width, height;
    char extra;
    DWORD len = GetEnvironmentVariableA("W8_WINDOW_SIZE", size, sizeof(size));
    if (!len || len >= sizeof(size) || sscanf(size, "%ux%u%c", &width, &height, &extra) != 2 ||
        width < 640 || width > 4096 || height < 480 || height > 3072 ||
        width * 3 != height * 4 || *reinterpret_cast<BYTE*>(ADDR_g_fullscreen)) return;
    HWND hwnd = *reinterpret_cast<HWND*>(ADDR_ghWindow);
    if (width == 640) return;
    RECT rc = {0, 0, LONG(width), LONG(height)};
    if (!IsWindow(hwnd) || !AdjustWindowRect(&rc, GetWindowLongW(hwnd, GWL_STYLE), FALSE)) return;
    RECT work;
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) return;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int x = work.left + (work.right - work.left - w) / 2;
    int y = work.top + (work.bottom - work.top - h) / 2;
    if (x < work.left || y < work.top) {
        LogMsg("Window %ux%u exceeds work area, keeping original size", width, height);
        return;
    }
    if (SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE)) {
        GetWindowRect(hwnd, reinterpret_cast<RECT*>(ADDR_windowRect));
        static bool installed = false;
        if (!installed) {
            installed = true;
            InstallQoLFixes();
        }
        LogMsg("Window request %ux%u", width, height);
    }
}

extern "C" void* __cdecl srDDInitDevice(unsigned index) {
    static HMODULE driver = LoadLibraryW(L"W8GL.dll");
    if (!driver) return nullptr;
    auto init = reinterpret_cast<void* (__cdecl *)(unsigned)>(GetProcAddress(driver, "srDDInitDevice"));
    if (!init) return nullptr;
    auto gl = GetModuleHandleW(L"opengl32.dll");
    if (g_fixTileEdges) ReplaceImport(driver, GetProcAddress(gl, "glTexParameteri"), (PROC)TextureParameter);
    if (g_anisotropy > 1) ReplaceImport(driver, GetProcAddress(gl, "glTexImage2D"), (PROC)Upload);
    if (g_crispUI || HDText::enabled) ReplaceImport(driver, GetProcAddress(gl, "glTexSubImage2D"), (PROC)Update);
    SteamAA::Install(driver, gl);
    ConfigureWindow();
    return init(index);
}
