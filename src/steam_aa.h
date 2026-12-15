// W8GL uses the default double-buffered framebuffer. Keep one private
// framebuffer per active context and resolve it into the real back buffer.
namespace SteamAA {
struct Surface {
    GLuint fbo = 0, color = 0, depth = 0;
};
struct State {
    HGLRC context = nullptr;
    Surface main, half;
    int width = 0, height = 0, scale = 1, samples = 0;
    PFNGLGENFRAMEBUFFERSEXTPROC gen = nullptr;
    PFNGLBINDFRAMEBUFFEREXTPROC bind = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSEXTPROC status = nullptr;
    PFNGLFRAMEBUFFERRENDERBUFFEREXTPROC attach = nullptr;
    PFNGLGENRENDERBUFFERSEXTPROC genRB = nullptr;
    PFNGLBINDRENDERBUFFEREXTPROC bindRB = nullptr;
    PFNGLRENDERBUFFERSTORAGEEXTPROC storage = nullptr;
    PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC multi = nullptr;
    PFNGLBLITFRAMEBUFFEREXTPROC blit = nullptr;
    PFNGLDELETEFRAMEBUFFERSEXTPROC del = nullptr;
    PFNGLDELETERENDERBUFFERSEXTPROC delRB = nullptr;

    bool load() {
#define W8_GL(member, name) member = reinterpret_cast<decltype(member)>(wglGetProcAddress(name)); if (!member) return false
        W8_GL(gen, "glGenFramebuffersEXT");
        W8_GL(bind, "glBindFramebufferEXT");
        W8_GL(status, "glCheckFramebufferStatusEXT");
        W8_GL(attach, "glFramebufferRenderbufferEXT");
        W8_GL(genRB, "glGenRenderbuffersEXT");
        W8_GL(bindRB, "glBindRenderbufferEXT");
        W8_GL(storage, "glRenderbufferStorageEXT");
        W8_GL(multi, "glRenderbufferStorageMultisampleEXT");
        W8_GL(blit, "glBlitFramebufferEXT");
        W8_GL(del, "glDeleteFramebuffersEXT");
        W8_GL(delRB, "glDeleteRenderbuffersEXT");
#undef W8_GL
        return true;
    }

    void release(Surface& s) {
        if (s.fbo) del(1, &s.fbo);
        if (s.color) delRB(1, &s.color);
        if (s.depth) delRB(1, &s.depth);
        s = {};
    }

    bool allocate(Surface& s, int factor, int count, bool depth) {
        gen(1, &s.fbo);
        if (!s.fbo) return false;
        bind(GL_FRAMEBUFFER, s.fbo);
        auto buffer = [&](GLuint& id, GLenum format, GLenum slot) {
            genRB(1, &id);
            bindRB(GL_RENDERBUFFER, id);
            if (count) multi(GL_RENDERBUFFER, count, format, width*factor, height*factor);
            else storage(GL_RENDERBUFFER, format, width*factor, height*factor);
            attach(GL_FRAMEBUFFER, slot, GL_RENDERBUFFER, id);
        };
        buffer(s.color, GL_RGBA8, GL_COLOR_ATTACHMENT0);
        if (depth) {
            buffer(s.depth, GL_DEPTH24_STENCIL8, GL_DEPTH_ATTACHMENT);
            attach(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, s.depth);
        }
        bindRB(GL_RENDERBUFFER, 0);
        return status(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }

    void start() {
        HGLRC current = wglGetCurrentContext();
        if (!current || context == current) return;
        *this = {};
        context = current;
        RECT r = {};
        if (!GetClientRect(WindowFromDC(wglGetCurrentDC()), &r) || !r.right || !r.bottom || !load()) {
            LogMsg("AA unavailable, using default framebuffer");
            return;
        }
        width = r.right;
        height = r.bottom;
        char mode[16] = {};
        GetEnvironmentVariableA("W8_AA", mode, sizeof(mode));
        if (!strcmp(mode, "SSAA2")) scale = 2;
        if (!strcmp(mode, "SSAA4")) scale = 4;
        if (!strcmp(mode, "MSAA4")) samples = 4;
        if (!strcmp(mode, "MSAA8")) samples = 8;
        GLint maxSamples = 0, maxSize = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxSize);
        if (samples > maxSamples) samples = maxSamples >= 4 ? 4 : 0;
        // Limit offscreen color + depth/stencil allocation on 32-bit Wine.
        while (scale > 1 && (width*scale > maxSize || height*scale > maxSize ||
               int64_t(width)*height*scale*scale > 32000000)) scale /= 2;
        if ((scale == 1 && samples == 0) || (scale == 4 && !allocate(half, 2, 0, false)) ||
            !allocate(main, scale, samples, true)) {
            bind(GL_FRAMEBUFFER, 0);
            release(main);
            release(half);
            scale = 1;
            samples = 0;
            LogMsg("AA %s unavailable, using default framebuffer", mode);
            return;
        }
        if (samples) glEnable(GL_MULTISAMPLE);
        glViewport(0, 0, width*scale, height*scale);
        glScissor(0, 0, width*scale, height*scale);
        LogMsg("AA %s: render=%dx%d output=%dx%d samples=%d max=%d", mode,
               width*scale,height*scale,width,height,samples,maxSamples);
    }

    void resolve() {
        GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        if (scissor) glDisable(GL_SCISSOR_TEST);
        // Two 2:1 bilinear passes average all sixteen samples in SSAA4.
        int factor = scale;
        if (half.fbo) {
            bind(GL_DRAW_FRAMEBUFFER, half.fbo);
            blit(0,0,width*4,height*4,0,0,width*2,height*2,GL_COLOR_BUFFER_BIT,GL_LINEAR);
            bind(GL_READ_FRAMEBUFFER, half.fbo);
            factor = 2;
        }
        bind(GL_DRAW_FRAMEBUFFER, 0);
        blit(0,0,width*factor,height*factor,0,0,width,height,GL_COLOR_BUFFER_BIT,
             samples ? GL_NEAREST : GL_LINEAR);
        bind(GL_FRAMEBUFFER, 0);
        if (scissor) glEnable(GL_SCISSOR_TEST);
    }
};
static State aa;

static void APIENTRY Viewport(GLint x, GLint y, GLsizei w, GLsizei h) {
    aa.start();
    int s = aa.scale;
    glViewport(x*s,y*s,w*s,h*s);
}
static void APIENTRY Scissor(GLint x, GLint y, GLsizei w, GLsizei h) {
    aa.start();
    int s = aa.scale;
    glScissor(x*s,y*s,w*s,h*s);
}
static void APIENTRY Clear(GLbitfield mask) {
    aa.start();
    glClear(mask);
}
static BOOL WINAPI Present(HDC dc) {
    if (!aa.main.fbo || aa.context != wglGetCurrentContext()) return SwapBuffers(dc);
    aa.resolve();
    BOOL ok = SwapBuffers(dc);
    aa.bind(GL_FRAMEBUFFER, aa.main.fbo);
    return ok;
}
static void APIENTRY Read(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* data) {
    bool active = aa.main.fbo && aa.context == wglGetCurrentContext();
    if (active) aa.resolve();
    glReadPixels(x,y,w,h,format,type,data);
    if (active) aa.bind(GL_FRAMEBUFFER, aa.main.fbo);
}
static void Install(HMODULE driver, HMODULE gl) {
    char mode[16] = {};
    DWORD n = GetEnvironmentVariableA("W8_AA", mode, sizeof(mode));
    if (!n || n >= sizeof(mode) || !strcmp(mode,"OFF")) return;
    ReplaceImport(driver, GetProcAddress(GetModuleHandleW(L"gdi32.dll"),"SwapBuffers"), (PROC)Present);
    ReplaceImport(driver, GetProcAddress(gl,"glViewport"), (PROC)Viewport);
    ReplaceImport(driver, GetProcAddress(gl,"glScissor"), (PROC)Scissor);
    ReplaceImport(driver, GetProcAddress(gl,"glClear"), (PROC)Clear);
    ReplaceImport(driver, GetProcAddress(gl,"glReadPixels"), (PROC)Read);
}
}
