// W8GL's first twenty interface textures are a row-major 5x4 grid.
// Keep the software image intact for copies, clipping and readback. Replace
// a pixel only while its final RGB still matches the software text pass.
namespace HDText {
static bool enabled;
struct Pixel {
    uint16_t expected, samples[4];
    bool valid;
};
static Pixel screen[480][640];
static bool rgb565;

static void expand(uint16_t c, BYTE* p) {
    p[0] = ((c >> (rgb565 ? 11 : 10)) & 31) << 3;
    p[1] = ((c >> 5) & (rgb565 ? 63 : 31)) << (rgb565 ? 2 : 3);
    p[2] = (c & 31) << 3;
}

static bool update(int width, int x, int y, int w, int h, GLenum type, const void* data) {
    if (!enabled || !data || type != GL_UNSIGNED_BYTE || (width != 128 && width != 256)) return false;
    GLint id, stride;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &id);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &stride);
    if (id < 2 || id > 21 || stride != 128 || x+w > 128 || y+h > 128) return false;
    int left = (id-2)%5*128, top = (id-2)/5*128;
    static BYTE tile[128][128][3], out[256][256][3];
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    if (width == 128) {
        // A first update may cover only part of a pre-existing tile.
        glPixelStorei(GL_PACK_ROW_LENGTH, 128);
        glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_PACK_SKIP_ROWS, 0);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE, tile);
        for (int r=0; r<h; ++r)
            memcpy(tile[y+r][x], static_cast<const BYTE*>(data)+384*r, 3*w);
        data = tile;
        x=y=0;
        w=h=128;
    }
    int matched=0, considered=0;
    for (int r=0; r<h; ++r) {
        auto src = static_cast<const BYTE*>(data)+384*r;
        for (int c=0; c<w; ++c, src+=3) {
            Pixel* p = top+y+r < 480 ? &screen[top+y+r][left+x+c] : nullptr;
            bool replace = p && p->valid;
            if (replace) {
                BYTE expected[3];
                expand(p->expected, expected);
                ++considered;
                for (int k=0;k<3;++k)
                    if ((src[k]&248) != (expected[k]&248)) replace=false;
                if (!replace) p->valid = false;
                matched += replace;
            }
            for (int i=0;i<4;++i) {
                BYTE* dst = out[2*r+i/2][2*c+i%2];
                if (replace) expand(p->samples[i], dst);
                else memcpy(dst, src, 3);
            }
        }
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 256);
    if (width == 128) {
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,256,256,0,GL_RGB,GL_UNSIGNED_BYTE,out);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    } else {
        glTexSubImage2D(GL_TEXTURE_2D,0,2*x,2*y,2*w,2*h,GL_RGB,GL_UNSIGNED_BYTE,out);
    }
    glPopClientAttrib();
    static int logs;
    if (considered && logs++<4) LogMsg("HD tile %d: %d/%d rgb565=%d",id,matched,considered,rgb565);
    return true;
}
}
