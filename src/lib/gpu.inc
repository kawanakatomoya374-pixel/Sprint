/* The renderer on a graphics card, through OpenGL 3.3 (included by gl_draw.inc).
 *
 * Nothing of OpenGL is needed to build: the window's module (lib_x11.c, lib_win32.c) opens the library, makes a context and hands over a
 * GlHost, and gpu_start() asks that for the functions. Without one, everything is drawn by the code of gl_draw.inc.
 *
 * Every picture (a gfx canvas or a Tex) may have a copy in graphics memory, its GTex. At least one of the two is up to date: `stale` says
 * that the copy is older than the pixels here, `ahead` that it is newer. What reads or writes pixels calls cpu_canvas() or cpu_tex() first; what
 * draws calls gpu_ready(). So programs may mix both freely, and only pay for what they do.
 *
 * The window is drawn as a canvas as well, with its rows bottom up like those of OpenGL's own window (`flip`), so that gl_FragCoord, the
 * derivatives and the winding are the same as in LÖVE. gpu_present() copies it to the window. A frame that begins by clearing everything is drawn
 * on the window itself (`home`), which saves that copy; when somebody wants to read it, or to draw with depth or stencil, it moves to its texture.
 *
 * Shapes, pictures and text that follow each other in the same state are collected and drawn at once (gpu_add, gpu_submit). */
typedef unsigned GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef ptrdiff_t GLptr;
#define GL_FNS(F) \
    F(void, Enable, (GLenum)) F(void, Disable, (GLenum)) F(const unsigned char *, GetString, (GLenum)) F(GLenum, GetError, (void)) F(void, GetIntegerv, (GLenum, GLint *)) \
    F(void, GenTextures, (GLsizei, GLuint *)) F(void, DeleteTextures, (GLsizei, const GLuint *)) F(void, BindTexture, (GLenum, GLuint)) F(void, ActiveTexture, (GLenum)) \
    F(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    F(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    F(void, TexParameteri, (GLenum, GLenum, GLint)) F(void, TexParameterf, (GLenum, GLenum, GLfloat)) F(void, GenerateMipmap, (GLenum)) \
    F(void, GetTexImage, (GLenum, GLint, GLenum, GLenum, void *)) F(void, PixelStorei, (GLenum, GLint)) \
    F(void, GenFramebuffers, (GLsizei, GLuint *)) F(void, DeleteFramebuffers, (GLsizei, const GLuint *)) F(void, BindFramebuffer, (GLenum, GLuint)) \
    F(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) F(void, FramebufferTextureLayer, (GLenum, GLenum, GLuint, GLint, GLint)) \
    F(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) F(GLenum, CheckFramebufferStatus, (GLenum)) \
    F(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) F(void, DrawBuffers, (GLsizei, const GLenum *)) F(void, ReadBuffer, (GLenum)) \
    F(void, GenRenderbuffers, (GLsizei, GLuint *)) F(void, DeleteRenderbuffers, (GLsizei, const GLuint *)) F(void, BindRenderbuffer, (GLenum, GLuint)) \
    F(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    F(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) F(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) F(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
    F(void, BlendEquationSeparate, (GLenum, GLenum)) F(void, StencilFunc, (GLenum, GLint, GLuint)) F(void, StencilOp, (GLenum, GLenum, GLenum)) F(void, StencilMask, (GLuint)) \
    F(void, DepthFunc, (GLenum)) F(void, DepthMask, (GLboolean)) F(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) F(void, CullFace, (GLenum)) F(void, FrontFace, (GLenum)) \
    F(void, PolygonMode, (GLenum, GLenum)) F(void, Clear, (GLbitfield)) F(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) F(void, ClearDepth, (double)) F(void, ClearStencil, (GLint)) F(void, ClearBufferfv, (GLenum, GLint, const GLfloat *)) F(void, ClearBufferiv, (GLenum, GLint, const GLint *)) \
    F(void, GenVertexArrays, (GLsizei, GLuint *)) F(void, BindVertexArray, (GLuint)) F(void, GenBuffers, (GLsizei, GLuint *)) F(void, DeleteBuffers, (GLsizei, const GLuint *)) \
    F(void, BindBuffer, (GLenum, GLuint)) F(void, BufferData, (GLenum, GLptr, const void *, GLenum)) F(void, EnableVertexAttribArray, (GLuint)) F(void, DisableVertexAttribArray, (GLuint)) \
    F(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) F(void, VertexAttribDivisor, (GLuint, GLuint)) F(void, VertexAttrib4fv, (GLuint, const GLfloat *)) \
    F(GLuint, CreateShader, (GLenum)) F(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) F(void, CompileShader, (GLuint)) F(void, GetShaderiv, (GLuint, GLenum, GLint *)) \
    F(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(void, DeleteShader, (GLuint)) F(GLuint, CreateProgram, (void)) F(void, AttachShader, (GLuint, GLuint)) \
    F(void, BindAttribLocation, (GLuint, GLuint, const char *)) F(void, LinkProgram, (GLuint)) F(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
    F(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(void, DeleteProgram, (GLuint)) F(void, UseProgram, (GLuint)) F(GLint, GetUniformLocation, (GLuint, const char *)) \
    F(void, GetActiveAttrib, (GLuint, GLuint, GLsizei, GLsizei *, GLint *, GLenum *, char *)) F(GLint, GetAttribLocation, (GLuint, const char *)) \
    F(void, Uniform1i, (GLint, GLint)) F(void, Uniform1f, (GLint, GLfloat)) \
    F(void, Uniform1fv, (GLint, GLsizei, const GLfloat *)) F(void, Uniform2fv, (GLint, GLsizei, const GLfloat *)) F(void, Uniform3fv, (GLint, GLsizei, const GLfloat *)) F(void, Uniform4fv, (GLint, GLsizei, const GLfloat *)) \
    F(void, Uniform1iv, (GLint, GLsizei, const GLint *)) F(void, Uniform2iv, (GLint, GLsizei, const GLint *)) F(void, Uniform3iv, (GLint, GLsizei, const GLint *)) F(void, Uniform4iv, (GLint, GLsizei, const GLint *)) \
    F(void, Uniform1uiv, (GLint, GLsizei, const GLuint *)) F(void, Uniform2uiv, (GLint, GLsizei, const GLuint *)) F(void, Uniform3uiv, (GLint, GLsizei, const GLuint *)) F(void, Uniform4uiv, (GLint, GLsizei, const GLuint *)) \
    F(void, UniformMatrix2fv, (GLint, GLsizei, GLboolean, const GLfloat *)) F(void, UniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat *)) F(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    F(void, UniformMatrix2x3fv, (GLint, GLsizei, GLboolean, const GLfloat *)) F(void, UniformMatrix3x2fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    F(void, UniformMatrix2x4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) F(void, UniformMatrix4x2fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    F(void, UniformMatrix3x4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) F(void, UniformMatrix4x3fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    F(void, DrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei)) F(void, DrawElementsInstanced, (GLenum, GLsizei, GLenum, const void *, GLsizei))
enum {
    X_TEXTURE_2D = 0xDE1, X_TEXTURE_3D = 0x806F, X_TEXTURE_2D_ARRAY = 0x8C1A, X_TEXTURE_CUBE = 0x8513, X_CUBE_FACE = 0x8515, X_TEXTURE0 = 0x84C0,
    X_FRAMEBUFFER = 0x8D40, X_READ_FB = 0x8CA8, X_DRAW_FB = 0x8CA9, X_RENDERBUFFER = 0x8D41, X_COLOR0 = 0x8CE0, X_DEPTH_AT = 0x8D00, X_STENCIL_AT = 0x8D20, X_DS_AT = 0x821A,
    X_COLOR = 0x1800, X_DEPTH = 0x1801, X_STENCIL = 0x1802, X_DEPTH_STENCIL = 0x84F9, X_DEPTH_COMPONENT = 0x1902, X_RGBA = 0x1908, X_BGRA = 0x80E1,
    X_UBYTE = 0x1401, X_UINT = 0x1405, X_FLOAT = 0x1406, X_8888_REV = 0x8367, X_F32_248 = 0x8DAD, X_ARRAY = 0x8892, X_ELEMENTS = 0x8893, X_STREAM = 0x88E0, X_STATIC = 0x88E4,
    X_NEAREST = 0x2600, X_LINEAR = 0x2601, X_SRGB_FB = 0x8DB9, X_BLEND = 0xBE2, X_DEPTH_TEST = 0xB71, X_STENCIL_TEST = 0xB90, X_SCISSOR_TEST = 0xC11, X_CULL = 0xB44,
    X_POINT_SIZE = 0x8642, X_SEAMLESS = 0x884F, X_FRAGMENT = 0x8B30, X_VERTEX = 0x8B31
};
struct GTex {
    struct GTex *prev, *next;
    Canvas *c;          /* whose copy it is: one of the two */
    Tex *t;
    GLuint id, rb;      /* rb: with several samples a pixel, what is drawn on; `id` gets it when it is read */
    int target, samples, ahead, stale, flip, unresolved, rb_old, has_set;
    int home;           /* 1: the pixels are in the window itself, not yet shown; 2: they were shown */
    unsigned serial;
    Sampler set;
};
typedef struct Fbo { GLuint id; unsigned key[MAX_TARGETS + 1]; int at[MAX_TARGETS + 1], n; } Fbo;
typedef struct GProg {
    GLuint id;
    unsigned gen;
    int model, proj, mvp, normal, screen, psize;
    float last[16 * 3 + 9 + 4 + 1];
    int have_last, natt, *loc[2], nunit;
    struct { char name[64]; int loc; } att[16];
    struct { int stage, slot, dim, shadow; } unit[32];      /* stage -1: the picture that is drawn */
} GProg;
typedef struct BVert { float x, y, z, u, v, l; uint8_t c[4]; } BVert;
struct GBuf { float *f; size_t n; uint32_t *idx; uint32_t top; GLuint id; unsigned gen; };      /* numbers of vertices, or vertex numbers, that are used again */
static struct Gpu {
    int on, check;
    unsigned gen, serial;
    GlHost host;
#define F(r, n, a) r (*n) a;
    GL_FNS(F)
#undef F
    char info[4][160];
    GTex *all;
    Fbo fbo[48];
    int nfbo, max_samples, at_home;      /* at_home: the window itself is bound to be drawn on */
    GLuint white[4], white_cmp[4], tmp[2], vao[2], vbo, ebo, vbos[MAX_ATTR], ebo2, prog, fb;
    struct { GLenum target; GLuint id; } bound[32];
    unsigned enabled;       /* the arrays that are on in vao[1] */
    int active;             /* the texture unit that calls go to */
    int dirty;              /* the state of the renderer has to be told again */
    int moved;              /* so has its target */
    Ren *was;
    GProg *plain[4];        /* without a shader: for each kind of picture */
    /* what is being collected */
    Ren *R;
    BVert *v;
    uint32_t *i;
    int nv, ni, capv, capi, prim;
    float size;
    GTex *tex;
    char err[1200];
} G;

static void gpu_check(const char *where) { if (G.check) for (GLenum e; (e = G.GetError()) != 0;) (void)fprintf(stderr, "OpenGL error 0x%x in %s\n", e, where); }
static void gpu_submit(void);
/* called before the state of a renderer or a picture changes: what was collected is drawn with the old one */
static void gpu_settle(void) { if (G.nv) gpu_submit(); }

/* ---- pictures ---- */
static const struct { GLenum in, fmt, type; } gl_fmt[F_COUNT] = {
    [F_RGBA8] = {0x8058, X_BGRA, X_8888_REV}, [F_SRGBA8] = {0x8C43, X_BGRA, X_8888_REV}, [F_R8] = {0x8229, X_BGRA, X_8888_REV}, [F_RG8] = {0x822B, X_BGRA, X_8888_REV},
    [F_LA8] = {0x8058, X_BGRA, X_8888_REV}, [F_RGBA4] = {0x8056, X_BGRA, X_8888_REV}, [F_RGB5A1] = {0x8057, X_RGBA, X_FLOAT}, [F_RGB565] = {0x8D62, X_RGBA, X_FLOAT},
    [F_RGB10A2] = {0x8059, X_RGBA, X_FLOAT}, [F_RG11B10F] = {0x8C3A, X_RGBA, X_FLOAT}, [F_R16] = {0x822A, X_RGBA, X_FLOAT}, [F_RG16] = {0x822C, X_RGBA, X_FLOAT},
    [F_RGBA16] = {0x805B, X_RGBA, X_FLOAT}, [F_R16F] = {0x822D, X_RGBA, X_FLOAT}, [F_RG16F] = {0x822F, X_RGBA, X_FLOAT}, [F_RGBA16F] = {0x881A, X_RGBA, X_FLOAT},
    [F_R32F] = {0x822E, X_RGBA, X_FLOAT}, [F_RG32F] = {0x8230, X_RGBA, X_FLOAT}, [F_RGBA32F] = {0x8814, X_RGBA, X_FLOAT},
    [F_STENCIL8] = {0x88F0, X_DEPTH_STENCIL, X_F32_248}, [F_DEPTH16] = {0x81A5, X_DEPTH_COMPONENT, X_FLOAT}, [F_DEPTH24] = {0x81A6, X_DEPTH_COMPONENT, X_FLOAT},
    [F_DEPTH32F] = {0x8CAC, X_DEPTH_COMPONENT, X_FLOAT}, [F_DEPTH24S8] = {0x88F0, X_DEPTH_STENCIL, X_F32_248}, [F_DEPTH32FS8] = {0x8CAD, X_DEPTH_STENCIL, X_F32_248}};
static int fmt_has_stencil(int f) { return f == F_STENCIL8 || f == F_DEPTH24S8 || f == F_DEPTH32FS8; }
static int gt_fmt(const GTex *g) { return g->t ? g->t->fmt : F_RGBA8; }
static int gt_w(const GTex *g) { return g->t ? g->t->w : g->c->w; }
static int gt_h(const GTex *g) { return g->t ? g->t->h : g->c->h; }

static void gpu_bind(int unit, GLenum target, GLuint id) {
    if (G.active != unit) { G.ActiveTexture(X_TEXTURE0 + (GLenum)unit); G.active = unit; }
    if (G.bound[unit].target == target && G.bound[unit].id == id) return;
    G.BindTexture(target, id);
    G.bound[unit].target = target; G.bound[unit].id = id;
}
static void gpu_fb(GLuint id) {
    if (G.at_home) { G.Enable(X_SRGB_FB); G.at_home = 0; } else if (G.fb == id) return;
    G.BindFramebuffer(X_FRAMEBUFFER, id);
    G.fb = id;
}
static GTex *gt_of(Canvas *c, Tex *t) {
    GTex **slot = c ? &c->gpu : &t->gpu;
    if (*slot) return *slot;
    static const GLenum target[4] = {X_TEXTURE_2D, X_TEXTURE_2D_ARRAY, X_TEXTURE_CUBE, X_TEXTURE_3D};
    GTex *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    g->c = c; g->t = t; g->stale = 1; g->serial = ++G.serial;
    g->target = (int)(c ? X_TEXTURE_2D : target[t->dim]);
    g->next = G.all;
    if (G.all) G.all->prev = g;
    G.all = g;
    return *slot = g;
}
static void fbo_forget(unsigned serial) {      /* those that contain this picture */
    for (int i = 0; i < G.nfbo; i++) {
        int has = 0;
        for (int k = 0; k <= MAX_TARGETS; k++) has |= G.fbo[i].key[k] == serial;
        if (!has) continue;
        if (G.fb == G.fbo[i].id) gpu_fb(0);
        G.DeleteFramebuffers(1, &G.fbo[i].id);
        G.fbo[i--] = G.fbo[--G.nfbo];
        G.moved = 1;
    }
}
void gpu_drop(GTex *g) {
    if (G.on) {
        if (G.tex == g) gpu_settle();
        fbo_forget(g->serial);
        for (int i = 0; i < 32; i++) if (G.bound[i].id == g->id) G.bound[i].id = 0;      /* deleting unbinds */
        if (g->id) G.DeleteTextures(1, &g->id);
        if (g->rb) G.DeleteRenderbuffers(1, &g->rb);
    }
    if (g->prev) g->prev->next = g->next; else G.all = g->next;
    if (g->next) g->next->prev = g->prev;
    free(g);
}
/* one level of a picture between here and there; up: from here */
static int gpu_move(GTex *g, int l, int up) {
    const Tex *t = g->t;
    const int f = gt_fmt(g), store = t ? t->store : ST_ARGB;
    const int w = t ? t->lv[l].w : g->c->w, h = t ? t->lv[l].h : g->c->h, d = t ? t->lv[l].d : 1;
    const size_t at = t ? t->lv[l].at : 0, face = (size_t)w * (size_t)h;
    uint32_t *px = t ? t->u.px : g->c->px, *tmp = NULL;
    const int pack = gl_fmt[f].fmt == X_DEPTH_STENCIL;
    if (g->flip || pack) { if (!(tmp = malloc(face * (size_t)d * (pack ? 8 : 4)))) return 1; }
    const GLenum fmt = gl_fmt[f].fmt, type = gl_fmt[f].type;
    void *p = tmp ? (void *)tmp : store == ST_ARGB ? (void *)(px + at) : (void *)(t->u.f + at * (store == ST_FLOAT ? 4 : 1));
    if (up) {
        if (pack) for (size_t i = 0; i < face * (size_t)d; i++) { memcpy(&tmp[2 * i], &t->z[at + i], 4); tmp[2 * i + 1] = t->s[at + i]; }
        else if (g->flip) for (int y = 0; y < h; y++) memcpy(tmp + (size_t)(h - 1 - y) * (size_t)w, px + (size_t)y * (size_t)w, (size_t)w * 4);
        if (g->target == X_TEXTURE_CUBE) for (int k = 0; k < 6; k++)
            G.TexImage2D(X_CUBE_FACE + (GLenum)k, l, (GLint)gl_fmt[f].in, w, h, 0, fmt, type, (const uint8_t *)p + (size_t)k * face * (store == ST_FLOAT ? 16 : pack ? 8 : 4));
        else if (g->target == X_TEXTURE_2D) G.TexImage2D(X_TEXTURE_2D, l, (GLint)gl_fmt[f].in, w, h, 0, fmt, type, p);
        else G.TexImage3D((GLenum)g->target, l, (GLint)gl_fmt[f].in, w, h, d, 0, fmt, type, p);
    } else {
        if (g->target == X_TEXTURE_CUBE) for (int k = 0; k < 6; k++) G.GetTexImage(X_CUBE_FACE + (GLenum)k, l, fmt, type, (uint8_t *)p + (size_t)k * face * (store == ST_FLOAT ? 16 : pack ? 8 : 4));
        else G.GetTexImage((GLenum)g->target, l, fmt, type, p);
        if (pack) for (size_t i = 0; i < face * (size_t)d; i++) { if (f != F_STENCIL8) memcpy(&t->z[at + i], &tmp[2 * i], 4); t->s[at + i] = (uint8_t)tmp[2 * i + 1]; }
        else if (g->flip) for (int y = 0; y < h; y++) memcpy(px + (size_t)y * (size_t)w, tmp + (size_t)(h - 1 - y) * (size_t)w, (size_t)w * 4);
    }
    free(tmp);
    return 0;
}
static const GLenum both_at[2] = {X_DEPTH_AT, X_DS_AT};
static void fbo_attach(GLenum fb, GLenum at, const GTex *g, int z, int l, int rb) {
    if (rb) G.FramebufferRenderbuffer(fb, at, X_RENDERBUFFER, g->rb);
    else if (g->target == X_TEXTURE_2D) G.FramebufferTexture2D(fb, at, X_TEXTURE_2D, g->id, l);
    else if (g->target == X_TEXTURE_CUBE) G.FramebufferTexture2D(fb, at, X_CUBE_FACE + (GLenum)z, g->id, l);
    else G.FramebufferTextureLayer(fb, at, g->id, l, z);
}
/* between a picture and its samples */
static void gpu_blit(GTex *g, int to_rb) {
    const int deep = g->t && g->t->store == ST_DEPTH, st = fmt_has_stencil(gt_fmt(g)), w = gt_w(g), h = gt_h(g);
    const GLenum at = deep ? both_at[st] : X_COLOR0;
    G.BindFramebuffer(X_READ_FB, G.tmp[0]); G.BindFramebuffer(X_DRAW_FB, G.tmp[1]);
    fbo_attach(X_READ_FB, at, g, 0, 0, !to_rb); fbo_attach(X_DRAW_FB, at, g, 0, 0, to_rb);
    const GLenum no = deep ? 0 : X_COLOR0;
    G.DrawBuffers(1, &no); G.ReadBuffer(no);
    G.Disable(X_SCISSOR_TEST); G.Disable(X_SRGB_FB);
    G.ColorMask(1, 1, 1, 1); G.DepthMask(1); G.StencilMask(0xFFFFFFFFu);
    G.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, deep ? 0x100u | (st ? 0x400u : 0u) : 0x4000u, X_NEAREST);
    G.FramebufferRenderbuffer(X_READ_FB, at, X_RENDERBUFFER, 0); G.FramebufferRenderbuffer(X_DRAW_FB, at, X_RENDERBUFFER, 0);
    G.Enable(X_SCISSOR_TEST); G.Enable(X_SRGB_FB);
    G.fb = 0; G.at_home = 0;
    G.BindFramebuffer(X_FRAMEBUFFER, 0);
    G.dirty = G.moved = 1;
    gpu_check("blit");
}
/* from the window itself to the texture */
static int gpu_leave(GTex *g) {
    const int shown = g->home == 2;
    g->home = 0;
    if (!g->id) {      /* (what is there does not matter, only the size) */
        G.GenTextures(1, &g->id);
        gpu_bind(0, (GLenum)g->target, g->id);
        G.TexParameteri((GLenum)g->target, 0x813D, 0);
        if (gpu_move(g, 0, 1)) return 1;
    }
    G.BindFramebuffer(X_READ_FB, 0); G.BindFramebuffer(X_DRAW_FB, G.tmp[1]);
    fbo_attach(X_DRAW_FB, X_COLOR0, g, 0, 0, 0);
    const GLenum to = X_COLOR0;
    G.DrawBuffers(1, &to); G.ReadBuffer(shown ? 0x404 : 0x405);
    G.Disable(X_SCISSOR_TEST); G.Disable(X_SRGB_FB);
    G.ColorMask(1, 1, 1, 1);
    G.BlitFramebuffer(0, 0, g->c->w, g->c->h, 0, 0, g->c->w, g->c->h, 0x4000, X_NEAREST);
    G.ReadBuffer(0x405);
    G.FramebufferTexture2D(X_DRAW_FB, X_COLOR0, X_TEXTURE_2D, 0, 0);
    G.Enable(X_SCISSOR_TEST); G.Enable(X_SRGB_FB);
    G.fb = 0; G.at_home = 0;
    G.BindFramebuffer(X_FRAMEBUFFER, 0);
    G.dirty = G.moved = 1;
    gpu_check("leave");
    return 0;
}
/* the copy up to date and, if it has to be read, in the texture itself */
static int gpu_ready(GTex *g, int reading) {
    if (!g || (g->home && gpu_leave(g))) return 1;
    if (g->stale) {
        const int first = !g->id;
        if (first) G.GenTextures(1, &g->id);
        gpu_bind(0, (GLenum)g->target, g->id);
        const int n = g->t ? g->t->levels : 1;
        if (first) G.TexParameteri((GLenum)g->target, 0x813D, n - 1);      /* the last level */
        for (int l = 0; l < n; l++) if (gpu_move(g, l, 1)) return 1;
        g->stale = 0; g->rb_old = 1; g->unresolved = 0;
        gpu_check("upload");
    }
    if (reading && g->unresolved) { gpu_blit(g, 0); g->unresolved = 0; }
    return 0;
}
static void gpu_to_cpu(GTex *g, int write) {
    if (!G.on) return;
    gpu_settle();
    if (write == 2) return;
    if (g->ahead) {
        (void)gpu_ready(g, 1);
        gpu_bind(0, (GLenum)g->target, g->id);
        for (int l = 0; l < (g->t ? g->t->levels : 1); l++) (void)gpu_move(g, l, 0);
        g->ahead = 0;
        gpu_check("download");
    }
    if (write && !g->stale) { g->stale = 1; G.moved = 1; }
}
void canvas_sync(Canvas *c, int write) { if (c->gpu) gpu_to_cpu(c->gpu, write); }
static void tex_sync(Tex *t, int write) { if (t && t->gpu) gpu_to_cpu(t->gpu, write); }
static void pic_sync(Canvas *c, Tex *t, int write) { if (c) canvas_sync(c, write); else tex_sync(t, write); }
/* the smaller levels of what was drawn there; 0: to be done here */
static int gpu_mipmaps(Tex *t) {
    GTex *g = t->gpu;
    if (!G.on || !g) return 0;
    gpu_settle();
    if (!g->ahead) return 0;
    if (gpu_ready(g, 1)) return 0;
    gpu_bind(0, (GLenum)g->target, g->id);
    G.GenerateMipmap((GLenum)g->target);
    return 1;
}
/* several samples a pixel for what is drawn on this picture */
static void gpu_samples(GTex *g, int n) {
    if (n > G.max_samples) n = G.max_samples;
    if (n < 2) n = 0;
    if (g->samples == n) return;
    gpu_settle();
    gpu_to_cpu(g, 0);
    fbo_forget(g->serial);
    if (g->rb) G.DeleteRenderbuffers(1, &g->rb);
    g->rb = 0; g->samples = n; g->unresolved = 0;
}
static void gpu_sampler(GTex *g, int unit) {
    const Sampler *s = g->t ? &g->t->samp : &g->c->samp;
    gpu_bind(unit, (GLenum)g->target, g->id);
    if (g->has_set && memcmp(s, &g->set, sizeof *s) == 0) return;
    static const GLint wraps[4] = {0x812F, 0x2901, 0x8370, 0x812D};
    static const GLint cmps[9] = {0, 0x204, 0x206, 0x202, 0x203, 0x201, 0x205, 0x207, 0x200};      /* LÖVE: the texture's value first */
    const GLenum t = (GLenum)g->target;
    G.TexParameteri(t, 0x2801, s->mip ? 0x2700 + (s->min ? 0 : 1) + (s->mip == 2 ? 2 : 0) : s->min ? X_NEAREST : X_LINEAR);
    G.TexParameteri(t, 0x2800, s->mag ? X_NEAREST : X_LINEAR);
    G.TexParameteri(t, 0x2802, wraps[s->wrap[0] & 3]); G.TexParameteri(t, 0x2803, wraps[s->wrap[1] & 3]); G.TexParameteri(t, 0x8072, wraps[s->wrap[2] & 3]);
    G.TexParameterf(t, 0x8501, s->bias);
    if (g->t && g->t->store == ST_DEPTH) {
        G.TexParameteri(t, 0x884C, s->cmp ? 0x884E : 0);
        if (s->cmp) G.TexParameteri(t, 0x884D, cmps[s->cmp]);
    }
    memcpy(&g->set, s, sizeof *s);
    g->has_set = 1;
}

/* ---- programs ---- */
static const char gpu_reads[] =
#define READS(s, c) "vec4 Texel(" s " s, " c " c) { return texture(s, c); }\n"
    READS("sampler2D", "vec2") READS("samplerCube", "vec3") READS("sampler3D", "vec3") READS("sampler2DArray", "vec3")
    "float Texel(sampler2DShadow s, vec3 c) { return texture(s, c); }\nfloat Texel(samplerCubeShadow s, vec4 c) { return texture(s, c); }\nfloat Texel(sampler2DArrayShadow s, vec4 c) { return texture(s, c); }\n"
    "#ifdef PIXEL\nvec4 Texel(sampler2D s, vec2 c, float b) { return texture(s, c, b); }\nvec4 Texel(samplerCube s, vec3 c, float b) { return texture(s, c, b); }\n"
    "vec4 Texel(sampler3D s, vec3 c, float b) { return texture(s, c, b); }\nvec4 Texel(sampler2DArray s, vec3 c, float b) { return texture(s, c, b); }\n#endif\n"
    "vec4 shadow2D(sampler2DShadow s, vec3 c) { return vec4(texture(s, c)); }\nvec4 shadow2DProj(sampler2DShadow s, vec4 c) { return vec4(textureProj(s, c)); }\n"
    "vec4 shadow2DArray(sampler2DArrayShadow s, vec4 c) { return vec4(texture(s, c)); }\nvec4 shadowCube(samplerCubeShadow s, vec4 c) { return vec4(texture(s, c)); }\n"
    "#define texture2D Texel\n#define texture3D Texel\n#define textureCube Texel\n#define texture2DArray Texel\n"
    "#define textureCubeLod textureLod\n#define texture3DLod textureLod\n#define texture2DArrayLod textureLod\n#define texture2DProjLod textureProjLod\n"
    "#define love_texture2D Texel\n#define love_texture3D Texel\n#define love_textureCube Texel\n#define love_texture2DArray Texel\n#define love_texture2DLod textureLod\n";
static const char gpu_vertex_main[] =
    "in vec4 VertexPosition; in vec4 VertexTexCoord; in vec4 VertexColor; in vec4 ConstantColor; out vec4 VaryingTexCoord; out vec4 VaryingColor;\n"
    "vec4 position(mat4 m, vec4 p); uniform float love_PointSize;\n"
    "void main() { VaryingTexCoord = VertexTexCoord; VaryingColor = VertexColor * ConstantColor; gl_PointSize = love_PointSize; gl_Position = position(ClipSpaceFromLocal, VertexPosition); }\n";
static GLuint gpu_stage(const Stage *s, int pixel, const char *plain) {
    const char *p[16];
    int n = 0;
    p[n++] = "#version 330 core\n";
    p[n++] = pixel ? "#define PIXEL PIXEL\n#define varying in\n#define love_MaxCanvases 8\n" : "#define VERTEX VERTEX\n#define attribute in\n#define varying out\n#define love_Position gl_Position\n#define love_VertexID gl_VertexID\n#define love_InstanceID gl_InstanceID\n";
    p[n++] = gl_macros; p[n++] = gl_common; p[n++] = gpu_reads;
    if (pixel) {
        p[n++] = s && s->multi ? "layout(location = 0) out vec4 love_Canvases[8];\n#define love_PixelColor love_Canvases[0]\n#define gl_FragData love_Canvases\n" : "layout(location = 0) out vec4 love_PixelColor;\n";
        p[n++] = "#define gl_FragColor love_PixelColor\n#define love_PixelCoord (vec2(gl_FragCoord.x, (gl_FragCoord.y * love_ScreenSize.z) + love_ScreenSize.w))\n";
        p[n++] = gl_pixel_video;
        p[n++] = s ? s->custom ? gl_pixel_custom : gl_pixel_main : "";
    } else p[n++] = gpu_vertex_main;
    p[n++] = "#line 1\n";
    p[n++] = s ? s->src : plain;
    p[n++] = "\n";
    const GLuint o = G.CreateShader(pixel ? X_FRAGMENT : X_VERTEX);
    GLint ok = 0;
    G.ShaderSource(o, n, p, NULL);
    G.CompileShader(o);
    G.GetShaderiv(o, 0x8B81, &ok);
    if (ok) return o;
    char log[1000] = "";
    G.GetShaderInfoLog(o, sizeof log, NULL, log);
    (void)snprintf(G.err, sizeof G.err, "Cannot compile %s shader code:\n%s", pixel ? "pixel" : "vertex", log);
    G.DeleteShader(o);
    return 0;
}
static void prog_free(GProg *p) {
    if (!p) return;
    if (G.on && p->gen == G.gen) { if (G.prog == p->id) { G.UseProgram(0); G.prog = 0; } G.DeleteProgram(p->id); }
    free(p->loc[0]); free(p->loc[1]);
    free(p);
}
static GProg *prog_new(Shader *sh, int kind) {
    static const char *const plain[4] = {
        "uniform sampler2D MainTex;\nvoid main() { love_PixelColor = texture(MainTex, VaryingTexCoord.st) * VaryingColor; }",
        "uniform sampler2DArray MainTex;\nvoid main() { love_PixelColor = texture(MainTex, VaryingTexCoord.xyz) * VaryingColor; }",
        "uniform samplerCube MainTex;\nvoid main() { love_PixelColor = texture(MainTex, VaryingTexCoord.xyz) * VaryingColor; }",
        "uniform sampler3D MainTex;\nvoid main() { love_PixelColor = texture(MainTex, VaryingTexCoord.xyz) * VaryingColor; }"};
    const Stage *st[2] = {sh ? sh->vs : NULL, sh ? sh->ps : NULL};
    GProg *p = calloc(1, sizeof *p);
    if (!p) { (void)snprintf(G.err, sizeof G.err, "out of memory"); return NULL; }
    const GLuint v = gpu_stage(st[0], 0, "vec4 position(mat4 m, vec4 p) { return m * p; }"), f = v ? gpu_stage(st[1], 1, plain[kind]) : 0;
    if (!f) { if (v) G.DeleteShader(v); free(p); return NULL; }
    p->id = G.CreateProgram();
    p->gen = G.gen;
    G.AttachShader(p->id, v); G.AttachShader(p->id, f);
    static const char *const fixed[4] = {"VertexPosition", "VertexTexCoord", "VertexColor", "ConstantColor"};
    for (GLuint i = 0; i < 4; i++) G.BindAttribLocation(p->id, i, fixed[i]);
    G.LinkProgram(p->id);
    G.DeleteShader(v); G.DeleteShader(f);
    GLint ok = 0, n = 0;
    G.GetProgramiv(p->id, 0x8B82, &ok);
    if (!ok) {
        char log[1000] = "";
        G.GetProgramInfoLog(p->id, sizeof log, NULL, log);
        (void)snprintf(G.err, sizeof G.err, "Cannot link shader program object:\n%s", log);
        prog_free(p);
        return NULL;
    }
    G.UseProgram(p->id); G.prog = p->id;
#define LOC(n) G.GetUniformLocation(p->id, n)
    p->model = LOC("ViewSpaceFromLocal"); p->proj = LOC("ClipSpaceFromView"); p->mvp = LOC("ClipSpaceFromLocal"); p->normal = LOC("ViewNormalFromLocal"); p->screen = LOC("love_ScreenSize"); p->psize = LOC("love_PointSize");
    G.GetProgramiv(p->id, 0x8B89, &n);
    for (GLint i = 0; i < n && p->natt < 16; i++) {
        GLint size;
        GLenum type;
        G.GetActiveAttrib(p->id, (GLuint)i, sizeof p->att[0].name, NULL, &size, &type, p->att[p->natt].name);
        if (strncmp(p->att[p->natt].name, "gl_", 3) == 0) continue;
        p->att[p->natt].loc = G.GetAttribLocation(p->id, p->att[p->natt].name);
        if (p->att[p->natt].loc >= 0) p->natt++;
    }
    /* the first unit is for the picture that is drawn; every other sampler gets one of its own */
    const int main_at = LOC("MainTex");
    int main_kind = kind, main_cmp = 0;
    p->nunit = 1;
    for (int k = 0; k < 2; k++) {
        const Stage *g = st[k];
        if (!g) continue;
        if (!(p->loc[k] = malloc(((size_t)g->nuni + 1) * sizeof(int)))) { (void)snprintf(G.err, sizeof G.err, "out of memory"); prog_free(p); return NULL; }
        for (int i = 0; i < g->nuni; i++) {
            const Uni *u = &g->uni[i];
            const int at = LOC(u->name);
            p->loc[k][i] = -1;
            if (at < 0 || strcmp(u->name, "ViewSpaceFromLocal") == 0 || strcmp(u->name, "ClipSpaceFromView") == 0 || strcmp(u->name, "ClipSpaceFromLocal") == 0 || strcmp(u->name, "ViewNormalFromLocal") == 0 || strcmp(u->name, "love_ScreenSize") == 0) continue;
            if (u->b != TB_SAMPLER) { p->loc[k][i] = at; continue; }
            if (strcmp(u->name, "MainTex") == 0) { main_kind = u->dim; main_cmp = u->shadow; continue; }
            if (k == 1 && uni_find(st[0], u->name) >= 0) continue;      /* both stages have it */
            GLint units[32];
            int m = 0;
            for (; m < u->count && p->nunit < 32; m++) { units[m] = p->nunit; p->unit[p->nunit].stage = k; p->unit[p->nunit].slot = u->slot + m; p->unit[p->nunit].dim = u->dim; p->unit[p->nunit++].shadow = u->shadow; }
            if (m) G.Uniform1iv(at, m, units);
        }
    }
    p->unit[0].stage = -1; p->unit[0].dim = main_kind; p->unit[0].shadow = main_cmp;
    if (main_at >= 0) G.Uniform1i(main_at, 0);
#undef LOC
    gpu_check("program");
    return p;
}
static void gpu_uniforms(const Stage *g, const int *loc) {
    for (int i = 0; i < g->nuni; i++) {
        const Uni *u = &g->uni[i];
        const int l = loc[i], n = u->count;
        if (l < 0) continue;
        const Cell *v = &g->val[u->reg];
        if (u->cols == 1) {
            if (u->b == TB_FLOAT) (u->rows == 1 ? G.Uniform1fv : u->rows == 2 ? G.Uniform2fv : u->rows == 3 ? G.Uniform3fv : G.Uniform4fv)(l, n, &v->f);
            else if (u->b == TB_UINT) (u->rows == 1 ? G.Uniform1uiv : u->rows == 2 ? G.Uniform2uiv : u->rows == 3 ? G.Uniform3uiv : G.Uniform4uiv)(l, n, &v->u);
            else (u->rows == 1 ? G.Uniform1iv : u->rows == 2 ? G.Uniform2iv : u->rows == 3 ? G.Uniform3iv : G.Uniform4iv)(l, n, &v->i);
        } else switch (u->cols * 10 + u->rows) {      /* (OpenGL also names the columns first) */
            case 22: G.UniformMatrix2fv(l, n, 0, &v->f); break; case 33: G.UniformMatrix3fv(l, n, 0, &v->f); break; case 44: G.UniformMatrix4fv(l, n, 0, &v->f); break;
            case 23: G.UniformMatrix2x3fv(l, n, 0, &v->f); break; case 32: G.UniformMatrix3x2fv(l, n, 0, &v->f); break;
            case 24: G.UniformMatrix2x4fv(l, n, 0, &v->f); break; case 42: G.UniformMatrix4x2fv(l, n, 0, &v->f); break;
            case 34: G.UniformMatrix3x4fv(l, n, 0, &v->f); break; default: G.UniformMatrix4x3fv(l, n, 0, &v->f); break;
        }
    }
}
/* the program of a shader; NULL: G.err says why not */
static GProg *prog_of(Shader *sh, int kind) {
    if (sh) {
        if (sh->prog && sh->prog->gen != G.gen) { prog_free(sh->prog); sh->prog = NULL; }
        if (!sh->prog) { sh->prog = prog_new(sh, 0); if (sh->vs) sh->vs->sent = 0; if (sh->ps) sh->ps->sent = 0; }
        return sh->prog;
    }
    if (!G.plain[kind]) G.plain[kind] = prog_new(NULL, kind);
    return G.plain[kind];
}

/* a new shader: is the card's compiler content with it as well? */
static int gpu_shader(Shader *s, const char **err) {
    if (!G.on || prog_of(s, 0)) return 0;
    *err = G.err;
    return 1;
}

/* ---- state ---- */
static GTex *gpu_window(const Ren *R) { return R->window && R->nt == 1 && R->tg[0].c && !R->ds ? gt_of(R->tg[0].c, NULL) : NULL; }
static int gpu_target(Ren *R) {      /* 0: the framebuffer of the renderer's targets is bound */
    GTex *own = gpu_window(R);
    if (own && own->home == 1) {
        if (!G.at_home) { G.BindFramebuffer(X_FRAMEBUFFER, 0); G.Disable(X_SRGB_FB); G.fb = 0; G.at_home = 1; }
        G.moved = 0;
        return 0;
    }
    GTex *g[MAX_TARGETS + 1] = {NULL};
    Fbo f = {0};
    int samples = 0;
    for (int i = 0; i < R->nt; i++) {
        if (!(g[i] = gt_of(R->tg[i].c, R->tg[i].t))) return 1;
        if (g[i]->flip != R->window && g[i]->c) { gpu_to_cpu(g[i], 1); g[i]->flip = R->window; }
        if (g[i]->samples > samples) samples = g[i]->samples;
        f.at[i] = R->tg[i].z * 32 + R->tg[i].l;
    }
    if (R->ds) {
        if (!(g[MAX_TARGETS] = gt_of(NULL, R->ds))) return 1;
        if (R->nt) gpu_samples(g[MAX_TARGETS], samples); else samples = g[MAX_TARGETS]->samples;
        f.at[MAX_TARGETS] = R->ds_z * 32 + R->ds_l;
    }
    for (int i = 0; i <= MAX_TARGETS; i++) if (g[i]) {
        if (gpu_ready(g[i], 0)) return 1;
        if (samples && !g[i]->rb) {
            G.GenRenderbuffers(1, &g[i]->rb);
            G.BindRenderbuffer(X_RENDERBUFFER, g[i]->rb);
            G.RenderbufferStorageMultisample(X_RENDERBUFFER, samples, gl_fmt[gt_fmt(g[i])].in, gt_w(g[i]), gt_h(g[i]));
            g[i]->rb_old = 1;
        }
        if (samples && g[i]->rb_old) { gpu_blit(g[i], 1); g[i]->rb_old = 0; }
        f.key[i] = g[i]->serial;
    }
    f.n = R->nt;
    int k = 0;
    while (k < G.nfbo && (G.fbo[k].n != f.n || memcmp(G.fbo[k].key, f.key, sizeof f.key) != 0 || memcmp(G.fbo[k].at, f.at, sizeof f.at) != 0)) k++;
    if (k == G.nfbo) {
        if (k == (int)(sizeof G.fbo / sizeof *G.fbo)) { k = 0; if (G.fb == G.fbo[0].id) gpu_fb(0); G.DeleteFramebuffers(1, &G.fbo[0].id); G.fbo[0] = G.fbo[--G.nfbo]; k = G.nfbo; }
        G.GenFramebuffers(1, &f.id);
        gpu_fb(f.id);
        GLenum bufs[MAX_TARGETS] = {0};
        for (int i = 0; i < R->nt; i++) { bufs[i] = X_COLOR0 + (GLenum)i; fbo_attach(X_FRAMEBUFFER, bufs[i], g[i], R->tg[i].z, R->tg[i].l, samples); }
        if (R->ds) fbo_attach(X_FRAMEBUFFER, both_at[fmt_has_stencil(R->ds->fmt)], g[MAX_TARGETS], R->ds_z, R->ds_l, samples);
        G.DrawBuffers(R->nt ? R->nt : 1, bufs);
        G.ReadBuffer(R->nt ? X_COLOR0 : 0);
        const GLenum st = G.CheckFramebufferStatus(X_FRAMEBUFFER);
        if (st != 0x8CD5) { G.DeleteFramebuffers(1, &f.id); G.fb = 0; (void)snprintf(G.err, sizeof G.err, "Cannot create Canvas: the graphics driver refuses this combination of formats (0x%x)", st); return 1; }
        G.fbo[G.nfbo++] = f;
    }
    gpu_fb(G.fbo[k].id);
    G.moved = 0;
    return 0;
}
static void on_off(GLenum what, int on) { if (on) G.Enable(what); else G.Disable(what); }
static void gpu_state(const Ren *R) {
    enum { ZERO = 0, ONE = 1, SRC_COLOR = 0x300, NOT_SRC_COLOR = 0x301, SRC_A = 0x302, NOT_SRC_A = 0x303, DST_COLOR = 0x306, ADD = 0x8006, MIN = 0x8007, MAX = 0x8008, REV_SUB = 0x800B };
    static const GLenum bl[BL_COUNT][5] = {      /* equation, colour from, to, alpha from, to */
        [BL_ALPHA] = {ADD, SRC_A, NOT_SRC_A, ONE, NOT_SRC_A}, [BL_ALPHA_PM] = {ADD, ONE, NOT_SRC_A, ONE, NOT_SRC_A}, [BL_ADD] = {ADD, SRC_A, ONE, ZERO, ONE}, [BL_ADD_PM] = {ADD, ONE, ONE, ZERO, ONE},
        [BL_SUB] = {REV_SUB, SRC_A, ONE, ZERO, ONE}, [BL_SUB_PM] = {REV_SUB, ONE, ONE, ZERO, ONE}, [BL_MUL] = {ADD, DST_COLOR, ZERO, DST_COLOR, ZERO}, [BL_REPLACE] = {ADD, SRC_A, ZERO, ONE, ZERO},
        [BL_REPLACE_PM] = {ADD, ONE, ZERO, ONE, ZERO}, [BL_SCREEN] = {ADD, ONE, NOT_SRC_COLOR, ONE, NOT_SRC_COLOR}, [BL_LIGHTEN] = {MAX, ONE, ONE, ONE, ONE}, [BL_DARKEN] = {MIN, ONE, ONE, ONE, ONE},
        [BL_SCREEN_AM] = {ADD, SRC_A, NOT_SRC_COLOR, ONE, NOT_SRC_COLOR}};
    static const GLenum cmps[9] = {0, 0x201, 0x203, 0x202, 0x206, 0x204, 0x205, 0x207, 0x200};
    static const GLenum turned[9] = {0, 0x204, 0x206, 0x202, 0x203, 0x201, 0x205, 0x207, 0x200};      /* OpenGL has the reference first */
    static const GLenum ops[7] = {0x1E00, 0x1E01, 0x1E02, 0x1E03, 0x8507, 0x8508, 0x150A};
    const int cw = R->cx1 > R->cx0 ? R->cx1 - R->cx0 : 0, ch = R->cy1 > R->cy0 ? R->cy1 - R->cy0 : 0;
    G.Viewport(0, 0, R->w, R->h);
    G.Scissor(R->cx0, R->window ? R->h - R->cy0 - ch : R->cy0, cw, ch);
    const GLenum *b = bl[R->blend];
    G.BlendEquationSeparate(b[0], b[0]); G.BlendFuncSeparate(b[1], b[2], b[3], b[4]);
    const int m = R->st_op ? 0 : R->mask;
    G.ColorMask(m & 1, m >> 1 & 1, m >> 2 & 1, m >> 3 & 1);
    const int deep = R->ds && R->ds->fmt != F_STENCIL8 && (R->dcmp != CMP_ALWAYS || R->dwrite), st = R->ds && fmt_has_stencil(R->ds->fmt) && (R->st_op || R->st_cmp != CMP_ALWAYS);
    on_off(X_DEPTH_TEST, deep);
    if (deep) { G.DepthFunc(cmps[R->dcmp]); G.DepthMask((GLboolean)(R->dwrite != 0)); }
    on_off(X_STENCIL_TEST, st);
    if (st) { G.StencilMask(0xFF); G.StencilFunc(R->st_op ? 0x207 : turned[R->st_cmp], R->st_ref, 0xFF); G.StencilOp(0x1E00, 0x1E00, ops[R->st_op]); }
    on_off(X_CULL, R->cull);
    if (R->cull) G.CullFace(R->cull == 1 ? 0x405 : 0x404);
    G.FrontFace((R->cw != 0) != (R->window == 0) ? 0x900 : 0x901);
    G.PolygonMode(0x408, R->wire ? 0x1B01 : 0x1B02);
    G.dirty = 0;
}
/* everything but the vertices; 1: impossible */
static int gpu_begin(Ren *R, const float *model, GTex *tex, float size) {
    Shader *sh = sh_peek(R->hold[MAX_TARGETS + 1]);
    GProg *p = prog_of(sh, tex && tex->t ? tex->t->dim : 0);
    if (!p) return 1;
    /* the pictures first: making them ready may need framebuffers of its own */
    GTex *in[32] = {NULL};
    for (int i = 0; i < p->nunit; i++) {
        if (i == 0) in[0] = tex;
        else { const SpValue v = sh->tex[p->unit[i].stage][p->unit[i].slot]; Canvas *c = canvas_raw(v); Tex *t = tex_peek(v); if (c || t) in[i] = gt_of(c, t); }
        if (in[i] && gpu_ready(in[i], 1)) return 1;
    }
    if (G.was != R) { G.was = R; G.dirty = G.moved = 1; }
    if (G.moved && gpu_target(R)) return 1;
    for (int i = 0; i < p->nunit; i++) {
        const int k = p->unit[i].dim;
        static const GLenum target[4] = {X_TEXTURE_2D, X_TEXTURE_2D_ARRAY, X_TEXTURE_CUBE, X_TEXTURE_3D};
        if (in[i]) gpu_sampler(in[i], i); else gpu_bind(i, target[k], p->unit[i].shadow && k != 3 ? G.white_cmp[k] : G.white[k]);
    }
    if (G.dirty) gpu_state(R);
    if (G.prog != p->id) { G.UseProgram(p->id); G.prog = p->id; }
    Base b;
    make_base(R, model, &b);
    float *o = p->last;
#define TELL(loc, from, n, call) do { if ((loc) >= 0 && (!p->have_last || memcmp(o, (from), (n) * sizeof(float)) != 0)) { memcpy(o, (from), (n) * sizeof(float)); call; } o += (n); } while (0)
    TELL(p->model, b.model, 16, G.UniformMatrix4fv(p->model, 1, 0, o));
    TELL(p->proj, b.proj, 16, G.UniformMatrix4fv(p->proj, 1, 0, o));
    TELL(p->mvp, b.mvp, 16, G.UniformMatrix4fv(p->mvp, 1, 0, o));
    TELL(p->normal, b.normal, 9, G.UniformMatrix3fv(p->normal, 1, 0, o));
    TELL(p->screen, b.screen, 4, G.Uniform4fv(p->screen, 1, o));
    TELL(p->psize, &size, 1, G.Uniform1f(p->psize, *o));
#undef TELL
    p->have_last = 1;
    if (sh) for (int k = 0; k < 2; k++) { Stage *g = k ? sh->ps : sh->vs; if (g && !g->sent) { gpu_uniforms(g, p->loc[k]); g->sent = 1; } }
    return 0;
}
static void gpu_drawn(Ren *R) {
    for (int i = 0; i < R->nt; i++) { GTex *g = R->tg[i].c ? R->tg[i].c->gpu : R->tg[i].t->gpu; g->ahead = 1; g->unresolved = g->rb != 0; }
    if (R->ds && R->ds->gpu) { R->ds->gpu->ahead = 1; R->ds->gpu->unresolved = R->ds->gpu->rb != 0; }
}
static const float white4[4] = {1, 1, 1, 1};
static void gpu_submit(void) {
    static const float one[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Ren *R = G.R;
    const int nv = G.nv, ni = G.ni;
    G.nv = G.ni = 0;
    if (!nv || !R || (!R->nt && !R->ds)) return;
    if (gpu_begin(R, one, G.tex, G.size)) return;
    R->draws++;
    G.BindVertexArray(G.vao[0]);
    G.BindBuffer(X_ARRAY, G.vbo);
    G.BufferData(X_ARRAY, (GLptr)nv * (GLptr)sizeof(BVert), G.v, X_STREAM);
    G.VertexAttrib4fv(3, white4);
    if (G.prim) G.DrawArraysInstanced(0, 0, nv, 1);
    else { G.BufferData(X_ELEMENTS, (GLptr)ni * 4, G.i, X_STREAM); G.DrawElementsInstanced(4, ni, X_UINT, NULL, 1); }
    gpu_drawn(R);
    gpu_check("shapes");
}
/* collect what the renderer has made: its vertices are where the matrix puts them */
static int gpu_add(VM *vm, Ren *R, int prim, int nv, const float *deep, int ni, SpValue tex, float size) {
    Canvas *c = canvas_raw(tex);
    Tex *t = tex_peek(tex);
    GTex *g = c || t ? gt_of(c, t) : NULL;
    if (G.nv && (G.R != R || G.prim != prim || G.tex != g || (prim && G.size != size) || G.nv > 60000)) gpu_submit();
    if (!G.nv) {
        G.R = R; G.prim = prim; G.tex = g; G.size = size;
        if (prog_of(sh_peek(R->hold[MAX_TARGETS + 1]), t ? t->dim : 0) == NULL) return vm_set_error(vm, E_VALUE, "%s", G.err);
        if ((G.moved || G.was != R) && gpu_target(R)) return vm_set_error(vm, E_VALUE, "%s", G.err);
    }
    if (G.nv + nv > G.capv) {
        const int k = (G.nv + nv) * 2 + 256;
        BVert *p = realloc(G.v, (size_t)k * sizeof *p);
        if (!p) return no_memory(vm);
        G.v = p; G.capv = k;
    }
    if (G.ni + ni > G.capi) {
        const int k = (G.ni + ni) * 2 + 256;
        uint32_t *p = realloc(G.i, (size_t)k * sizeof *p);
        if (!p) return no_memory(vm);
        G.i = p; G.capi = k;
    }
    if (tex.type != T_NIL) { R->hold[MAX_TARGETS + 2] = tex; if (R->self) gc_wb(vm, &R->self->h, tex); }
    BVert *o = G.v + G.nv;
    for (int i = 0; i < nv; i++, o++) {
        if (deep) { o->x = deep[3 * i]; o->y = deep[3 * i + 1]; o->z = deep[3 * i + 2]; } else { o->x = R->pos[2 * i]; o->y = R->pos[2 * i + 1]; o->z = 0.0f; }
        o->u = R->uv[3 * i]; o->v = R->uv[3 * i + 1]; o->l = R->uv[3 * i + 2];
        for (int k = 0; k < 4; k++) o->c[k] = (uint8_t)(R->col[4 * i + k] * 255.0f + 0.5f);
    }
    for (int i = 0; i < ni; i++) G.i[G.ni + i] = R->idx[i] + (uint32_t)G.nv;
    G.nv += nv; G.ni += ni;
    return 0;
}
static GLuint gbuf_id(GBuf *b) {
    if (b->id && b->gen == G.gen) return b->id;
    const GLenum t = b->idx ? X_ELEMENTS : X_ARRAY;
    G.GenBuffers(1, &b->id);
    b->gen = G.gen;
    G.BindBuffer(t, b->id);
    G.BufferData(t, (GLptr)(b->n * 4), b->idx ? (const void *)b->idx : (const void *)b->f, X_STATIC);
    return b->id;
}
static int gpu_draw(VM *vm, Ren *R, int prim, int nv, const Attr *at, int nat, const uint32_t *idx, GBuf *ib, int ni, int instances, const float *model, const float *constant, SpValue main_tex, float size) {
    gpu_settle();
    if (instances <= 0 || (idx && ni <= 0)) return 0;
    Canvas *c = canvas_raw(main_tex);
    Tex *t = tex_peek(main_tex);
    G.err[0] = 0;
    if (gpu_begin(R, model, c || t ? gt_of(c, t) : NULL, size)) return vm_set_error(vm, E_VALUE, "%s", G.err[0] ? G.err : "out of memory");
    const GProg *p = prog_of(sh_peek(R->hold[MAX_TARGETS + 1]), t ? t->dim : 0);
    R->draws++;
    G.BindVertexArray(G.vao[1]);
    unsigned on = 0;
    int sent[MAX_ATTR] = {0};
    for (int i = 0; i < p->natt; i++) {
        const GLuint l = (GLuint)p->att[i].loc;
        const Attr *a = NULL;
        static const float none[4] = {0, 0, 0, 1};
        for (int k = 0; k < nat; k++) if (strcmp(at[k].name, p->att[i].name) == 0) a = &at[k];
        if (!a || l == 3) { G.VertexAttrib4fv(l, l == 3 ? constant : l == 2 ? white4 : none); continue; }
        if (a->buf) G.BindBuffer(X_ARRAY, gbuf_id(a->buf));
        else {      /* numbers of this draw only, which several attributes may share */
            int k = 0;
            while (at[k].base != a->base) k++;
            G.BindBuffer(X_ARRAY, G.vbos[k]);
            if (!sent[k]) { G.BufferData(X_ARRAY, (GLptr)(a->n * 4), a->base, X_STREAM); sent[k] = 1; }
        }
        on |= 1u << l;
        if (!(G.enabled >> l & 1)) G.EnableVertexAttribArray(l);
        G.VertexAttribPointer(l, a->comps, X_FLOAT, 0, a->stride * 4, (const void *)((a->p - a->base) * 4));
        G.VertexAttribDivisor(l, a->step ? 1 : 0);
    }
    for (GLuint l = 0; l < 16; l++) if ((G.enabled & ~on) >> l & 1) G.DisableVertexAttribArray(l);
    G.enabled = on;
    const GLenum mode = prim ? 0 : 4;
    if (!idx) G.DrawArraysInstanced(mode, 0, nv, instances);
    else {
        if (ib) G.BindBuffer(X_ELEMENTS, gbuf_id(ib));
        else { G.BindBuffer(X_ELEMENTS, G.ebo2); G.BufferData(X_ELEMENTS, (GLptr)ni * 4, idx, X_STREAM); }
        G.DrawElementsInstanced(mode, ni, X_UINT, NULL, instances);
    }
    gpu_drawn(R);
    gpu_check("mesh");
    return 0;
}
/* colours: for each target or NULL; inside the clip box and through the colour mask, as the tests of rm_clear do it */
static int gpu_clear(VM *vm, Ren *R, int which, const float *c, const int *st, const float *z) {
    gpu_settle();
    if (G.was != R) { G.was = R; G.dirty = G.moved = 1; }
    G.err[0] = 0;
    GTex *own = c && (R->mask & 15) == 15 && which <= 0 && G.host.size ? gpu_window(R) : NULL;
    if (own && own->home != 1 && !own->samples && R->cx0 <= 0 && R->cy0 <= 0 && R->cx1 >= R->w && R->cy1 >= R->h) {      /* a new frame */
        int w = 0, h = 0;
        G.host.size(G.host.self, &w, &h);
        if (w == R->w && h == R->h) { own->home = 1; own->flip = R->window; own->stale = 0; G.moved = 1; }
    }
    if (G.moved && gpu_target(R)) return vm_set_error(vm, E_VALUE, "%s", G.err[0] ? G.err : "out of memory");
    gpu_state(R);
    G.dirty = 1;
    GLbitfield all = 0;      /* in one go where that is possible: on several cards it costs next to nothing then */
    if (c) {
        G.ColorMask(R->mask & 1, R->mask >> 1 & 1, R->mask >> 2 & 1, R->mask >> 3 & 1);
        if (which < 0 && c[0] >= 0.0f && c[0] <= 1.0f && c[1] >= 0.0f && c[1] <= 1.0f && c[2] >= 0.0f && c[2] <= 1.0f && c[3] >= 0.0f && c[3] <= 1.0f) { G.ClearColor(c[0], c[1], c[2], c[3]); all |= 0x4000; }
        else for (int i = 0; i < R->nt; i++) if (which < 0 || which == i) G.ClearBufferfv(X_COLOR, i, c);
    }
    if (R->ds && z && R->ds->fmt != F_STENCIL8) { G.DepthMask(1); G.ClearDepth((double)*z); all |= 0x100; }
    if (R->ds && st && fmt_has_stencil(R->ds->fmt)) { G.StencilMask(0xFF); G.ClearStencil(*st & 255); all |= 0x400; }
    if (all) G.Clear(all);
    gpu_drawn(R);
    gpu_check("clear");
    return 0;
}

/* ---- beginning and end ---- */
/* 1: from now on renderers draw through this context, which is the current one */
int gpu_start(const GlHost *h) {
    gpu_stop();
    const unsigned gen = G.gen + 1, serial = G.serial;
    memset(&G, 0, sizeof G);
    G.gen = gen; G.serial = serial; G.host = *h;
    int missing = 0;
#define F(r, n, a) do { void *f_ = h->proc(h->self, "gl" #n); if (f_) memcpy(&G.n, &f_, sizeof f_); else missing = 1; } while (0);
    GL_FNS(F)
#undef F
    if (missing) return 0;
    GLint maj = 0, min = 0;
    G.GetIntegerv(0x821B, &maj); G.GetIntegerv(0x821C, &min);
    if (maj * 10 + min < 33) return 0;
    const char *chk = getenv("SPRINT_GPU_CHECK");
    G.check = chk && *chk && *chk != '0';
    static const GLenum what[4] = {0x1F02, 0x1F00, 0x1F01, 0};      /* version, vendor, renderer */
    for (int i = 0; i < 3; i++) (void)snprintf(G.info[i], sizeof G.info[i], "%s", (const char *)G.GetString(what[i]));
    G.GetIntegerv(0x8D57, &G.max_samples);
    G.PixelStorei(0xCF5, 4); G.PixelStorei(0xD05, 4);
    G.Enable(X_SCISSOR_TEST); G.Enable(X_SRGB_FB); G.Enable(X_POINT_SIZE); G.Enable(X_SEAMLESS); G.Enable(X_BLEND);
    G.GenVertexArrays(2, G.vao); G.GenBuffers(1, &G.vbo); G.GenBuffers(1, &G.ebo); G.GenBuffers(1, &G.ebo2); G.GenBuffers(MAX_ATTR, G.vbos); G.GenFramebuffers(2, G.tmp);
    G.BindVertexArray(G.vao[0]);
    G.BindBuffer(X_ARRAY, G.vbo); G.BindBuffer(X_ELEMENTS, G.ebo);
    for (GLuint i = 0; i < 3; i++) G.EnableVertexAttribArray(i);
    G.VertexAttribPointer(0, 3, X_FLOAT, 0, sizeof(BVert), NULL);
    G.VertexAttribPointer(1, 3, X_FLOAT, 0, sizeof(BVert), (const void *)offsetof(BVert, u));
    G.VertexAttribPointer(2, 4, X_UBYTE, 1, sizeof(BVert), (const void *)offsetof(BVert, c));
    static const GLenum target[4] = {X_TEXTURE_2D, X_TEXTURE_2D_ARRAY, X_TEXTURE_CUBE, X_TEXTURE_3D};
    G.GenTextures(4, G.white); G.GenTextures(4, G.white_cmp);
    for (int cmp = 0; cmp < 2; cmp++) for (int i = 0; i < 4 - cmp; i++) {
        const float deep = 1.0f;
        const GLenum fmt = cmp ? X_DEPTH_COMPONENT : X_BGRA, type = cmp ? X_FLOAT : X_8888_REV;
        const GLint in = cmp ? 0x81A6 : 0x8058;
        const void *p = cmp ? (const void *)&deep : (const void *)&white_px;
        gpu_bind(0, target[i], cmp ? G.white_cmp[i] : G.white[i]);
        if (i == 0) G.TexImage2D(target[0], 0, in, 1, 1, 0, fmt, type, p);
        else if (i == 2) for (GLenum k = 0; k < 6; k++) G.TexImage2D(X_CUBE_FACE + k, 0, in, 1, 1, 0, fmt, type, p);
        else G.TexImage3D(target[i], 0, in, 1, 1, 1, 0, fmt, type, p);
        G.TexParameteri(target[i], 0x2801, X_NEAREST); G.TexParameteri(target[i], 0x2800, X_NEAREST);
        if (cmp) { G.TexParameteri(target[i], 0x884C, 0x884E); G.TexParameteri(target[i], 0x884D, 0x203); }
    }
    while (G.GetError()) {}
    G.on = G.dirty = G.moved = 1;
    return 1;
}
/* what is only in graphics memory comes back, and the software takes over */
void gpu_stop(void) {
    if (!G.on) return;
    gpu_settle();
    while (G.all) {
        GTex *g = G.all;
        gpu_to_cpu(g, 0);
        if (g->c) g->c->gpu = NULL; else g->t->gpu = NULL;
        gpu_drop(g);
    }
    for (int i = 0; i < 4; i++) { prog_free(G.plain[i]); G.plain[i] = NULL; }
    free(G.v); free(G.i);
    G.v = NULL; G.i = NULL;
    G.nv = G.ni = G.capv = G.capi = 0;
    G.on = 0;
}
/* the frame into the window; 0: not possible, it has to be shown in another way */
int gpu_present(SpValue v) {
    Canvas *c = canvas_raw(v);
    if (!G.on || !c) return 0;
    gpu_settle();
    GTex *g = gt_of(c, NULL);
    if (g->home == 1) {      /* it is there already */
        g->home = 2;
        G.host.swap(G.host.self);
        G.moved = 1;
        return 1;
    }
    if (gpu_ready(g, 1)) return 0;
    int w = c->w, h = c->h;
    if (G.host.size) G.host.size(G.host.self, &w, &h);
    G.BindFramebuffer(X_READ_FB, G.tmp[0]);
    fbo_attach(X_READ_FB, X_COLOR0, g, 0, 0, 0);
    G.ReadBuffer(X_COLOR0);
    G.BindFramebuffer(X_DRAW_FB, 0);
    G.Disable(X_SCISSOR_TEST); G.Disable(X_SRGB_FB);
    G.ColorMask(1, 1, 1, 1);
    G.BlitFramebuffer(0, g->flip ? 0 : c->h, c->w, g->flip ? c->h : 0, 0, 0, w, h, 0x4000, w == c->w && h == c->h ? X_NEAREST : X_LINEAR);
    G.FramebufferTexture2D(X_READ_FB, X_COLOR0, X_TEXTURE_2D, 0, 0);
    gpu_check("present");
    G.host.swap(G.host.self);
    G.Enable(X_SCISSOR_TEST); G.Enable(X_SRGB_FB);
    G.fb = 0; G.at_home = 0;
    G.BindFramebuffer(X_FRAMEBUFFER, 0);
    G.dirty = G.moved = 1;
    return 1;
}
